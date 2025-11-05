#include <iostream>
#include <chrono>
#include <thread>
#include <vector>
#include <cstring>
#include <papi.h>
#include "misc/dsa.hpp"

// Polling strategies
enum class PollMode { CPU, SLOW, YIELD, UMWAIT };

// Wrapper to measure performance
struct BenchmarkResult {
    double avg_latency_us;
    long long avg_instructions;
    long long avg_cycles;
};

BenchmarkResult run_test(PollMode mode, size_t size, int iterations = 15) {
    const size_t ALIGNMENT = 4096;
    void* src; posix_memalign(&src, ALIGNMENT, size);
    void* dst; posix_memalign(&dst, ALIGNMENT, size);
    memset(src, 42, size);
    memset(dst, 0, size);

    long long total_instr = 0, total_cycles = 0;
    double total_latency = 0.0;

    for (int i = 0; i < iterations; ++i) {
        // Avoid cold page effects
        volatile char touch = *((volatile char*)src);

        // PAPI init
        long long values[2];
        int events[2] = { PAPI_TOT_INS, PAPI_TOT_CYC };
        int eventSet = PAPI_NULL;
        if (PAPI_create_eventset(&eventSet) != PAPI_OK) {
            throw std::runtime_error("PAPI create event set error!");
        }
        for (int i = 0; i < 2; ++i) {
            if (PAPI_add_event(eventSet, events[i]) != PAPI_OK) {
                throw std::runtime_error("PAPI add event error!");
            }
        }

        DSA & dsa = DSA::getInstance();
        if (dsa.init()) {
            throw std::runtime_error("DSA init failed");
        }

        if (PAPI_start(eventSet) != PAPI_OK) {
            throw std::runtime_error("PAPI start error!");
        }

        auto start = std::chrono::high_resolution_clock::now();

        if (mode == PollMode::CPU) {
            std::memcpy(dst, src, size);
        } else {
            volatile uint8_t *comp = dsa.memcpy_test(dst, src, size);
            // Polling logic
            if (mode == PollMode::SLOW) {
                // std::this_thread::sleep_for(std::chrono::microseconds(100));
                while (*comp == 0) {
                    std::this_thread::sleep_for(std::chrono::microseconds(100));
                }
            }
            else if (mode == PollMode::YIELD) {
                while (*comp == 0) {
                    std::this_thread::yield();
                }
            }
            else if (mode == PollMode::UMWAIT) {
                while (*comp == 0) {
                    // Use UMWAIT instruction for polling
                    // Note: UMWAIT is a placeholder here; actual implementation may vary
                    // __asm__ volatile("umwait" : : : "memory");
                    DSA::umwait(comp);
                }
            }
        }

        auto end = std::chrono::high_resolution_clock::now();
        if (PAPI_stop(eventSet, values) != PAPI_OK) {
            throw std::runtime_error("PAPI stop error!");
        }
        if (PAPI_read(eventSet, values) != PAPI_OK) {
            throw std::runtime_error("PAPI read error!");
        }
        if (PAPI_cleanup_eventset(eventSet) != PAPI_OK) {
            throw std::runtime_error("PAPI cleanup event set error!");
        }
        if (PAPI_destroy_eventset(&eventSet) != PAPI_OK) {
            throw std::runtime_error("PAPI destroy event set error!");
        }

        total_instr += values[0];
        total_cycles += values[1];
        total_latency += std::chrono::duration<double, std::micro>(end - start).count();
    }

    free(src); free(dst);

    return {
        total_latency / iterations,
        total_instr / iterations,
        total_cycles / iterations
    };
}

int main() {
    PAPI_library_init(PAPI_VER_CURRENT);

    for (size_t size_in_mb = 1; size_in_mb < 50; size_in_mb *= 2) {
        size_t size = size_in_mb * 1024 * 1024; // Convert MB to bytes
        std::cout << "Testing size: " << size << " bytes\n";
        auto cpu_res = run_test(PollMode::CPU, size);
        auto slow_res = run_test(PollMode::SLOW, size);
        auto yield_res = run_test(PollMode::YIELD, size);
        auto umwait_res = run_test(PollMode::UMWAIT, size);

        std::cout << "Latency(us) | Instr. | Cycles\n";
        std::cout << "CPU:     " << cpu_res.avg_latency_us << " | " << cpu_res.avg_instructions << " | " << cpu_res.avg_cycles << "\n";
        std::cout << "Sleep:   " << slow_res.avg_latency_us << " | " << slow_res.avg_instructions << " | " << slow_res.avg_cycles << "\n";
        std::cout << "Yield:   " << yield_res.avg_latency_us << " | " << yield_res.avg_instructions << " | " << yield_res.avg_cycles << "\n";
        std::cout << "UMWAIT:  " << umwait_res.avg_latency_us << " | " << umwait_res.avg_instructions << " | " << umwait_res.avg_cycles << "\n";

        // Output results in a format suitable for plotting
        std::vector<std::string> methods = {"CPU memcpy", "Sleep Polling", "Busy Polling", "UMWAIT"};
        std::vector<double> latency_us = {
            cpu_res.avg_latency_us,
            slow_res.avg_latency_us, 
            yield_res.avg_latency_us, 
            umwait_res.avg_latency_us
        };
        std::vector<long long> instructions = {
            cpu_res.avg_instructions,
            slow_res.avg_instructions,
            yield_res.avg_instructions,
            umwait_res.avg_instructions
        };
        std::vector<long long> cycles = {
            cpu_res.avg_cycles,
            slow_res.avg_cycles,
            yield_res.avg_cycles,
            umwait_res.avg_cycles
        };

        std::cout << "\nPlotting format:\n";
        std::cout << "size = " << size << "\n";
        std::cout << "methods = [";
        for (size_t i = 0; i < methods.size(); ++i) {
            std::cout << "'" << methods[i] << "'";
            if (i < methods.size() - 1) std::cout << ", ";
        }
        std::cout << "]\n";

        std::cout << "latency_us = [";
        for (size_t i = 0; i < latency_us.size(); ++i) {
            std::cout << latency_us[i];
            if (i < latency_us.size() - 1) std::cout << ", ";
        }
        std::cout << "]\n";

        std::cout << "instructions = [";
        for (size_t i = 0; i < instructions.size(); ++i) {
            std::cout << instructions[i];
            if (i < instructions.size() - 1) std::cout << ", ";
        }
        std::cout << "]\n";

        std::cout << "cycles = [";
        for (size_t i = 0; i < cycles.size(); ++i) {
            std::cout << cycles[i];
            if (i < cycles.size() - 1) std::cout << ", ";
        }
        std::cout << "]\n\n";
    }

    return 0;
}
