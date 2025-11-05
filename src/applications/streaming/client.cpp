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
    spdlog::set_level(spdlog::level::debug);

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
    spdlog::debug("totalNumMessages: {}", totalNumMessages);


    profiler.init(counters);
    auto start = std::chrono::steady_clock::now();
    totalNumMessages = totalNumMessages > 100 ? 100 : totalNumMessages;
    for (int i = 0; i < totalNumMessages; i++) {
    // for (int i = 0; i < 10; i++) {
        spdlog::debug("Requesting frame: {}/{}", i+1, 7);
        profiler.record();
        // auto start = std::chrono::steady_clock::now();
        IPCReturn reply = client->requestFrame(i,          // frameId = i,
                                               i-1,        // prevFrameId = i-1,
                                               "trail.mov");
                                            //    "bunny.mp4");  // clipTitle = "bunny.mp4"
        // auto end = std::chrono::steady_clock::now();
        profiler.pause();
        // int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        // Time taken to get a frame
        // spdlog::debug("Time: {}", diff);
        if (reply.returnCode != 0) {
            break;
        }
        cv::Mat frame = Serialization::deserializeFrame(reply.getPayload(), reply.getPayloadSize());
        misun::Utils::makeDir(resultingDir);
        if (frame.empty()) {
            spdlog::error("Frame is empty, {}, size={}", i, reply.getPayloadSize());
            break;
        }
        imwrite(resultingDir +"/"+std::to_string(i)+".jpg", frame);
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