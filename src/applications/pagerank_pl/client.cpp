#include <iostream>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>
#include "spdlog/spdlog.h"
#include "ipc/async_ipc_client.hpp"
#include "ipc/async_ipc_server.hpp" // for TaskStatus

#include "misc/constants.h"
#include "misc/utils.hpp"
#include "misc/streaming.hpp"
#include "containers/circular_queue.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

int preprocess(const std::string &filename, 
    int *edges, 
    int& numberOfNodes);

void postprocess(const double *ranks, int numNodes);

std::vector<int> asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
    CircularBuffer<int>& inputBuffers,
    int totalNumMessages,
    const std::vector<std::string>& files, 
    int numberOfNodes);

int postprocessAll(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
                    const std::vector<int>& jobIds,
                    int totalNumMessages,
                    int numNodes);

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int totalNumMessages;
    if (argc >= 3) {
        totalNumMessages = std::stoi(argv[2]);
    } else {
        totalNumMessages = 10; // Default value
    }

    size_t sizes[] = {async_ipc::Constants::MAX_SIZE_OF_DATA, async_ipc::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    // IPCType, memoryPinned, size of each buffer, number of buffers
    bool dynamicBuffer = true;
    auto client = std::make_shared<async_ipc::AsyncIPCClient>(
        "pagerank", async_ipc::Mode::ASYNC, dynamicBuffer, numSizes, sizes
    );
    client->setMemoryPinned(true);
    // SYNC/ASYNC, DYNAMIC_BUFFER/STATIC_BUFFER, numSizes, sizes (last two are for static buffer)

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/graphs";
    std::vector<std::string> files;
    std::vector<std::shared_ptr<int[]>> labels;
    for (const auto& entry : fs::directory_iterator(datasetPath)) {
        if (entry.path().extension() == ".txt") {
            files.push_back(entry.path().string());
            if (files.size() >= totalNumMessages) break;  // n개의 파일만 읽기
        }
    }
    size_t numBuffers = 5;
    size_t sizeOfBuffer = 120 * 1024 * 1024 / sizeof(int); // 120MB in 4B (int)
    CircularBuffer<int> inputBuffers{numBuffers, sizeOfBuffer};
    int *inputBuffer = inputBuffers.getWritePtr().get();
    int numNodes = 0;
    auto start = std::chrono::high_resolution_clock::now();
    auto preProcessStart = std::chrono::high_resolution_clock::now();
    if (preprocess(files[0], inputBuffer, numNodes)) {
        spdlog::error("Failed to preprocess the data");
        return -1;
    }
    auto preProcessEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/preprocess_time/client/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
    inputBuffers.incrementWritePtr();
    auto pipelineStart = std::chrono::high_resolution_clock::now();
    std::vector<int> jobIds = asyncPipeline(client, 
                                            inputBuffers,
                                            totalNumMessages,
                                            files,
                                            numNodes);
    auto pipelineEnd = std::chrono::high_resolution_clock::now();
    fprintf(stderr, "[results/pipeline/%s] %ld\n", IPCType.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(pipelineEnd - pipelineStart).count());
    auto postProcStart = std::chrono::high_resolution_clock::now();
    if (postprocessAll(client, jobIds, totalNumMessages, numNodes)) {
        spdlog::error("Failed to postprocess the data");
        return -1;
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    auto postproc = std::chrono::duration_cast<std::chrono::microseconds>(end - postProcStart).count();
    fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), postproc);
    fprintf(stderr, "[results/total_time/client/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
}

int preprocess(const std::string &filename, 
               int *edges, 
               int& numberOfNodes) {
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
    edges[0] = numNodes;
    edges[1] = numEdges;

    numberOfNodes = numNodes;

    int idx = 2;
    int u, v;
    while(std::getline(infile, line)) {
        std::istringstream iss(line);
        if (!(iss >> u >> v)) continue;
        edges[idx++] = u;     // even indices: source
        edges[idx++] = v;     // odd indices: target
    }
    infile.close();
    return 0;
}

void postprocess(const double *ranks, int numNodes) {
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

std::vector<int> asyncPipeline(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
                               CircularBuffer<int>& inputBuffers,
                               int totalNumMessages,
                               const std::vector<std::string>& files, 
                               int numberOfNodes) {
    std::vector<int> jobIds(totalNumMessages);
    int numNodes = 0, numEdges = 0;
    for (int i = 0; i < totalNumMessages; ++i) {
        auto curInputBuffer = inputBuffers.getReadPtr().get();
        auto ipcStart = std::chrono::high_resolution_clock::now();
        async_ipc::Response reply = client->requestPageRank(curInputBuffer);
        auto ipcEnd = std::chrono::high_resolution_clock::now();
        inputBuffers.incrementReadPtr();

        if (reply.returnCode != 0) {
            throw std::runtime_error("Failed to request PageRank");
            break;
        } else {
            size_t *header = reinterpret_cast<size_t *>(curInputBuffer);
            numNodes = header[0];
            numEdges = header[1];
        }
        jobIds[i] = reply.jobId;
        if (i < totalNumMessages - 1) {
            size_t numRows = 0;
            auto dataToProcess = inputBuffers.getWritePtr().get();
            auto preProcessStart = std::chrono::high_resolution_clock::now();
            preprocess(files[i + 1], dataToProcess, numNodes);
            auto preProcessEnd = std::chrono::high_resolution_clock::now();
            int *header = reinterpret_cast<int *>(dataToProcess);
            numNodes = header[0];
            numEdges = header[1];
            fprintf(stderr, "[results/preprocess_time/pagerank/pl] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count());
            inputBuffers.incrementWritePtr();
        }
    }
    return jobIds;
}

int postprocessAll(const std::shared_ptr<async_ipc::AsyncIPCClient>& client,
                    const std::vector<int>& jobIds,
                    int totalNumMessages,
                    int numNodes) {
    for (int i = 0; i < totalNumMessages; ++i) {
        int jobId = jobIds[i];
        async_ipc::TaskStatus status = async_ipc::TaskStatus::PENDING;
        uint64_t returnOffset = 0;
        int delay = 300 * 1000; // 300ms
        auto waitStart = std::chrono::high_resolution_clock::now();
        while (status != async_ipc::TaskStatus::COMPLETED) {
            async_ipc::QueryResponse reply = client->queryPageRank(jobId);
            if (reply.returnCode != 0) {
                spdlog::error("Error in queryPageRank");
                throw std::runtime_error("Error in queryPageRank");
            }
            status = static_cast<async_ipc::TaskStatus>(reply.status);
            returnOffset = reply.returnOffset;
            if (status == async_ipc::TaskStatus::IN_PROGRESS) {
                continue;
            } else if (status == async_ipc::TaskStatus::PENDING) {
                usleep(delay);
                delay = (delay / 2 > 1000) ? delay / 2 : 1000;
            }
        }
        auto waitEnd = std::chrono::high_resolution_clock::now();

        fprintf(stderr, "[results/async_wait_time/pagerank/pl] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(waitEnd - waitStart).count());

        if (status == async_ipc::TaskStatus::FAILED) {
            spdlog::error("Failed to process job {}", jobId);
            throw std::runtime_error("Failed to process job");
        }

        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(client->getLocalBuffer()->getBuffer()) + returnOffset;
        double *ranks = reinterpret_cast<double *>(baseAddr);
        postprocess(ranks, numNodes);
    }
    return 0;
}