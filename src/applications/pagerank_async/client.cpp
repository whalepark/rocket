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
#include <future>
#include <time.h>
#include <unistd.h>

#include <nlohmann/json.hpp>
#include <xgboost/c_api.h>

#include "spdlog/spdlog.h"
#include "ipc/ipc_client.hpp"
#include "profile/profiler.hpp"
#include "ipc/configs.hpp"

#include "misc/constants.h"
#include "misc/utils.hpp"
#include "misc/streaming.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

struct DataRow {
    // std::vector<float> features; // 30 features
    float features[30];
    int target;                  // target value: 0 or 1
};

std::shared_ptr<int[]> preprocess(const std::string &filename);
void postprocess(const double *ranks, size_t numNodes);

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int totalNumMessages;
    if (argc >= 3) {
        totalNumMessages = std::stoi(argv[2]);
    } else {
        totalNumMessages = 10; // Default value
    }

    size_t sizes[] = {shmem::Constants::MAX_SIZE_OF_DATA, shmem::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    bool memoryPinned = true;
    auto client = create_client_object(IPCType, memoryPinned, numSizes, sizes); // IPCType, memoryPinned, size of each buffer, number of buffers

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/graphs";
    std::vector<std::string> files;
    for (const auto& entry : fs::directory_iterator(datasetPath)) {
        if (entry.path().extension() == ".txt") {
            files.push_back(entry.path().string());
            if (files.size() >= totalNumMessages) break;  // n개의 파일만 읽기
        }
    }

    std::vector<int> jobIds;
    std::future<IPCReturn> futureReply;
    IPCReturn prevReply;
    std::shared_ptr<int[]> dataset;
    int numNodes;
    int numEdges;

    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < totalNumMessages; i++) {
        spdlog::info("{}/{} File: {}", i, totalNumMessages, files[i]);
        std::string filename = files[i];
        // std::vector<DataRow> dataset = preprocess(filename);
        std::chrono::high_resolution_clock::time_point preProcessStart = std::chrono::high_resolution_clock::now();
        dataset = preprocess(filename);
        if (dataset == nullptr) {
            spdlog::error("Failed to preprocess dataset: {}", filename);
            return 1;
        }
        std::chrono::high_resolution_clock::time_point preProcessEnd = std::chrono::high_resolution_clock::now();
        int *header = reinterpret_cast<int *>(dataset.get());
        numNodes = header[0];
        numEdges = header[1];

        if (i > 0) {
            prevReply = futureReply.get();
        }

        std::chrono::high_resolution_clock::time_point ipcStart = std::chrono::high_resolution_clock::now();
        futureReply = std::async(std::launch::async,
                                 &IPCClientBase::requestPageRank,
                                 client.get(), dataset);
        std::chrono::high_resolution_clock::time_point ipcEnd = std::chrono::high_resolution_clock::now();

        if (i == 0) {
            continue;
        } else {
            if (prevReply.returnCode != 0) {
                spdlog::error("Error in requestPageRank");
                break;
            }
        }

        double *ranks = reinterpret_cast<double *>(prevReply.data[0]);

        std::chrono::high_resolution_clock::time_point postProcessStart = std::chrono::high_resolution_clock::now();
        postprocess(ranks, numNodes);
        std::chrono::high_resolution_clock::time_point postProcessEnd = std::chrono::high_resolution_clock::now();

        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(ipcEnd - ipcStart).count();
        int64_t postProcess = std::chrono::duration_cast<std::chrono::microseconds>(postProcessEnd - postProcessStart).count();
        int64_t preProcess = std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count();
        fprintf(stderr, "[results/preprocess_time/client/%s] %ld\n", IPCType.c_str(), preProcess);
        fprintf(stderr, "[results/handling_time/client/%s] %ld\n", IPCType.c_str(), ipcDiff);
        fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), postProcess);
    }

    prevReply = futureReply.get();
    if (prevReply.returnCode != 0) {
        spdlog::error("Error in requestPageRank");
        return 1;
    }
    double *ranks = reinterpret_cast<double *>(prevReply.data[0]);
    std::chrono::high_resolution_clock::time_point postProcessStart = std::chrono::high_resolution_clock::now();
    postprocess(ranks, numNodes);
    std::chrono::high_resolution_clock::time_point postProcessEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(postProcessEnd - postProcessStart).count());

    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/total_time/client/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}

// ------------------------------
// Preprocess(): Read file and create GraphData
// File format: first line "numEdges numEdges"
// Each subsequent line "src dst"
// ------------------------------
std::shared_ptr<int[]> preprocess(const std::string &filename) {
    std::ifstream infile(filename);
    if (!infile.is_open()) {
        spdlog::error("Failed to open file: {}", filename);
        exit(EXIT_FAILURE);
    }
    
    std::string line;
    std::getline(infile, line);
    int numNodes, numEdges;
    {
        std::istringstream iss(line);
        iss >> numNodes >> numEdges;
    }
    
    // Allocate int array with shared_ptr (size: 2 * numEdges)
    std::shared_ptr<int[]> edges(new int[2 * numEdges + 2]);
    edges[0] = numNodes;
    edges[1] = numEdges;

    int idx = 2;
    int u, v;
    while(std::getline(infile, line)) {
        std::istringstream iss(line);
        if (!(iss >> u >> v)) continue;
        edges[idx++] = u;     // even indices: source
        edges[idx++] = v;     // odd indices: target
    }
    infile.close();
    
    return edges;
}

void postprocess(const double *ranks, size_t numNodes) {
    // Create a vector to store vertex numbers
    std::vector<int> vertices(numNodes);
    for (int i = 0; i < numNodes; i++) {
        vertices[i] = i;
    }
    // Sort in descending order by PageRank values (based on vertex numbers)
    std::sort(vertices.begin(), vertices.end(), [&ranks](int a, int b) {
        return ranks[a] > ranks[b];
    });
    
    std::cout << "Top 10 vertices by PageRank:" << std::endl;
    for (int i = 0; i < 10 && i < numNodes; i++) {
        std::cout << "Vertex " << vertices[i] << ": " << ranks[vertices[i]] << std::endl;
    }
}