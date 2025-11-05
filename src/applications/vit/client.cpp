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

    size_t sizes[] = {shmem::Constants::MAX_SIZE_OF_DATA, shmem::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    bool memoryPinned = true;
    auto client = create_client_object(IPCType, memoryPinned, numSizes, sizes); // IPCType, memoryPinned, size of each buffer, number of buffers

    std::ifstream jsonFile(std::string(RESOURCES_DIR)+"/imagenet_labels.json");
    if (!jsonFile.is_open()) {
        spdlog::error("Failed to open imagenet_labels.json");
        return 1;
    }
    json imagenetLabels;
    jsonFile >> imagenetLabels;
    int numClasses = imagenetLabels.size();

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/val2017";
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

    std::shared_ptr<float[]> inputTensor(new float[batchSize * 3 * inputSize * inputSize + 8]);
    int64_t inputShape[] = {batchSize, 3, inputSize, inputSize};  // 배치 크기 batch_size

    std::vector<int> jobIds;
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < totalNumMessages; i++) {
        auto preProcessStart = std::chrono::high_resolution_clock::now();
        int64_t* inputTensorPtr = reinterpret_cast<int64_t*>(inputTensor.get());
        inputTensorPtr[0] = inputShape[0];
        inputTensorPtr[1] = inputShape[1];
        inputTensorPtr[2] = inputShape[2];
        inputTensorPtr[3] = inputShape[3];

        size_t startIdx = i * batchSize;
        size_t endIdx = std::min(startIdx + batchSize, imageFiles.size());

        for (size_t j = startIdx; j < endIdx; ++j) {
            const std::string& imageFile = imageFiles[j];
            // spdlog::info("Processing image: {}", imageFile);
            std::vector<float> inputImage = preprocess_image(imageFile);
            std::copy(inputImage.begin(), inputImage.end(), inputTensor.get() + 8 + (j - startIdx) * inputImage.size());
        }
        auto preProcessEnd = std::chrono::high_resolution_clock::now();
        auto ipcStart = std::chrono::high_resolution_clock::now();
        IPCReturn reply = client->requestVisionTransformer(inputTensor);
        auto ipcEnd = std::chrono::high_resolution_clock::now();
        if (reply.returnCode != 0) {
            break;
        }
        int64_t *outputShape = reinterpret_cast<int64_t *>(reply.data[0]);
        float *output = reinterpret_cast<float *>(outputShape + 2);
        numClasses = outputShape[1];
        bool backgroundClass = true;

        auto postProcessStart = std::chrono::high_resolution_clock::now();
        std::vector<std::vector<float>> probabilities = service::Compute::softmax(output, batchSize, numClasses, backgroundClass);
        std::vector<int> predictedClasses = service::Compute::argmax(probabilities, 1);

        for (int k = 0; k < batchSize; ++k) {
            std::string predictedLabel = imagenetLabels.at(std::to_string(predictedClasses[k]));
            spdlog::info("File: {}, Predicted class: {} (class index: {})", imageFiles[i * batchSize + k], predictedLabel, predictedClasses[k]);
            // // predictedLabels[i] = imagenetLabels.at(std::to_string(predictedClasses[i]));
            // // std::cout << "File: " << imagenetLabels[i] << ", Predicted class: " << predictedLabels[i] << " (class index: " << predictedClasses[i] << ")" << std::endl;
        }
        auto postProcessEnd = std::chrono::high_resolution_clock::now();
        // spdlog::info("File: {}, Predicted class: {} (class index: {})", \
        //              imageFiles[i * batchSize],
        //              imagenetLabels.at(std::to_string(predictedClasses[0])),
        //              predictedClasses[0]);
        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(ipcEnd - ipcStart).count();
        int64_t postProcess = std::chrono::duration_cast<std::chrono::microseconds>(postProcessEnd - postProcessStart).count();
        int64_t preProcess = std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count();
        fprintf(stderr, "[results/preprocess_time/client/%s] %ld\n", IPCType.c_str(), preProcess);
        fprintf(stderr, "[results/handling_time/client/%s] %ld\n", IPCType.c_str(), ipcDiff);
        fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), postProcess);


    }

    auto end = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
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
