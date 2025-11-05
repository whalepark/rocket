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
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < totalNumMessages; i++) {
        auto preProcessStart = std::chrono::high_resolution_clock::now();
        auto inputTensor = service::Compute::generateRandomNumber(sizeInKB * 1024 / sizeof(int));
        int stride = 64/sizeof(int);
        int numOfElement = sizeInKB * 1024 / sizeof(int) / stride;
        int prev = 0;
        for (int i = 0; i < numOfElement; i++) {
            prev = inputTensor[i * stride] + prev;
            inputTensor[i * stride] = prev;
        }
        auto preProcessEnd = std::chrono::high_resolution_clock::now();

        auto ipcStart = std::chrono::high_resolution_clock::now();
        IPCReturn reply = client->paramSensitivity(inputTensor, sizeInKB * 1024, cacheTest);
        auto ipcEnd = std::chrono::high_resolution_clock::now();
        if (reply.returnCode != 0) {
            break;
        }

        // auto postProcessStart = std::chrono::high_resolution_clock::now();
        // // no post process in this app
        // auto postProcessEnd = std::chrono::high_resolution_clock::now();
        // spdlog::info("File: {}, Predicted class: {} (class index: {})", \
        //              imageFiles[i * batchSize],
        //              imagenetLabels.at(std::to_string(predictedClasses[0])),
        //              predictedClasses[0]);
        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(ipcEnd - ipcStart).count();
        int64_t postProcess = 0;
        int64_t preProcess = std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count();
        fprintf(stderr, "[results/preprocess_time/client/%s] %ld\n", IPCType.c_str(), preProcess);
        fprintf(stderr, "[results/handling_time/client/%s] %ld\n", IPCType.c_str(), ipcDiff);
        fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), postProcess);


    }

    auto end = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/total_time/client/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}
