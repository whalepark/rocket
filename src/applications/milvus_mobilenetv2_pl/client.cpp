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
#include <onnxruntime_cxx_api.h>
#include "containers/circular_queue.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

std::vector<float> preprocess_image(const std::string& image_path);

int batchSize = 200;
int inputSize = 224; //Input size is good and valid for MobileNetV2 model
const int img_size = 224 * 224 * 3;


//Prep ONNX runtime variables
std::shared_ptr<Ort::Session> session;
std::shared_ptr<Ort::Env> env;
std::string modelPath;
std::shared_ptr<Ort::SessionOptions> sessionOptions;

static const char* inputNames[] = {"input"};
static const char* outputNames[] = {"output"};
std::shared_ptr<Ort::MemoryInfo> memoryInfo;


void
preProcess(float* inputTensor,
           int64_t inputShape[4],
           const std::vector<std::string>& imageFiles,
           int nthMessage,
           int batchSize);

std::vector<int>
asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
              CircularBuffer<float>& inputEmbeddingTensorBuffer,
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
            const std::vector<std::string>& imageFiles);


void save_normalized_image(const std::vector<float>& img_data, const std::string& save_path);

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int totalNumMessages;
    if (argc >= 3) {
        totalNumMessages = std::stoi(argv[2]);
    } else {
        totalNumMessages = 10; // Default value
    }

    spdlog::set_level(spdlog::level::info);

    size_t sizes[] = {async_ipc::Constants::MAX_SIZE_OF_DATA, async_ipc::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    bool dynamicBuffer = true;
    auto client = std::make_shared<async_ipc::AsyncIPCClient>(
        "milvus_mobilenetv2", async_ipc::Mode::ASYNC, dynamicBuffer, numSizes, sizes
    );
    client->setMemoryPinned(true);
    // SYNC/ASYNC, DYNAMIC_BUFFER/STATIC_BUFFER, numSizes, sizes (last two are for static buffer)

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/val2017";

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

    env = std::make_shared<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "MilvusMobileNetV2");
    sessionOptions = std::make_shared<Ort::SessionOptions>();
    modelPath = std::string(RESOURCES_DIR) +  "/" +  "mobilenet_v2_embeddings.onnx";
    session = std::make_shared<Ort::Session>(*env, modelPath.c_str(), *sessionOptions);
    memoryInfo = std::make_shared<Ort::MemoryInfo>(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault));

    spdlog::info("Input imgTensor size: {}" , batchSize * 3 * inputSize * inputSize * sizeof(float));

    size_t headerOffset = 8;
    size_t embedding_dim = 1280;
    size_t batchedInputTensorSize = batchSize * embedding_dim + headerOffset; // size in float(4B)
    size_t batchesInBuffer = 5; // how many buffers to prepare for how many batches
    CircularBuffer<float> inputEmbeddingTensorBuffer{batchesInBuffer, batchedInputTensorSize};
    
    // std::shared_ptr<float[]> inputTensor(new float[batchSize * 3 * inputSize * inputSize + 8]);
    int64_t inputImageShape[] = {batchSize, 3, inputSize, inputSize};  

    auto start = std::chrono::high_resolution_clock::now();

    auto inputEmbeddingTensor = inputEmbeddingTensorBuffer.getWritePtr().get();
 
    //  std::shared_ptr<float[]> inputEmbeddingTensor;
     //Start the requests

    auto preProcessStart = std::chrono::high_resolution_clock::now();
    preProcess(inputEmbeddingTensor, inputImageShape, imageFiles, 0, batchSize); // 0th (first data)
    auto preProcessEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/preprocess_time/milvus_mobilenetv2/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
    inputEmbeddingTensorBuffer.incrementWritePtr();

    auto pipelineStart = std::chrono::high_resolution_clock::now();
    std::vector<int> jobIds = asyncPipeline(client,
                                            inputEmbeddingTensorBuffer, 
                                            totalNumMessages, 
                                            inputImageShape, 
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
                imageFiles);
    
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    auto postproc = std::chrono::duration_cast<std::chrono::microseconds>(end - postProcStart).count();
    fprintf(stderr, "[results/postprocess_time/milvus_mobilenetv2/%s] %ld\n", IPCType.c_str(), postproc);
    fprintf(stderr, "[results/total_time/milvus_mobilenetv2/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}

void
preProcess(float* inputEmbeddingTensor,
           int64_t inputImgShape[4],
           const std::vector<std::string>& imageFiles,
           int nthMessage,
           int batchSize) {

    std::shared_ptr<float[]> inputImageTensor(new float[batchSize * img_size + 8]);
    int64_t* inputImageTensorPtr  = reinterpret_cast<int64_t*>(inputImageTensor.get());
    float* inputImageTensorBodyPtr = reinterpret_cast<float*>(inputImageTensorPtr + 4);
    inputImageTensorPtr[0] = inputImgShape[0]; // batch size
    inputImageTensorPtr[1] = inputImgShape[1]; // channels
    inputImageTensorPtr[2] = inputImgShape[2]; // height
    inputImageTensorPtr[3] = inputImgShape[3]; // width

    size_t startIdx = nthMessage * batchSize;
    size_t end_Idx = std::min(startIdx + batchSize, imageFiles.size());

    for (size_t i = 0; i < batchSize; ++i) {
        const std::string& imageFile = imageFiles[startIdx + i];
        std::vector<float> inputImage = preprocess_image(imageFile);
        size_t sizeOfImage = inputImage.size();
        std::copy(inputImage.begin(), inputImage.end(), inputImageTensorBodyPtr + i * sizeOfImage);
    }
    
     //Get vector embeddings for this batch of images
     float *inputImageTensorValues = inputImageTensor.get();

     Ort::Value ortInputTensor = Ort::Value::CreateTensor<float>(*memoryInfo, inputImageTensorValues, (batchSize * img_size) , inputImgShape, 4);
     auto outputTensors = session->Run(Ort::RunOptions{nullptr}, inputNames, &ortInputTensor, 1, outputNames, 1);

     auto outputShapeVector = outputTensors[0].GetTensorTypeAndShapeInfo().GetShape();

     int64_t outputBatchSize = outputShapeVector[0];
     int64_t embeddingDim = outputShapeVector[1];
     
     spdlog::info("Batch size is {}", outputBatchSize);
     spdlog::info("Embedding Dim is {}", embeddingDim);
     
     auto* rawOutput = outputTensors[0].GetTensorMutableData<float>();
     // Traverse and log the embeddings

     int64_t inputEmbeddingShape[] = {outputBatchSize, 1, 1, embeddingDim};  
     int64_t* inputEmbeddingTensorPtr = reinterpret_cast<int64_t*>(inputEmbeddingTensor);
     inputEmbeddingTensorPtr[0] = inputEmbeddingShape[0];
     inputEmbeddingTensorPtr[1] = inputEmbeddingShape[1];
     inputEmbeddingTensorPtr[2] = inputEmbeddingShape[2];
     inputEmbeddingTensorPtr[3] = inputEmbeddingShape[3];

     float* inputEmbDataPtr = inputEmbeddingTensor + 8;

     for (int64_t i = 0; i < outputBatchSize; ++i) {
         for (int64_t j = 0; j < embeddingDim; ++j) {
             inputEmbDataPtr[i*embeddingDim + j] = rawOutput[i * embeddingDim + j];
         }
     }
}

std::vector<int>
asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
              CircularBuffer<float>& inputEmbeddingTensorBuffer,
              int totalNumMessages,
              int64_t inputImageShape[4],
              const std::vector<std::string>& imageFiles,
              int batchSize,
              int batchesInBuffer,
              int batchedInputTensorSize) {
    std::vector<int> jobIds(totalNumMessages);
    for (int i = 0; i < totalNumMessages; ++i) {
        auto inputEmbeddingTensor = inputEmbeddingTensorBuffer.getReadPtr().get();
        auto ipcStart = std::chrono::high_resolution_clock::now();
        spdlog::info("Send request to async ipc server with i: {}",i);
        async_ipc::Response reply = client->requestMilvusMobileNetV2(inputEmbeddingTensor);
        auto ipcEnd = std::chrono::high_resolution_clock::now();
        inputEmbeddingTensorBuffer.incrementReadPtr();

        if (reply.returnCode != 0) {
            spdlog::error("Request failed for batch {}: returnCode={}, jobId={}", 
                          i, reply.returnCode, reply.jobId);
            throw std::runtime_error("MilvusMobileNetV2 request failed.");
        } //else {
            //int64_t* inputEmbeddingShape = reinterpret_cast<int64_t*>(inputEmbeddingTensor);
            // spdlog::info(">> misun inputShape[1]: ({}, {}, {}, {}), reply.returnCode: {}, reply.jobId: {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3], reply.returnCode, reply.jobId);
       // }
        jobIds[i] = reply.jobId;
        if (i < totalNumMessages - 1) {
            auto inputEmbeddingTensor = inputEmbeddingTensorBuffer.getWritePtr().get();
            auto preProcessStart = std::chrono::high_resolution_clock::now();
            preProcess(inputEmbeddingTensor, inputImageShape, imageFiles, i + 1, batchSize);
            auto preProcessEnd = std::chrono::high_resolution_clock::now();
            fprintf(stderr, "[results/preprocess_time/milvusmobilenetv2/%s] %ld\n", "async", std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
            inputEmbeddingTensorBuffer.incrementWritePtr();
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
            const std::vector<std::string>& imageFiles) {
    for (int i = 0; i < totalNumMessages; ++i) {
        int jobId = jobIds[i];
        // IPCReturn reply = client->wait(jobId);
        async_ipc::TaskStatus status = async_ipc::TaskStatus::PENDING;
        uint64_t returnOffset = 0;

        int delay = 300 * 1000 ; // 300ms
        //int delay = 300 * 1000 * 100; // New
        
        auto waitStart = std::chrono::high_resolution_clock::now();
        while (status != async_ipc::TaskStatus::COMPLETED) {
            async_ipc::QueryResponse reply = client->queryCOCO(jobId);
            if (reply.returnCode != 0) {
                spdlog::warn("Error in processing job {}", jobId);
                throw std::runtime_error("Error in processing job");
                break;
            }
            status = static_cast<async_ipc::TaskStatus>(reply.status);
            // spdlog::debug(">> misun status: {}, delay={}", static_cast<int>(status), delay);
            returnOffset = reply.returnOffset;
            if (status == async_ipc::TaskStatus::IN_PROGRESS) {
                continue;
            } else if (status == async_ipc::TaskStatus::PENDING) {
                usleep(delay);
                delay = (delay / 2 > 1000) ? delay / 2 : 1000;
            }
        }
        auto waitEnd = std::chrono::high_resolution_clock::now();
        fprintf(stderr, "[results/async_wait_time/milvusmobilenetv2/%s] %ld\n", "wait", std::chrono::duration_cast<std::chrono::microseconds>(waitEnd - waitStart).count());

        if (status == async_ipc::TaskStatus::FAILED) {
            spdlog::error("Failed to process job {}", jobId);
            throw std::runtime_error("Failed to process job");
        }

        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(client->getLocalBuffer()->getBuffer()) + returnOffset;
        float* output = reinterpret_cast<float*>(baseAddr + 2 * sizeof(int64_t));
        int64_t* outputShape = reinterpret_cast<int64_t*>(baseAddr);
        int64_t finalOutputBatchSize = outputShape[0];
        int64_t outputSizeElements = outputShape[1];

        spdlog::debug("Client reading at address: {}", reinterpret_cast<const void*>( baseAddr )); 
        spdlog::debug("finalOutputBatchSize is {} and rawOutputSize/sizeofFloat is {}", finalOutputBatchSize, outputSizeElements);

        std::string save_path;
        int similarImagesPerImage = 3;
        spdlog::info("\nFor request i = {} and jobid = {}",i, jobId);
        for(int elem = 0; elem<finalOutputBatchSize; elem++) {
            if(elem >= finalOutputBatchSize) {
                spdlog::debug("Elem > batchSize, breaking off");
                break;
            }
            std::string full_image_path = imageFiles[i * batchSize + elem];
            std::string orig_filename = fs::path(full_image_path).filename(); //Extract the actual name

            spdlog::info("For image {}, closest {} image files are saved with names:", orig_filename , similarImagesPerImage);
            for(int j=0;j<similarImagesPerImage;j++) {
                save_path = std::string(RESOURCES_DIR) + "/responseImages/" + orig_filename + "_" + std::to_string(j) + ".jpg";
                
                float *img_ptr = output + (elem * similarImagesPerImage * img_size) + (j*img_size);

                std::vector<float> img_data(img_ptr, img_ptr + img_size); 

                save_normalized_image(img_data, save_path);
                spdlog::info("{}",save_path);
            }
        }
    }
}


std::vector<float> preprocess_image(const std::string& image_path) {
    cv::Mat img = cv::imread(image_path);
    cv::resize(img, img, cv::Size(224, 224));
    cv::cvtColor(img, img, cv::COLOR_BGR2RGB);

    img.convertTo(img, CV_32F, 1.0 / 255.0);

    std::vector<float> mean = {0.485, 0.456, 0.406};
    std::vector<float> std = {0.229, 0.224, 0.225};

    std::vector<float> img_data(img.total() * img.channels());
    int index = 0;
    for (int c = 0; c < 3; ++c) {
        for (int h = 0; h < img.rows; ++h) {
            for (int w = 0; w < img.cols; ++w) {
                img_data[index] = (img.at<cv::Vec3f>(h, w)[c] - mean[c]) / std[c];  
                ++index;
            }
        }
    }

    return img_data;
}

void save_normalized_image(const std::vector<float>& img_data, const std::string& save_path) {
    int height = 224, width = 224, channels = 3;
    cv::Mat img(height, width, CV_32FC3);

    int idx = 0;
    for (int c = 0; c < channels; ++c) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                img.at<cv::Vec3f>(y, x)[c] = img_data[idx++];
            }
        }
    }

    // De-normalize
    std::vector<float> mean = {0.485f, 0.456f, 0.406f};
    std::vector<float> std = {0.229f, 0.224f, 0.225f};

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            cv::Vec3f& pixel = img.at<cv::Vec3f>(y, x);
            for (int c = 0; c < 3; ++c) {
                pixel[c] = pixel[c] * std[c] + mean[c]; // de-normalize
            }
        }
    }

    // Clamp and convert
    cv::threshold(img, img, 0.0, 0.0, cv::THRESH_TOZERO);
    cv::threshold(img, img, 1.0, 1.0, cv::THRESH_TRUNC);
    cv::cvtColor(img, img, cv::COLOR_RGB2BGR);
    img *= 255.0f;
    img.convertTo(img, CV_8UC3);
    cv::imwrite(save_path, img);
}


