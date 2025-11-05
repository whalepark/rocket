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
#include <xgboost/c_api.h>

#include "spdlog/spdlog.h"
#include "ipc/ipc_client.hpp"
#include "profile/profiler.hpp"
#include "ipc/configs.hpp"

#include "misc/constants.h"
#include "misc/utils.hpp"
#include "misc/streaming.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

struct DataRow {
    // std::vector<float> features; // 30 features
    float features[30];
    int target;                  // target value: 0 or 1
};

std::shared_ptr<float[]> preprocess(const std::string &filename);
void postprocess(const float *predictions, std::shared_ptr<float[]> data);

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

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/xgboost";
    std::vector<std::string> files;
    for (const auto& entry : fs::directory_iterator(datasetPath)) {
        if (entry.path().extension() == ".csv") {
            files.push_back(entry.path().string());
            if (files.size() >= totalNumMessages) break;  // n개의 파일만 읽기
        }
    }
    std::vector<int> jobIds;
    std::future<IPCReturn> futureReply;
    IPCReturn prevReply;
    std::shared_ptr<float[]> dataset;
    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < totalNumMessages; i++) {
        spdlog::info("{}/{} File: {}", i, totalNumMessages, files[i]);
        std::string filename = files[i];
        // std::vector<DataRow> dataset = preprocess(filename);
        std::chrono::high_resolution_clock::time_point preProcessStart = std::chrono::high_resolution_clock::now();
        dataset = preprocess(filename);
        if (dataset == nullptr) {
            spdlog::error("Failed to preprocess dataset: {}", filename);
            return 1;
        }
        std::chrono::high_resolution_clock::time_point preProcessEnd = std::chrono::high_resolution_clock::now();
        size_t *header = reinterpret_cast<size_t *>(dataset.get());
        size_t numRows = header[0];
        size_t numCols = header[1];

        if (i > 0) {
            prevReply = futureReply.get();
        }

        std::chrono::high_resolution_clock::time_point ipcStart = std::chrono::high_resolution_clock::now();
        futureReply = std::async(std::launch::async,
                                 &IPCClientBase::requestXGBoostPrediction,
                                 client.get(), dataset);
        std::chrono::high_resolution_clock::time_point ipcEnd = std::chrono::high_resolution_clock::now();
        if (i == 0) {
            continue;
        } else {
            if (prevReply.returnCode != 0) {
                spdlog::error("Error in requestXGBoostPrediction");
                break;
            }
        }
        // float *predictions = reinterpret_cast<float *>(reply.data[0]);
        float *predictions = reinterpret_cast<float *>(prevReply.data[0]);

        std::chrono::high_resolution_clock::time_point postProcessStart = std::chrono::high_resolution_clock::now();
        postprocess(predictions, dataset);
        std::chrono::high_resolution_clock::time_point postProcessEnd = std::chrono::high_resolution_clock::now();

        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(ipcEnd - ipcStart).count();
        int64_t postProcess = std::chrono::duration_cast<std::chrono::microseconds>(postProcessEnd - postProcessStart).count();
        int64_t preProcess = std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count();
        fprintf(stderr, "[results/preprocess_time/client/%s] %ld\n", IPCType.c_str(), preProcess);
        fprintf(stderr, "[results/handling_time/client/%s] %ld\n", IPCType.c_str(), ipcDiff);
        fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), postProcess);
    }

    prevReply = futureReply.get();
    if (prevReply.returnCode != 0) {
        spdlog::error("Error in requestXGBoostPrediction");
        return 1;
    }
    float *predictions = reinterpret_cast<float *>(prevReply.data[0]);
    std::chrono::high_resolution_clock::time_point postProcessStart = std::chrono::high_resolution_clock::now();
    postprocess(predictions, dataset);
    std::chrono::high_resolution_clock::time_point postProcessEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(postProcessEnd - postProcessStart).count());

    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/total_time/client/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}

std::shared_ptr<float[]> preprocess(const std::string &filename) {
    // std::vector<DataRow> dataset;
    std::ifstream file(filename);
    // Create a shared pointer with enough memory for all data rows
    // Each row has 31 floats (30 features + 1 target)
    const size_t MAX_ROWS = 120 * 1024 * 1024 / sizeof(float) / 31; // ~120MB of data
    std::shared_ptr<float[]> dataset(new float[MAX_ROWS * 31]);
    if (!file.is_open()) {
        std::cerr << "Error opening file: " << filename << std::endl;
        return dataset;
    }

    std::string line;
    // skip header (1st line: feature names)
    std::getline(file, line);

    size_t numRows = 0;
    const int featureCount = 30; // number of features
    float* afterHeader = dataset.get() + 2; // skip first two elements (numRows, numFeatures)
    while (std::getline(file, line)) {
        std::stringstream ss(line);
        std::string token;
        DataRow row;

        // read features
        for (int i = 0; i < featureCount; ++i) {
            if (!std::getline(ss, token, ',')) break;
            try {
                // row.features.push_back(std::stof(token));
                row.features[i] = std::stof(token);
            } catch (std::exception &e) {
                // row.features.push_back(0.0f);
                row.features[i] = 0.0f;
            }
        }
        // last token is target value
        if (std::getline(ss, token, ',')) {
            try {
                row.target = std::stoi(token);
            } catch (std::exception &e) {
                row.target = 0;
            }
        }
        // dataset.push_back(row);
        // std::copy(afterHeader + numRows * 31, afterHeader + (numRows + 1) * 31, row);
        // spdlog::info("sizeof(DataRow): {}", sizeof(DataRow));s
        std::memcpy(afterHeader + numRows * 31, &row, sizeof(DataRow));
        numRows++;
    }
    // Store numRows as an integer in the first position
    size_t* header = reinterpret_cast<size_t*>(dataset.get());
    header[0] = static_cast<size_t>(numRows);
    header[1] = static_cast<size_t>(featureCount);

    file.close();
    return dataset;
}

void postprocess(const float *predictions, std::shared_ptr<float[]> data) {
    // if (predictions.size() != data.size()) {
    //     std::cerr << "Prediction size does not match data size!" << std::endl;
    //     return;
    // }
    // int correct = 0;
    // for (size_t i = 0; i < predictions.size(); ++i) {
    //     int predicted_label = (predictions[i] >= 0.5) ? 1 : 0;
    //     std::cout << "Row " << i 
    //               << " - Prediction: " << predictions[i] 
    //               << " (Label: " << predicted_label 
    //               << "), Actual: " << data[i].target << std::endl;
    //     if (predicted_label == data[i].target)
    //         correct++;
    // }
    // double accuracy = static_cast<double>(correct) / predictions.size();
    // std::cout << "Accuracy: " << accuracy * 100 << "%" << std::endl;

    if (predictions == nullptr || data == nullptr) {
        spdlog::error("Invalid input data");
        return;
    }

    int correct = 0;
    size_t* header = reinterpret_cast<size_t*>(data.get());
    size_t numRows = header[0];
    size_t numCols = header[1];

    for (size_t i = 0; i < numRows; ++i) {
        int predictedLabel = (predictions[i] >= 0.5) ? 1 : 0;
        if (i % 1000 == 0) {
            std::cout << "Row " << i 
                  << " - Prediction: " << predictions[i] 
                  << " (Label: " << predictedLabel 
                  << "), Actual: " << data[2 + i * 31 + 30] << std::endl;
        }
        if (predictedLabel == data[2 + i * 31 + 30])
            correct++;
    }
    double accuracy = static_cast<double>(correct) / numRows;
    std::cout << "Accuracy: " << accuracy * 100 << "%" << std::endl;
}