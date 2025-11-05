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

struct DataRow {
    // std::vector<float> features; // 30 features
    float features[30];
    int target;                  // target value: 0 or 1
};

int preprocess(const std::string &filename, 
               float *dataset,
               std::vector<std::shared_ptr<int[]>>& labels,
               size_t& numRows);
void postprocess(const float *predictions,
                 size_t numRows,
                 std::shared_ptr<int[]> labels);
std::vector<int> asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
                               CircularBuffer<float>& inputBuffer,
                               int totalNumMessages,
                               const std::vector<std::string>& files, 
                               std::vector<std::shared_ptr<int[]>>& labels);
int postprocessAll(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
                    const std::vector<int>& jobIds,
                    int totalNumMessages,
                    size_t numRows,
                    const std::vector<std::shared_ptr<int[]>>& labels);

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

    // IPCType, memoryPinned, size of each buffer, number of buffers
    bool dynamicBuffer = true;
    auto client = std::make_shared<async_ipc::AsyncIPCClient>(
        "xgboost", async_ipc::Mode::ASYNC, dynamicBuffer, numSizes, sizes
    );
    client->setMemoryPinned(true);
    // SYNC/ASYNC, DYNAMIC_BUFFER/STATIC_BUFFER, numSizes, sizes (last two are for static buffer)

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/xgboost";
    std::vector<std::string> files;
    std::vector<std::shared_ptr<int[]>> labels;
    for (const auto& entry : fs::directory_iterator(datasetPath)) {
        if (entry.path().extension() == ".csv") {
            files.push_back(entry.path().string());
            if (files.size() >= totalNumMessages) break;  // n개의 파일만 읽기
        }
    }
    size_t numBuffers = 5;
    size_t sizeOfBuffer = 120 * 1024 * 1024 / sizeof(float); // 120MB in 4B (float)
    CircularBuffer<float> inputBuffers{numBuffers, sizeOfBuffer};
    float *inputBuffer = inputBuffers.getWritePtr().get();
    size_t numRows = 0;
    auto start = std::chrono::high_resolution_clock::now();
    auto preProcessStart = std::chrono::high_resolution_clock::now();
    if (preprocess(files[0], inputBuffer, labels, numRows)) {
        spdlog::error("Failed to preprocess the data");
        return -1;
    }
    auto preProcessEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/preprocess_time/client/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
    inputBuffers.incrementWritePtr();
    auto pipelineStart = std::chrono::high_resolution_clock::now();
    std::vector<int> jobIds = asyncPipeline(client, 
                                            inputBuffers,
                                            totalNumMessages,
                                            files,
                                            labels);
    auto pipelineEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/pipeline/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(pipelineEnd - pipelineStart).count());
    auto postProcStart = std::chrono::high_resolution_clock::now();
    if (postprocessAll(client, jobIds, totalNumMessages, numRows, labels)) {
        spdlog::error("Failed to postprocess the data");
        return -1;
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    auto postproc = std::chrono::duration_cast<std::chrono::microseconds>(end - postProcStart).count();
    fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), postproc);
    fprintf(stderr, "[results/total_time/client/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}

int preprocess(const std::string &filename, float *dataset, std::vector<std::shared_ptr<int[]>>& labels, size_t& numRows) {
    // std::vector<DataRow> dataset;
    std::ifstream file(filename);
    // Create a shared pointer with enough memory for all data rows
    // Each row has 31 floats (30 features + 1 target)
    const size_t MAX_ROWS = 120 * 1024 * 1024 / sizeof(float) / 31; // ~120MB of data
    // std::shared_ptr<float[]> dataset(new float[MAX_ROWS * 31]);
    if (!file.is_open()) {
        spdlog::error("Failed to open file: {}", filename);
        return -1;
    }
    // Prepare space for labels
    std::shared_ptr<int[]> label(new int[MAX_ROWS]);
    labels.push_back(label);

    std::string line;
    // skip header (1st line: feature names)
    std::getline(file, line);

    numRows = 0;
    const int featureCount = 30; // number of features
    float* afterHeader = dataset + 2; // skip first two elements (numRows, numFeatures)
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
            label[numRows] = static_cast<float>(row.target);
        }
        // dataset.push_back(row);
        // std::copy(afterHeader + numRows * 31, afterHeader + (numRows + 1) * 31, row);
        // spdlog::info("sizeof(DataRow): {}", sizeof(DataRow));s
        std::memcpy(afterHeader + numRows * 31, &row, sizeof(DataRow));
        numRows++;
    }
    // Store numRows as an integer in the first position
    size_t* header = reinterpret_cast<size_t*>(dataset);
    header[0] = static_cast<size_t>(numRows);
    header[1] = static_cast<size_t>(featureCount);

    file.close();
    return 0;
}

