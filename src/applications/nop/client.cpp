#include <iostream>
#include <sstream>
#include <memory>
#include <string>
#include <algorithm>
#include <cstdio>
#include <chrono>
#include <vector>
#include <random>
#include <ctime>
#include <cstdlib>

#include "profile/profiler.hpp"
#include "ipc/ipc_client.hpp"

const char getRandomChar();

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    uint32_t messageCount = std::atoi(argv[2]);
    size_t messageSize = std::atoi(argv[3]);
    std::string message(messageSize, 'a');
    auto client = create_client_object(IPCType);

    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    spdlog::set_level(spdlog::level::info);

    profile::Profiler profiler(IPCType, "client");
    std::vector<profile::Counters> counters;
    if (argc > 4) {
        std::string eventsString = argv[4];
        std::istringstream iss(eventsString);
        std::string eventString;
        while (std::getline(iss, eventString, ',')) {
            profile::Counters event = profile::stringToCounter(eventString.c_str());
            counters.push_back(event);
        }
    } else {
        counters.push_back(profile::Counters::TIME);
        counters.push_back(profile::Counters::MEMOP);
    }
    profiler.init(counters);
    
    for(auto i = 0; i<messageCount; i++) {
        const char randomChar = getRandomChar();
        message.assign(messageSize, randomChar);

        profiler.record();
        std::string reply = client->nop(message);
        profiler.pause();
    }

    // for (auto i = 0; i < messageCount; i++) {
    //     auto start = starts[i];
    //     auto end = ends[i];
    //     auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    //     fprintf(stderr, "[results/time/%s/client] Duration=%ld\n", IPCType.c_str(), duration);
    // }

    profiler.finish();
    profiler.print();

    return 0;
}

const char getRandomChar() {
    return 'a' + (std::rand() % 26);
}