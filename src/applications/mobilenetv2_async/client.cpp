#include <iostream>
#include <memory>
#include <string>
#include <algorithm>
#include <cstdio>
#include <chrono>
#include <vector>
#include <random>
#include <ctime>
#include <cstdlib>
#include <sstream>
#include <unordered_map>
#include <any>
#include <future>
#include <time.h>
#include <unistd.h>

#include <nlohmann/json.hpp>
#include "spdlog/spdlog.h"
#include "ipc/ipc_client.hpp"
#include "profile/profiler.hpp"
#include "ipc/configs.hpp"

#include "misc/constants.h"
#include "misc/utils.hpp"
#include "misc/streaming.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

std::vector<float> preprocess_image(const std::string& image_path);

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int totalNumMessages;
    if (argc >= 3) {
        totalNumMessages = std::stoi(argv[2]);
    } else {
        totalNumMessages = 10; // Default value
    }

    spdlog::set_level(spdlog::level::info);

    size_t sizes[] = {shmem::Constants::MAX_SIZE_OF_DATA, shmem::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    bool memoryPinned = true;
    auto client = create_client_object(IPCType, memoryPinned, numSizes, sizes);

    std::ifstream jsonFile(std::string(RESOURCES_DIR)+"/imagenet_labels.json");
    if (!jsonFile.is_open()) {
        spdlog::error("Failed to open imagenet_labels.json");
        return 1;
    }
    json imagenetLabels;
    jsonFile >> imagenetLabels;
    int numClasses = imagenetLabels.size();

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/val2017";
    int batchSize = 200;
    int inputSize = 224;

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
    spdlog::info(">> misun: Total image files to process: {} = {} * {}", imageFiles.size(), totalNumMessages, batchSize);
    
    spdlog::info("Input tensor size: {}" , batchSize * 3 * inputSize * inputSize * sizeof(float));
    
    int64_t inputShape[] = {batchSize, 3, inputSize, inputSize};  // 배치 크기 batch_size
    std::shared_ptr<float[]> inputTensor(new float[batchSize * 3 * inputSize * inputSize + 8]);

    std::vector<int> jobIds;
    std::future<IPCReturn> futureReply;
    IPCReturn prevReply;
    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < totalNumMessages; i++) {
        std::chrono::high_resolution_clock::time_point preprocessStart, preprocessEnd;
        preprocessStart = std::chrono::high_resolution_clock::now();
        int64_t* inputTensorPtr = reinterpret_cast<int64_t*>(inputTensor.get());
        inputTensorPtr[0] = inputShape[0];
        inputTensorPtr[1] = inputShape[1];
        inputTensorPtr[2] = inputShape[2];
        inputTensorPtr[3] = inputShape[3];

        size_t startIdx = i * batchSize;
        size_t endIdx = std::min(startIdx + batchSize, imageFiles.size());

        for (size_t j = startIdx; j < endIdx; ++j) {
            const std::string& imageFile = imageFiles[j];
            std::vector<float> inputImage = preprocess_image(imageFile);
            std::copy(inputImage.begin(), inputImage.end(), inputTensor.get() + 8 + (j - startIdx) * inputImage.size());
        }

        std::shared_ptr<float[]> inputTensorToPass = inputTensor;
        inputTensor = std::shared_ptr<float[]>(new float[batchSize * 3 * inputSize * inputSize + 8]);
        auto waitStart = std::chrono::high_resolution_clock::now();
        preprocessEnd = waitStart;
        fprintf(stderr, "[results/preprocess_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(preprocessEnd - preprocessStart).count());
        // IPCReturn reply = client->requestVisionTransformerAsync(inputTensor);
        if (i > 0) {
            // std::chrono::high_resolution_clock::time_point waitStart = std::chrono::high_resolution_clock::now();
            prevReply = futureReply.get();
            // std::chrono::high_resolution_clock::time_point waitEnd = std::chrono::high_resolution_clock::now();
            // int64_t waitusec = std::chrono::duration_cast<std::chrono::microseconds>(waitEnd - waitStart).count();
            // fprintf(stderr, "[results/async_wait_time/mobilenetv2] %ld\n", waitusec);
        }
        futureReply = std::async(std::launch::async,
                                 &IPCClientBase::requestMobileNetV2Async,
                                 client.get(), inputTensorToPass);
        auto waitEnd = std::chrono::high_resolution_clock::now();
        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(waitEnd - waitStart).count();
        fprintf(stderr, "[results/async_wait_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), ipcDiff);
        if (i == 0) {
            continue;
        } else {
            if (prevReply.returnCode != 0) {
                spdlog::error("Error in requestMobileNetV2Async");
                break;
            }
        }
        std::chrono::high_resolution_clock::time_point postprocessStart, postprocessEnd;
        postprocessStart = std::chrono::high_resolution_clock::now();
        int64_t *outputShape = reinterpret_cast<int64_t *>(prevReply.data[0]);
        float *output = reinterpret_cast<float *>(outputShape + 2);

        std::vector<std::vector<float>> probabilities = service::Compute::softmax(output, batchSize, numClasses);
        std::vector<int> predictedClasses = service::Compute::argmax(probabilities, 1);

        for (int k = 0; k < batchSize; ++k) {
            std::string predictedLabel = imagenetLabels.at(std::to_string(predictedClasses[k]));
            spdlog::info(">> misun: [1] i={}, k={}, batchSize={}, index={}", i, k, batchSize, (i - 1) * batchSize + k);
            spdlog::info("File: {}, Predicted class: {} (class index: {})", imageFiles[(i - 1) * batchSize + k], predictedLabel, predictedClasses[k]);
            // predictedLabels[i] = imagenetLabels.at(std::to_string(predictedClasses[i]));
            // std::cout << "File: " << imagenetLabels[i] << ", Predicted class: " << predictedLabels[i] << " (class index: " << predictedClasses[i] << ")" << std::endl;
        }
        postprocessEnd = std::chrono::high_resolution_clock::now();
        fprintf(stderr, "[results/postprocess_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(postprocessEnd - postprocessStart).count());
    }

    prevReply = futureReply.get();
    if (prevReply.returnCode != 0) {
        return 1;
    }
    int64_t *outputShape = reinterpret_cast<int64_t *>(prevReply.data[0]);
    float *output = reinterpret_cast<float *>(outputShape + 2);
    numClasses = outputShape[1];
    bool backgroundClass = true;

    std::chrono::high_resolution_clock::time_point postprocessStart, postprocessEnd;
    postprocessStart = std::chrono::high_resolution_clock::now();
    std::vector<std::vector<float>> probabilities = service::Compute::softmax(output, batchSize, numClasses, backgroundClass);
    std::vector<int> predictedClasses = service::Compute::argmax(probabilities, 1);

    for (int k = 0; k < batchSize; ++k) {
        std::string predictedLabel = imagenetLabels.at(std::to_string(predictedClasses[k]));
        spdlog::info(">> misun: [2] totalNumMessages={}, k={}, batchSize={}, index={}", totalNumMessages, k, batchSize, (totalNumMessages - 1) * batchSize + k);
        spdlog::info("File: {}, Predicted class: {} (class index: {})", imageFiles[(totalNumMessages - 1) * batchSize + k], predictedLabel, predictedClasses[k]);
    }
    postprocessEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/postprocess_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(postprocessEnd - postprocessStart).count());

    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/total_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}

std::vector<float> preprocess_image(const std::string& image_path) {
    cv::Mat img = cv::imread(image_path);
    cv::resize(img, img, cv::Size(224, 224));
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
