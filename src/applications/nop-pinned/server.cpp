#include <string>
#include <sstream>
#include "profile/profiler.hpp"
#include "ipc/ipc_server.hpp"

using namespace std;

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);

    spdlog::set_level(spdlog::level::info);

    profile::Profiler profiler(IPCType, "server");
    std::vector<profile::Counters> counters;
    if (argc == 3) {
        std::string eventsString = argv[2];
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

    auto server = create_server_object(IPCType, true);

    server->start();
    return 0;
}