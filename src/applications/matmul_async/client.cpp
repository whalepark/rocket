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

#include <papi.h>

#include "spdlog/spdlog.h"
#include "ipc/ipc_client.hpp"
#include "profile/profiler.hpp"
#include "ipc/configs.hpp"

#include "misc/constants.h"
#include "misc/utils.hpp"
#include "misc/streaming.hpp"

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int totalNumMessages;
    if (argc >= 3) {
        totalNumMessages = std::stoi(argv[2]);
    } else {
        totalNumMessages = 10; // Default value
    }
    int arraySize;
    if (argc >= 4) {
        arraySize = std::stoi(argv[3]);
    } else {
        arraySize = 4096; // Default value
    }

    
    size_t sizes[] = {arraySize * arraySize * sizeof(int), arraySize * arraySize * sizeof(int)};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    auto client = create_client_object(IPCType, false, numSizes, sizes);
    // auto client = create_client_object(IPCType, true);

    std::srand(1989);
    spdlog::set_level(spdlog::level::info);
    
    std::shared_ptr<int[]> a = service::Compute::generateMatrixInt(arraySize);
    std::shared_ptr<int[]> b = service::Compute::generateMatrixInt(arraySize);

    // profiler.init(counters);
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < totalNumMessages; i++) {
        // profiler.record();
        auto ipcStart = std::chrono::steady_clock::now();

        auto c = a;
        auto d = b;
        // IPCReturn = client->requestMatmul(c, d, arraySize);
        std::future<IPCReturn> futureReply = std::async(std::launch::async,
                                                        &IPCClientBase::requestMatmulAsync,
                                                        client.get(), std::cref(c), std::cref(d), arraySize);
        a = service::Compute::generateMatrixInt(arraySize);
        b = service::Compute::generateMatrixInt(arraySize);
        volatile std::shared_ptr<int[]> e = service::Compute::addMatrices(a.get(), b.get(), arraySize);
        IPCReturn reply = futureReply.get();

        auto ipcEnd = std::chrono::steady_clock::now();    
        // profiler.pause();
        if (reply.returnCode != 0) {
            break;
        }
        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(ipcEnd - ipcStart).count();
        fprintf(stderr, "[results/handling_time/client/%s] %ld\n", IPCType.c_str(), ipcDiff);

    }
    auto end = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();

    // profiler.finish();

    // if (PAPI_stop(eventSet, papiCounters) != PAPI_OK) {
    //     spdlog::error("PAPI stop error!");
    //     return 1;
    // }
    // if (PAPI_cleanup_eventset(eventSet) != PAPI_OK) {
    //     spdlog::error("PAPI cleanup event set error!");
    //     return 1;
    // }
    // fprintf(stderr, "[results/L3_TCA/client/%s] %lld\n", IPCType.c_str(), papiCounters[0]);
    // fprintf(stderr, "[results/L3_TCM/client/%s] %lld\n", IPCType.c_str(), papiCounters[1]);
    fprintf(stderr, "[results/total_time/client/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}