#include <getopt.h>
#include <cstddef>
#include <string>
#include <iostream>
#include <fstream>
#include <chrono>
#include <future>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <memory>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <libgen.h>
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

std::vector<float> softmaxPerRow(int * matrix, int rows, int cols) {
    std::vector<float> result(rows * cols);

    for (int i = 0; i < rows; ++i) {
        float rowSum = 0.0f;
        
        for (int j = 0; j < cols; ++j) {
            result[i * cols + j] = std::exp(matrix[i * cols + j]);
            rowSum += result[i * cols + j];
        }

        for (int j = 0; j < cols; ++j) {
            result[i * cols + j] /= rowSum;
        }
    }

    return result;
}

void doSomethingComputeIntensive() {
    for (int i = 0; i < 10000000; i++) {
        std::pow(2, 10);
    }
}


std::string getExecutableDirname() {
    char result[PATH_MAX];
    ssize_t count = readlink("/proc/self/exe", result, PATH_MAX);
    const char * path;
    if (count != -1) {
        path = dirname(result);
    } else {
        path = ".";
    }
    return std::string(path);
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
    std::string executableDirname = getExecutableDirname();
    std::string matrixFilePath = executableDirname + \
                "/../../resources/matrix/matrix_" + \
                std::to_string(size) + \
                "x" + \
                std::to_string(size) + \
                ".bin";

    std::vector<long long> exectimeList;
    std::vector<long long> copytimeList;
    std::vector<long long> totaltime;
    std::vector<long long> waittimeList;

    DSA & dsa = DSA::getInstance();
    if (device == "dsa") {
        if (dsa.init()) {
            spdlog::error("DSA init failed");
            return 1;
        } else {
            spdlog::info("DSA init success");
        }
    }



    for (int i = 0; i < iterations; i++) {
        auto start = std::chrono::high_resolution_clock::now();
        void *matrix = nullptr;
        size_t matrixSize = size * size * sizeof(int);
        void *dest = malloc(matrixSize + 64);
        int fd = open(matrixFilePath.c_str(), O_RDONLY);
        matrix = mmap(NULL, matrixSize, PROT_READ, MAP_PRIVATE, fd, 0);
        if (matrix == MAP_FAILED) {
            spdlog::error("Failed to mmap file: {}", matrixFilePath);
            return 1;
        }
        close(fd);
        auto copy_start = std::chrono::high_resolution_clock::now();
        if (customMemcpy(dest, matrix, matrixSize, sync, device, cache_inject, dsa)) {
            spdlog::error("Failed to copy matrix data");
            return 1;
        }
        auto copy_end = std::chrono::high_resolution_clock::now();
        copytimeList.push_back(std::chrono::duration_cast<std::chrono::microseconds>(copy_end - copy_start).count());

        auto exec_start = std::chrono::high_resolution_clock::now();
        doSomethingComputeIntensive();
        wait(device, sync, size);
        softmaxPerRow(static_cast<int*>(dest), size, size);
        auto exec_end = std::chrono::high_resolution_clock::now();
        exectimeList.push_back(std::chrono::duration_cast<std::chrono::microseconds>(exec_end - exec_start).count());

        free(dest);
        auto end = std::chrono::high_resolution_clock::now();
        totaltime.push_back(std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
    }

    // free(dest);

    spdlog::info("exectime: mean={} std={} max={} min={}", misun::Utils::mean(exectimeList), misun::Utils::std(exectimeList), misun::Utils::max(exectimeList), misun::Utils::min(exectimeList));
    spdlog::info("copytime: mean={} std={} max={} min={}", misun::Utils::mean(copytimeList), misun::Utils::std(copytimeList), misun::Utils::max(copytimeList), misun::Utils::min(copytimeList));
    spdlog::info("total time: mean={} std={} max={} min={}", misun::Utils::mean(totaltime), misun::Utils::std(totaltime), misun::Utils::max(totaltime), misun::Utils::min(totaltime));

    dsa.cleanUp();
    
    return 0;
}