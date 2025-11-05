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


int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int totalNumMessages = 20;
    int sizeInKB = 64; // Default size in KB
    bool cacheTest = false; // Default cache test flag
    if (argc >= 3) {
        sizeInKB = std::stoi(argv[2]);
        if (argc >= 4) {
            cacheTest = std::string(argv[3]) == "cache";
        }
    } 

    size_t sizes[] = {shmem::Constants::MAX_SIZE_OF_DATA, shmem::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    bool memoryPinned = true;
    auto client = create_client_object(IPCType, memoryPinned, numSizes, sizes); // IPCType, memoryPinned, size of each buffer, number of buffers
    int size = static_cast<int>(std::sqrt(sizeInKB * 1024 / sizeof(int)));

    std::vector<int> jobIds;
    std::future<IPCReturn> futureReply;
    IPCReturn prevReply;
    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < totalNumMessages; i++) {
        std::chrono::high_resolution_clock::time_point preprocessStart, preprocessEnd;
        preprocessStart = std::chrono::high_resolution_clock::now();
        auto inputTensor = service::Compute::generateRandomNumber(sizeInKB * 1024 / sizeof(int));
        int stride = 64/sizeof(int);
        int numOfElement = sizeInKB * 1024 / sizeof(int) / stride;
        int prev = 0;
        for (int i = 0; i < numOfElement; i++) {
            prev = inputTensor[i * stride] + prev;
            inputTensor[i * stride] = prev;
        }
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
                                 &IPCClientBase::paramSensitivityAsync,
                                 client.get(), inputTensor, sizeInKB * 1024, cacheTest);
        auto waitEnd = std::chrono::high_resolution_clock::now();
        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(waitEnd - waitStart).count();
        fprintf(stderr, "[results/async_wait_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), ipcDiff);
        if (i == 0) {
            continue;
        } else {
            if (prevReply.returnCode != 0) {
                spdlog::error("Error in paramSensitivityAsync");
                break;
            }
        }
        fprintf(stderr, "[results/postprocess_time/mobilenetv2/%s] 0\n", IPCType.c_str());
    }

    prevReply = futureReply.get();
    if (prevReply.returnCode != 0) {
        return 1;
    }

    fprintf(stderr, "[results/postprocess_time/mobilenetv2/%s] 0\n", IPCType.c_str());

    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/total_time/mobilenetv2/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}
