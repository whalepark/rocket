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

std::vector<int> asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
              CircularBuffer<int>& inputBuffer,
              int totalNumMessages,
              int oneBufferSize);

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int sizeInKB = 64; // Default size in KB
    int totalNumMessages = 20; // Default number of messages
    bool cacheTest = false; // Default cache test flag
    if (argc >= 3) {
        sizeInKB = std::stoi(argv[2]);
        if (argc >= 4) {
            cacheTest = std::string(argv[3]) == "cache";
        }
    } 

    size_t sizes[] = {async_ipc::Constants::MAX_SIZE_OF_DATA, async_ipc::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    spdlog::set_level(spdlog::level::info);

    bool dynamicBuffer = true;
    auto client = std::make_shared<async_ipc::AsyncIPCClient>(
        "param_sensitivity", async_ipc::Mode::ASYNC, dynamicBuffer, numSizes, sizes
    );
    client->setMemoryPinned(true);
    // SYNC/ASYNC, DYNAMIC_BUFFER/STATIC_BUFFER, numSizes, sizes (last two are for static buffer)
    constexpr int bufferDepth = 5;
    const size_t oneBufferSize = sizeInKB * 1024 / sizeof(int);
    CircularBuffer<int> inputBuffer{bufferDepth, oneBufferSize};

    auto start = std::chrono::high_resolution_clock::now();
    auto input = inputBuffer.getWritePtr().get();

    auto preProcessStart = std::chrono::high_resolution_clock::now();
    service::Compute::generateRandomNumber(oneBufferSize, input);
    int stride = 64/sizeof(int);
    int numOfElement = sizeInKB * 1024 / sizeof(int) / stride;
    int prev = 0;
    for (int i = 0; i < numOfElement; i++) {
        prev = input[i * stride] + prev;
        input[i * stride] = prev;
    }
    input[0] = oneBufferSize; // first element is the size
    input[1] = cacheTest ? 1 : 0; // second element is the cache test flag
    auto preProcessEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/preprocess_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
    inputBuffer.incrementWritePtr();

    auto pipelineStart = std::chrono::high_resolution_clock::now();
    std::vector<int> jobIds = asyncPipeline(client,
                                            inputBuffer, 
                                            totalNumMessages, 
                                            oneBufferSize);
    auto pipelineEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/pipeline/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(pipelineEnd - pipelineStart).count());
    
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    long int postproc = 0;
    fprintf(stderr, "[results/postprocess_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), postproc);
    fprintf(stderr, "[results/total_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}

std::vector<int>
asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
              CircularBuffer<int>& inputBuffer,
              int totalNumMessages,
              int oneBufferSize) {
    std::vector<int> jobIds(totalNumMessages);
    for (int i = 0; i < totalNumMessages; ++i) {
        auto input = inputBuffer.getReadPtr().get();
        auto ipcStart = std::chrono::high_resolution_clock::now();
        async_ipc::Response reply = client->paramSensitivity(input, oneBufferSize);
        auto ipcEnd = std::chrono::high_resolution_clock::now();
        inputBuffer.incrementReadPtr();

        if (reply.returnCode != 0) {
            throw std::runtime_error("Failed to request VIT");
            break;
        } else {
            // spdlog::info(">> misun inputShape[1]: ({}, {}, {}, {}), reply.returnCode: {}, reply.jobId: {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3], reply.returnCode, reply.jobId);
        }
        jobIds[i] = reply.jobId;
        if (i < totalNumMessages - 1) {
            auto input = inputBuffer.getWritePtr().get();
            auto preProcessStart = std::chrono::high_resolution_clock::now();
            service::Compute::generateRandomNumber(oneBufferSize, input);
            input[0] = oneBufferSize; // first element is the size
            input[1] = 0; // second element is the cache test flag
            auto preProcessEnd = std::chrono::high_resolution_clock::now();
            fprintf(stderr, "[results/preprocess_time/mobilenetv2/%s] %ld\n", "async", std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
            inputBuffer.incrementWritePtr();
            // preProcess(inputTensor, inputShape, imageFiles, i + 1, batchSize, numBatches, batchedInputTensorSize);
        }
    }
    return jobIds;
}
