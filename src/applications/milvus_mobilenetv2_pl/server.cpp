#include <string>
#include <memory>
#include "spdlog/spdlog.h"
#include "ipc/async_ipc_server.hpp"

using namespace std;

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);

    spdlog::set_level(spdlog::level::info);
    auto server = std::make_shared<async_ipc::AsyncIPCServer>("milvus_mobilenetv2");
    server->start();

    fflush(stdout);
    fflush(stderr);
    return 0;
}