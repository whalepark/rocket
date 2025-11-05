#include <getopt.h>
#include <cstddef>
#include <string>
#include <iostream>
#include <fstream>
#include <chrono>
#include <future>
#include <cstdlib>
#include <memory>
#include <spdlog/spdlog.h>
#include "misc/streaming.hpp"
#include "misc/dsa.hpp"
#include "misc/utils.hpp"
#include "ipc/shmem/async_copy.hpp"

struct CommandLineOptions {
    std::string configFile;
    std::string device = "cpu";
    size_t size = 1024;
    bool sync = true;
    bool cache_inject = false;
    int iterations = 10;
};

int parseArgs(CommandLineOptions& options, int argc, char *argv[]) {
    int opt;
    int option_index = 0;
    struct option long_options[] = {
        {"help", no_argument, 0, 'h'},
        {"config", required_argument, 0, 'c'},
        {"device", required_argument, 0, 'd'},
        {"size", required_argument, 0, 's'},
        {"sync", required_argument, 0, 0},
        {"cache_inject", required_argument, 0, 0},
        {"iterations", required_argument, 0, 'i'},
        {0, 0, 0, 0}
    };

    while ((opt = getopt_long(argc, argv, "hc:d:s:i:", long_options, &option_index)) != -1) {
        switch (opt) {
            case 'h':
                std::cout << "Usage: --config <file> --device <device> --size <size> --sync <true/false> --cache_inject <true/false> --iterations <num>\n";
                return 1;
            case 'c':
                options.configFile = optarg;
                break;
            case 'd':
                options.device = optarg;
                break;
            case 's':
                options.size = std::stoul(optarg);
                break;
            case 'i':
                options.iterations = std::stoi(optarg);
                break;
            case 0:
                if (std::string(long_options[option_index].name) == "sync") {
                    options.sync = std::string(optarg) == "true";
                } else if (std::string(long_options[option_index].name) == "cache_inject") {
                    options.cache_inject = std::string(optarg) == "true";
                }
                break;
            default:
                std::cerr << "Unknown option\n";
                return 1;
        }
    }

    // Config file parsing
    if (!options.configFile.empty()) {
        std::ifstream config(options.configFile);
        if (!config.is_open()) {
            std::cerr << "Cannot open config file: " << options.configFile << "\n";
            return 1;
        }

        std::string line;
        while (std::getline(config, line)) {
            std::istringstream iss(line);
            std::string key, value;
            if (std::getline(iss, key, '=') && std::getline(iss, value)) {
                if (key == "device") options.device = value;
                else if (key == "size") options.size = std::stoul(value);
                else if (key == "sync") options.sync = (value == "true");
                else if (key == "cache_inject") options.cache_inject = (value == "true");
                else if (key == "iterations") options.iterations = std::stoi(value);
            }
        }
    }

    return 0;
}

void printArgs(const CommandLineOptions& options) {
    std::cout << "Config File: " << options.configFile << "\n";
    std::cout << "Device: " << options.device << "\n";
    std::cout << "Size: " << options.size << "\n";
    std::cout << "Sync: " << (options.sync ? "true" : "false") << "\n";
    std::cout << "Cache Inject: " << (options.cache_inject ? "true" : "false") << "\n";
    std::cout << "Iterations: " << options.iterations << "\n";
}


std::future<void*> f;
std::shared_ptr<shmem::AsyncCopy> asyncCopy = std::make_shared<shmem::AsyncCopy>(nullptr, 0, 0, 0, nullptr);
bool isFirstCopy = true;
int customMemcpy(void * dst, void * src, size_t size, bool sync, const std::string& device, bool cache_inject, DSA & dsa) {
    isFirstCopy = false;

    if (device == "cpu") {
        if (sync) {
            std::memcpy(dst, src, size);
        } else {
            f = std::async(std::launch::async, std::memcpy, dst, src, size);
        }
    } else if (device == "dsa") {
        if (!dsa.isInitialized()) {
            spdlog::error("DSA not initialized");
            return 1;
        }
        if (sync) {
            dsa.memcpy(dst, src, size, cache_inject);
        } else {
            dsa.memcpyAsync(dst, src, size, &asyncCopy->wq, &asyncCopy->copyDescriptor, &asyncCopy->completeStatus, cache_inject);
        }
    } else {
        spdlog::error("device not supported: {}", device);
        return 1;
    }
    return 0;
}
void wait(std::string device, bool sync, size_t size) {
    if (sync) {
        return;
    }

    if (device == "cpu") {
        f.wait();
    } else if (device == "dsa") {
        if (asyncCopy->wq) {
            while (*(asyncCopy->completeStatus) == 0) {
                usleep(size / 2000);
            }
        }
    } else {
        spdlog::error("device not supported: {}", device);
        return;
    }
}

int main(int argc, char * argv[]) {
    CommandLineOptions options;
    if (parseArgs(options, argc, argv) != 0) {
        return 1;
    }
    printArgs(options);
    size_t size = options.size;
    bool sync = options.sync;
    std::string device = options.device;
    bool cache_inject = options.cache_inject;
    int iterations = options.iterations;

    std::vector<long long> gentimeList;
    std::vector<long long> copytimeList;

    DSA & dsa = DSA::getInstance();
    if (device == "dsa") {
        if (dsa.init()) {
            spdlog::error("DSA init failed");
            return 1;
        } else {
            spdlog::info("DSA init success");
        }
    }

    void * prevDest = nullptr;
    std::shared_ptr<int[]> matrix;
    for (int i = 0; i < iterations; i++) {
        // spdlog::info("Iteration: {}", i);
        auto t1 = std::chrono::high_resolution_clock::now();
        matrix = service::Compute::generateMatrixInt(size);
        size_t transferSize = size * size * sizeof(int);
        void * dest = malloc(transferSize + 64);
        void * src = matrix.get();
        auto t2 = std::chrono::high_resolution_clock::now();

        if (!isFirstCopy) {
            wait(device, sync, transferSize);
            free(prevDest);
        }

        if (customMemcpy(dest, src, transferSize, sync, device, cache_inject, dsa)) {
            spdlog::error("customMemcpy failed");
            return 1;
        }
        auto t3 = std::chrono::high_resolution_clock::now();
        // free(dest);
        prevDest = dest;

        long long gentime = std::chrono::duration_cast<std::chrono::microseconds>(t2 - t1).count();
        long long copytime = std::chrono::duration_cast<std::chrono::microseconds>(t3 - t2).count();

        gentimeList.push_back(gentime);
        copytimeList.push_back(copytime);


    }
    wait(device, sync, size);
    free(prevDest);

    spdlog::info("gen_time: mean={} std={} max={} min={}", misun::Utils::mean(gentimeList), misun::Utils::std(gentimeList), misun::Utils::max(gentimeList), misun::Utils::min(gentimeList));
    spdlog::info("copy_time: mean={} std={} max={} min={}", misun::Utils::mean(copytimeList), misun::Utils::std(copytimeList), misun::Utils::max(copytimeList), misun::Utils::min(copytimeList));

    auto totaltime = misun::Utils::add(gentimeList, copytimeList);
    spdlog::info("total_time: mean={} std={} max={} min={}", misun::Utils::mean(totaltime), misun::Utils::std(totaltime), misun::Utils::max(totaltime), misun::Utils::min(totaltime));

    dsa.cleanUp();
    
    return 0;
}