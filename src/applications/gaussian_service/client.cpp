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

    ConfigsForServer config(std::string("command=kernel-service")+
                            ":service=gaussian");
                            // ":clipTitle=bunny.mp4");
    IPCReturn reply = client->configure(config);
    spdlog::info("Configuring server: {}", std::string("command=kernel-service")+
                            ":service=gaussian");
                            // ":clipTitle=bunny.mp4");

    if (reply.returnCode != 0) {
        spdlog::error("Failed to configure server");
        return 1;
    }

    auto& configResults = reply.results;
    int32_t totalNumMessages = service::Streaming::getTotalNumMessages("trail.mov");

    profiler.init(counters);
    auto start = std::chrono::steady_clock::now();
    totalNumMessages = totalNumMessages > 100 ? 100 : totalNumMessages;
    for (int i = 0; i < totalNumMessages; i++) {
        cv::Mat cvFrame = service::Streaming::getFrame("trail.mov", i);
        std::vector<uint8_t> frame = Serialization::serializeFrame(cvFrame);
        cv::imencode(".jpg", cvFrame, frame);
        profiler.record();
        auto ipcStart = std::chrono::steady_clock::now();
        IPCReturn reply = client->requestServiceGaussian(frame);
                                            //    "bunny.mp4");  // clipTitle = "bunny.mp4"
        auto ipcEnd = std::chrono::steady_clock::now();    
        profiler.pause();
        if (reply.returnCode != 0) {
            break;
        }
        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(ipcEnd - ipcStart).count();
        fprintf(stderr, "[results/handling_time/client/%s] %ld\n", IPCType.c_str(), ipcDiff);

    }
    auto end = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();

    profiler.finish();

    profiler.print();
    std::cout << "total_time=" << elapsed << " microseconds" << std::endl;

    fflush(stdout);
    fflush(stderr);
    return 0;
}