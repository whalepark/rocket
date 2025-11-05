#include <chrono>
#include "spdlog/spdlog.h"
#include "misc/dsa.hpp"

char srcBuffer[200UL * 1024 * 1024];
char destBuffer[200UL * 1024 * 1024];

int main(void) {
    DSA & dsa = DSA::getInstance();
    if (dsa.init()) {
        spdlog::error("DSA not initialized");
        return 1;
    }
    std::chrono::high_resolution_clock::time_point start, end;
    // size_t sizes[] = {1, 10, 20, 50, 100, 120, 150, 200};

    std::memset(srcBuffer, 0xff, sizeof(srcBuffer));
    int warmup = 3;
    int iterations = 10;

    // for (int i = 0; i < sizeof(sizes)/sizeof(sizes[0]); i++) {
        // size_t size = sizes[i] * 1024 * 1024;
    for (int i = 1; i < 200 + 1; i++) {
        // spdlog::info("size: {}", size);
        size_t size = i * 1024 * 1024;
        for (int j = 0; j < warmup; j++) {
            dsa.memcpy(destBuffer, srcBuffer, size, true);
        }
        uint64_t total_time = 0;
        for (int j = 0; j < iterations; j++) {
            start = std::chrono::high_resolution_clock::now();
            dsa.memcpy(destBuffer, srcBuffer, size, true);
            end = std::chrono::high_resolution_clock::now();
            total_time += std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
        }
        uint64_t avg_latency = total_time / iterations;
        // fprintf(stdout, "[result/size=%zumb/average_latency_in_ns] %zu ns\n", size/1024/1024, avg_latency);
        fprintf(stdout, "%zu\t%zu\n", size/1024/1024, avg_latency);
    }



    return 0;
}