void postprocess(const float *predictions, size_t numRows, std::shared_ptr<int[]> labels) {
    if (predictions == nullptr || labels == nullptr) {
        spdlog::error("Invalid input data");
        return;
    }
    int correct = 0;

    for (size_t i = 0; i < numRows; ++i) {
        int predictedLabel = (predictions[i] >= 0.5) ? 1 : 0;
        if (i % 1000 == 0) {
            std::cout << "Row " << i 
                  << " - Prediction: " << predictions[i] 
                  << " (Label: " << predictedLabel 
                  << "), Actual: " << labels[i] << std::endl;
        }
        if (predictedLabel == labels[i])
            correct++;
    }
    double accuracy = static_cast<double>(correct) / numRows;
    std::cout << "Accuracy: " << accuracy * 100 << "%" << std::endl;
}

std::vector<int> asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
                               CircularBuffer<float>& inputBuffers,
                               int totalNumMessages,
                               const std::vector<std::string>& files, 
                               std::vector<std::shared_ptr<int[]>>& labels) {
    std::vector<int> jobIds(totalNumMessages);
    for (int i = 0; i < totalNumMessages; ++i) {
        auto curInputBuffer = inputBuffers.getReadPtr().get();
        auto ipcStart = std::chrono::high_resolution_clock::now();
        async_ipc::Response reply = client->requestXGBoost(curInputBuffer);
        auto ipcEnd = std::chrono::high_resolution_clock::now();
        inputBuffers.incrementReadPtr();

        if (reply.returnCode != 0) {
            throw std::runtime_error("Failed to request VIT");
            break;
        } else {
            size_t *header = reinterpret_cast<size_t *>(curInputBuffer);
            size_t numRows = header[0];
            size_t numCols = header[1];
        }
        jobIds[i] = reply.jobId;
        if (i < totalNumMessages - 1) {
            size_t numRows = 0;
            auto dataToProcess = inputBuffers.getWritePtr().get();
            auto preProcessStart = std::chrono::high_resolution_clock::now();
            preprocess(files[i + 1], dataToProcess, labels, numRows);
            auto preProcessEnd = std::chrono::high_resolution_clock::now();
            size_t *header = reinterpret_cast<size_t *>(dataToProcess);
            numRows = header[0];
            size_t numCols = header[1];
            fprintf(stderr, "[results/preprocess_time/xgboost/pl] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
            inputBuffers.incrementWritePtr();
        }
    }
    return jobIds;
}

int postprocessAll(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
                    const std::vector<int>& jobIds,
                    int totalNumMessages,
                    size_t numRows,
                    const std::vector<std::shared_ptr<int[]>>& labels) {
    for (int i = 0; i < totalNumMessages; ++i) {
        int jobId = jobIds[i];
        async_ipc::TaskStatus status = async_ipc::TaskStatus::PENDING;
        uint64_t returnOffset = 0;
        int delay = 300 * 1000; // 300ms
        auto waitStart = std::chrono::high_resolution_clock::now();
        while (status != async_ipc::TaskStatus::COMPLETED) {
            async_ipc::QueryResponse reply = client->queryXGBoost(jobId);
            if (reply.returnCode != 0) {
                spdlog::error("Error in queryXGBoost");
                throw std::runtime_error("Error in queryXGBoost");
            }
            status = static_cast<async_ipc::TaskStatus>(reply.status);
            returnOffset = reply.returnOffset;
            if (status == async_ipc::TaskStatus::IN_PROGRESS) {
                continue;
            } else if (status == async_ipc::TaskStatus::PENDING) {
                usleep(delay);
                delay = (delay / 2 > 1000) ? delay / 2 : 1000;
            }
        }
        auto waitEnd = std::chrono::high_resolution_clock::now();

        fprintf(stderr, "[results/async_wait_time/xgboost/pl] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(waitEnd - waitStart).count());

        if (status == async_ipc::TaskStatus::FAILED) {
            spdlog::error("Failed to process job {}", jobId);
            throw std::runtime_error("Failed to process job");
        }

        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(client->getLocalBuffer()->getBuffer()) + returnOffset;
        float *output = reinterpret_cast<float *>(baseAddr);
        postprocess(output, numRows, labels[i]);
    }
    return 0;
}