#include <iostream>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>
#include "spdlog/spdlog.h"
#include "ipc/async_ipc_client.hpp"
#include "ipc/async_ipc_server.hpp" // for TaskStatus

#include "misc/constants.h"
#include "misc/utils.hpp"
#include "misc/streaming.hpp"
#include "containers/circular_queue.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

std::vector<float> preprocess_image(const std::string& image_path);

void
preProcess(float* inputTensor,
           int64_t inputShape[4],
           const std::vector<std::string>& imageFiles,
           int nthMessage,
           int batchSize);

std::vector<int>
asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
              CircularBuffer<float>& inputTensorBuffer,
              int totalNumMessages,
              int64_t inputShape[4],
              const std::vector<std::string>& imageFiles,
              int batchSize,
              int batchesInBuffer,
              int batchedInputTensorSize);

void
postProcess(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
            const std::vector<int>& jobIds,
            int totalNumMessages,
            int batchSize,
            int numClasses,
            const json & imagenetLabels,
            const std::vector<std::string>& imageFiles);

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int totalNumMessages;
    if (argc >= 3) {
        totalNumMessages = std::stoi(argv[2]);
    } else {
        totalNumMessages = 10; // Default value
    }

    size_t sizes[] = {async_ipc::Constants::MAX_SIZE_OF_DATA, async_ipc::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);
    auto t1 = std::chrono::high_resolution_clock::now();

    bool dynamicBuffer = true;
    auto client = std::make_shared<async_ipc::AsyncIPCClient>(
        "vit", async_ipc::Mode::ASYNC, dynamicBuffer, numSizes, sizes
    );
    client->setMemoryPinned(true);
    // SYNC/ASYNC, DYNAMIC_BUFFER/STATIC_BUFFER, numSizes, sizes (last two are for static buffer)

    std::ifstream jsonFile(std::string(RESOURCES_DIR)+"/imagenet_labels.json");
    if (!jsonFile.is_open()) {
        spdlog::error("Failed to open imagenet_labels.json");
        return 1;
    }
    json imagenetLabels;
    jsonFile >> imagenetLabels;
    int numClasses = imagenetLabels.size();

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/val2017";
    // Input Parameters
    int batchSize = 100;
    int inputSize = 384;

    std::vector<std::string> imageFiles;
    size_t prev = 0;
    while (imageFiles.size() < batchSize * totalNumMessages) {
        for (const auto& entry : fs::directory_iterator(datasetPath)) {
            if (entry.path().extension() == ".jpg" || entry.path().extension() == ".png") {
                imageFiles.push_back(entry.path().string());
                if (imageFiles.size() >= batchSize * totalNumMessages) break;  // n개의 파일만 읽기
            }
        }
        if (imageFiles.size() == prev) throw std::runtime_error("No matching images found in directory.");
        prev = imageFiles.size();
    }

    spdlog::info("Input tensor size: {}" , batchSize * 3 * inputSize * inputSize * sizeof(float));

    size_t headerOffset = 8;
    size_t batchedInputTensorSize = batchSize * 3 * inputSize * inputSize + headerOffset; // size in float(4B)
    size_t batchesInBuffer = 5; // how many buffers to prepare for how many batches
    CircularBuffer<float> inputTensorBuffer{batchesInBuffer, batchedInputTensorSize};
    
    int64_t inputShape[] = {batchSize, 3, inputSize, inputSize};  // 배치 크기 batch_size

    auto start = std::chrono::high_resolution_clock::now();

    auto inputTensor = inputTensorBuffer.getWritePtr().get();

    auto preProcessStart = std::chrono::high_resolution_clock::now();
    preProcess(inputTensor, inputShape, imageFiles, 0, batchSize); // 0th (first data)
    auto preProcessEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/preprocess_time/vit/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
    inputTensorBuffer.incrementWritePtr();

    auto pipelineStart = std::chrono::high_resolution_clock::now();
    std::vector<int> jobIds = asyncPipeline(client,
                                            inputTensorBuffer, 
                                            totalNumMessages, 
                                            inputShape, 
                                            imageFiles, 
                                            batchSize, 
                                            batchesInBuffer, 
                                            batchedInputTensorSize);
    auto pipelineEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/pipeline/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(pipelineEnd - pipelineStart).count());

    auto postProcStart = std::chrono::high_resolution_clock::now();
    postProcess(client,
                jobIds,
                totalNumMessages, 
                batchSize, 
                numClasses, 
                imagenetLabels,
                imageFiles);
    
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    auto postproc = std::chrono::duration_cast<std::chrono::microseconds>(end - postProcStart).count();
    fprintf(stderr, "[results/postprocess_time/vit/%s] %ld\n", IPCType.c_str(), postproc);
    fprintf(stderr, "[results/total_time/vit/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}

std::vector<float> preprocess_image(const std::string& image_path) {
    cv::Mat img = cv::imread(image_path);
    cv::resize(img, img, cv::Size(384, 384));
    cv::cvtColor(img, img, cv::COLOR_BGR2RGB);

    // 이미지 정규화 (0~1 범위로 변환)
    img.convertTo(img, CV_32F, 1.0 / 255.0);

    // mean과 std 적용하여 정규화
    std::vector<float> mean = {0.485, 0.456, 0.406};
    std::vector<float> std = {0.229, 0.224, 0.225};

    std::vector<float> img_data(img.total() * img.channels());
    int index = 0;
    for (int c = 0; c < 3; ++c) {
        for (int h = 0; h < img.rows; ++h) {
            for (int w = 0; w < img.cols; ++w) {
                img_data[index] = (img.at<cv::Vec3f>(h, w)[c] - mean[c]) / std[c];  // 정규화
                ++index;
            }
        }
    }

    return img_data;
}

void
preProcess(float* inputTensor,
           int64_t inputShape[4],
           const std::vector<std::string>& imageFiles,
           int nthMessage,
           int batchSize) {
    int64_t* inputTensorPtr = reinterpret_cast<int64_t*>(inputTensor);
    float* inputTensorBodyPtr = reinterpret_cast<float*>(inputTensorPtr + 4);
    inputTensorPtr[0] = inputShape[0]; // batch size
    inputTensorPtr[1] = inputShape[1]; // channels
    inputTensorPtr[2] = inputShape[2]; // height
    inputTensorPtr[3] = inputShape[3]; // width

    size_t startIdx = nthMessage * batchSize;
    size_t end_Idx = std::min(startIdx + batchSize, imageFiles.size());

    for (size_t i = 0; i < batchSize; ++i) {
        const std::string& imageFile = imageFiles[startIdx + i];
        std::vector<float> inputImage = preprocess_image(imageFile);
        size_t sizeOfImage = inputImage.size();
        std::copy(inputImage.begin(), inputImage.end(), inputTensorBodyPtr + i * sizeOfImage);
    }

}

std::vector<int>
asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
              CircularBuffer<float>& inputTensorBuffer,
              int totalNumMessages,
              int64_t inputShape[4],
              const std::vector<std::string>& imageFiles,
              int batchSize,
              int batchesInBuffer,
              int batchedInputTensorSize) {
    std::vector<int> jobIds(totalNumMessages);
    for (int i = 0; i < totalNumMessages; ++i) {
        auto inputTensor = inputTensorBuffer.getReadPtr().get();
        auto ipcStart = std::chrono::high_resolution_clock::now();
        
        // for debug
        spdlog::debug("inputShape[1]: {}, {}, {}, {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
        uint64_t* inputShapePtr = reinterpret_cast<uint64_t*>(inputTensor);
        spdlog::debug("inputShape[2]: {}, {}, {}, {}", inputShapePtr[0], inputShapePtr[1], inputShapePtr[2], inputShapePtr[3]);

        async_ipc::Response reply = client->requestVisionTransformer(inputTensor);
        auto ipcEnd = std::chrono::high_resolution_clock::now();
        inputTensorBuffer.incrementReadPtr();

        if (reply.returnCode != 0) {
            throw std::runtime_error("Failed to request VIT");
            break;
        } else {
            int64_t* inputShape = reinterpret_cast<int64_t*>(inputTensor);
            spdlog::info(">> misun inputShape[1]: ({}, {}, {}, {}), reply.returnCode: {}, reply.jobId: {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3], reply.returnCode, reply.jobId);
        }
        jobIds[i] = reply.jobId;
        if (i < totalNumMessages - 1) {
            auto inputTensor = inputTensorBuffer.getWritePtr().get();
            auto preProcessStart = std::chrono::high_resolution_clock::now();
            preProcess(inputTensor, inputShape, imageFiles, i + 1, batchSize);
            auto preProcessEnd = std::chrono::high_resolution_clock::now();
            fprintf(stderr, "[results/preprocess_time/mobilenetv2/%s] %ld\n", "async", std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
            inputTensorBuffer.incrementWritePtr();
            // preProcess(inputTensor, inputShape, imageFiles, i + 1, batchSize, numBatches, batchedInputTensorSize);
        }
    }
    return jobIds;
}

void
postProcess(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
            const std::vector<int>& jobIds,
            int totalNumMessages,
            int batchSize,
            int numClasses,
            const json & imagenetLabels,
            const std::vector<std::string>& imageFiles) {
    for (int i = 0; i < totalNumMessages; ++i) {
        int jobId = jobIds[i];
        // IPCReturn reply = client->wait(jobId);
        async_ipc::TaskStatus status = async_ipc::TaskStatus::PENDING;
        uint64_t returnOffset = 0;

        int delay = 1000 * 1000; // 1s
        auto waitStart = std::chrono::high_resolution_clock::now();
        while (status != async_ipc::TaskStatus::COMPLETED) {
            async_ipc::QueryResponse reply = client->queryCOCO(jobId);
            if (reply.returnCode != 0) {
                spdlog::warn("Error in processing job {}", jobId);
                throw std::runtime_error("Error in processing job");
                break;
            }
            status = static_cast<async_ipc::TaskStatus>(reply.status);
            // spdlog::info(">> misun status: {}, delay={}", static_cast<int>(status), delay);
            returnOffset = reply.returnOffset;
            if (status == async_ipc::TaskStatus::IN_PROGRESS) {
                continue;
            } else if (status == async_ipc::TaskStatus::PENDING) {
                usleep(delay);
                delay = (delay / 2 > 1000) ? delay / 2 : 1000;
            }
        }
        auto waitEnd = std::chrono::high_resolution_clock::now();
        fprintf(stderr, "[results/async_wait_time/mobilenetv2/%s] %ld\n", "wait", std::chrono::duration_cast<std::chrono::microseconds>(waitEnd - waitStart).count());

        if (status == async_ipc::TaskStatus::FAILED) {
            spdlog::error("Failed to process job {}", jobId);
            throw std::runtime_error("Failed to process job");
        }

        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(client->getLocalBuffer()->getBuffer()) + returnOffset;
        float* output = reinterpret_cast<float*>(baseAddr + 2 * sizeof(int64_t));
        int64_t* outputShape = reinterpret_cast<int64_t*>(baseAddr);
        int numClasses = outputShape[1]; // 1000 classes
        bool backgroundClass = true;
        std::vector<std::vector<float>> probabilities = service::Compute::softmax(output, batchSize, numClasses, backgroundClass);

        std::vector<int> predictedClasses = service::Compute::argmax(probabilities, 1);
        for (int j = 0; j < batchSize; ++j) {
            std::string predictedLabel = imagenetLabels.at(std::to_string(predictedClasses[j]));
            spdlog::info("File: {}, Predicted class: {} (class index: {})", imageFiles[i * batchSize + j], predictedLabel, predictedClasses[j]);
        }
    }
}
