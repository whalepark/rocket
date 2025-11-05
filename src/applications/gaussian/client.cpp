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
    auto client = create_client_object(IPCType);
    // auto client = create_client_object(IPCType, true);

    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    spdlog::set_level(spdlog::level::info);

    profile::Profiler profiler(IPCType, "client");
    std::vector<profile::Counters> counters = {
        profile::Counters::TIME,
        profile::Counters::PAGEFAULT,
    };

    std::string resultingDir = std::string(APPLICATION_OUTPUT_DIR) + "/streaming/" + std::to_string(getpid()) + "/frame";
    misun::Utils::makeDir(resultingDir);
    misun::Utils::removeFilesInDir(resultingDir);

    ConfigsForServer config(std::string("command=streaming")+
                            ":clipTitle=trail.mov");
                            // ":clipTitle=bunny.mp4");
    IPCReturn reply = client->configure(config);
    spdlog::info("Configuring server: {}", std::string("command=streaming")+
                            ":clipTitle=trail.mov");
                            // ":clipTitle=bunny.mp4");

    if (reply.returnCode != 0) {
        spdlog::error("Failed to configure server");
        return 1;
    }

    auto& configResults = reply.results;
    int32_t totalNumMessages = std::any_cast<int>(configResults["totalNumMessages"]);

    if (PAPI_library_init(PAPI_VER_CURRENT) != PAPI_VER_CURRENT) {
        spdlog::error("PAPI library init error!");
        return 1;
    }

    int eventSet = PAPI_NULL;
    if (PAPI_create_eventset(&eventSet) != PAPI_OK) {
        spdlog::error("PAPI create event set error!");
        return 1;
    }
    int papiEvents[] = { PAPI_L3_TCA, PAPI_L3_TCM };
    long long papiCounters[] = {0, 0};
    for (int i = 0; i < sizeof(papiEvents) / sizeof(papiEvents[0]); i++) {
        if (PAPI_add_event(eventSet, papiEvents[i]) != PAPI_OK) {
            spdlog::error("PAPI add event error!");
            return 1;
        }
    }
    if (PAPI_start(eventSet) != PAPI_OK) {
        spdlog::error("PAPI start error!");
        return 1;
    }

    profiler.init(counters);
    auto start = std::chrono::steady_clock::now();
    totalNumMessages = totalNumMessages > 100 ? 100 : totalNumMessages;
    for (int i = 0; i < totalNumMessages; i++) {
    // for (int i = 0; i < 10; i++) {
        profiler.record();
        auto ipcStart = std::chrono::steady_clock::now();
        IPCReturn reply = client->requestFrameGaussian(i,          // frameId = i,
                                                       i-1,        // prevFrameId = i-1,
                                                       "trail.mov");
                                            //    "bunny.mp4");  // clipTitle = "bunny.mp4"
        auto ipcEnd = std::chrono::steady_clock::now();    
        profiler.pause();
        if (reply.returnCode != 0) {
            break;
        }
        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(ipcEnd - ipcStart).count();
        fprintf(stderr, "[results/handling_time/client/%s] %ld\n", IPCType.c_str(), ipcDiff);

        cv::Mat frame = Serialization::deserializeFrame(reply.getPayload(), reply.getPayloadSize());
        misun::Utils::makeDir(resultingDir);
        imwrite(resultingDir +"/"+std::to_string(i)+".jpg", frame);
    }
    auto end = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();

    profiler.finish();

    if (PAPI_stop(eventSet, papiCounters) != PAPI_OK) {
        spdlog::error("PAPI stop error!");
        return 1;
    }
    if (PAPI_cleanup_eventset(eventSet) != PAPI_OK) {
        spdlog::error("PAPI cleanup event set error!");
        return 1;
    }
    fprintf(stderr, "[results/L3_TCA/client/%s] %lld\n", IPCType.c_str(), papiCounters[0]);
    fprintf(stderr, "[results/L3_TCM/client/%s] %lld\n", IPCType.c_str(), papiCounters[1]);
    profiler.print();
    std::cout << "total_time=" << elapsed << " microseconds" << std::endl;

    fflush(stdout);
    fflush(stderr);
    return 0;
}