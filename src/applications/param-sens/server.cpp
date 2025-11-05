#include <string>
#include <sstream>
#include <thread>
#include "ipc/ipc_server.hpp"
#include "profile/profiler.hpp"
#include "spdlog/spdlog.h"

using namespace std;

const int SIZE = 1024; // Example size, adjust as needed

int A[SIZE][SIZE];
int B[SIZE][SIZE];
int C[SIZE][SIZE];

int matrixMultiplication(int rowA, int colA, int rowB, int colB) {
    if (colA != rowB) {
        spdlog::error("Matrix dimensions do not match for multiplication");
        return -1;
    }

    while (true) {
        for (int i = 0; i < rowA; ++i) {
            for (int j = 0; j < colB; ++j) {
                C[i][j] = 0;
                for (int k = 0; k < colA; ++k) {
                    C[i][j] += A[i][k] * B[k][j];
                }
            }
        }
    }
    return 0;
}


int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);

    spdlog::set_level(spdlog::level::info);

    profile::Profiler profiler(IPCType, "server");
    // std::vector<profile::Counters> counters;
    if (argc == 3) {
        if (std::string(argv[2]) == "matmul") {
            // run matrix multiplication in a different thread
            std::thread matmulThread(matrixMultiplication, SIZE, SIZE, SIZE, SIZE);
            matmulThread.detach();
            spdlog::info("Matrix multiplication started in a separate thread");
        }
    } 
    // else {
    //     counters.push_back(profile::Counters::TIME);
    //     counters.push_back(profile::Counters::MEMOP);
    // }
    // for (auto counter : counters) {
    //     spdlog::debug("Counter: {}", static_cast<int>(counter));
    // }
    // profiler.init(counters);

    auto server = create_server_object(IPCType);
    server->config("param-sens");
    server->start();

    fflush(stdout);
    fflush(stderr);
    return 0;
}