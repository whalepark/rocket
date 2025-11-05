#ifndef ASYNC_IPC_SERVER_HPP
#define ASYNC_IPC_SERVER_HPP

#include <memory>
#include <thread>
#include <chrono>
#include <atomic>
#include <csignal>
#include "spdlog/spdlog.h"
#include "ipc/ipc_primitives.hpp"
#include "ipc/async_ipc_message.hpp"
#include "containers/map.hpp"
#include "containers/blockingqueue.hpp"
#include "service/vit.hpp"
#include "service/mobilenetv2_onnx.hpp"
#include "service/xgboost.hpp"
#include "service/boostgl.hpp"
#include "service/xgboost.hpp"
#include "service/milvusmobilenetv2.hpp"
#include "service/mobilenetv2_int8.hpp"
namespace async_ipc {


enum class TaskStatus : long {
    PENDING,
    IN_PROGRESS,
    COMPLETED,
    FAILED,
};

struct ClientControlBlock {
    key_t clientKey;
    std::shared_ptr<ipc::MessageQueue> localQueue;
    std::shared_ptr<ipc::SharedMemory> localBuffer;
    bool isDSA;
    key_t clientDSAKey;
    std::shared_ptr<ipc::SharedMemory> localCompRecords;
};

struct TaskDescriptor {
    long requestType;
    TaskStatus status;
    key_t clientKey;
    int jobId;
    bool isDSA;
    uintptr_t compRecBaseAddr;
    uint64_t inputOffset;
    uint64_t returnOffset;
    uint64_t compRecOffset;
};


class AsyncIPCServer {
private:
    static constexpr key_t serverKey = 0x1004;
    std::shared_ptr<ipc::MessageQueue> globalQueue;
    ThreadSafeMap<key_t, std::shared_ptr<ClientControlBlock>> clientControlBlocks;
    ThreadSafeMap<key_t, std::shared_ptr<ipc::MessageQueue>> localQueues;

    BlockingQueue<std::shared_ptr<TaskDescriptor>> requestQueue;
    std::atomic<int> jobId{0};
    ThreadSafeMap<std::pair<key_t, int>, std::shared_ptr<TaskDescriptor>> taskDescriptors;
    std::map<long, std::function<int(std::shared_ptr<TaskDescriptor>)>> requestHandlers;
    
    std::thread requestDispatcherThread;
    std::atomic<bool> isRequesDispatcherRunning;

    std::vector<std::thread> requestHandlerThreads;
    std::atomic<bool> isRequestHandlerRunning;

    std::atomic<bool> isConnectionHandlerRunning = true;

    std::string requestType;
    bool useVIT = false; std::shared_ptr<service::VIT> vit;
    bool useMobileNetV2 = false; std::shared_ptr<service::MobileNetV2> mobilenetv2;
    bool useXGBoost = false; std::shared_ptr<service::XGBoost> xgboost;
    bool useBoostGL = false; std::shared_ptr<service::BoostGL> boostgl;
    bool useMilvusMobileNetV2 = false; std::shared_ptr<service::MilvusMobileNetV2> milvusmobilenetv2;
    bool useMobileNetV2Int8 = false; std::shared_ptr<service::MobileNetV2Int8> mobilenetv2_int8;

    bool isFirstRequest = true;
    inline static int requestCount = 0;
    inline static int imageCount = 0;
    inline static std::chrono::high_resolution_clock::time_point firstReqTime, lastReqTime;

public:
    AsyncIPCServer(const std::string& requestType) {
        this->requestType = requestType;
        std::transform(this->requestType.begin(), this->requestType.end(), this->requestType.begin(), ::toupper);
        init_(this->requestType);
        globalQueue = std::make_shared<ipc::MessageQueue>(serverKey);
        globalQueue->create();

        std::signal(SIGINT, AsyncIPCServer::printStats);
        std::signal(SIGTERM, AsyncIPCServer::printStats);
        spdlog::info("AsyncIPCServer created");
    }

    ~AsyncIPCServer() {
        spdlog::debug("Stopping AsyncIPCServer, disabling RequestDispatcher_, RequestHandler_, ConnectionHandler_");
        stopRequestDispatcher_();
        stopRequestHandler_();
        stopConnectionHandler_();
        // globalQueue->remove();
        spdlog::info("AsyncIPCServer destroyed");
    }

    AsyncIPCServer(const AsyncIPCServer&) = delete;
    AsyncIPCServer& operator=(const AsyncIPCServer&) = delete;
    AsyncIPCServer(AsyncIPCServer&&) = delete;
    AsyncIPCServer& operator=(AsyncIPCServer&&) = delete;

    void start() {
        spdlog::info("AsyncIPCServer started");
        startRequestHandler_();
        startRequestDispatcher_();
        runConnectionHandler_();
    }

private:
    void init_(const std::string& requestType) {
        if (requestType == "VIT") {
            useVIT = true;
            vit = std::make_shared<service::VIT>("vit_large_patch16_384.onnx");
        } else if (requestType == "MOBILENETV2") {
            useMobileNetV2 = true;
            mobilenetv2 = std::make_shared<service::MobileNetV2>("mobilenet_v2.onnx");
        } else if (requestType == "XGBOOST") {
            useXGBoost = true;
            xgboost = std::make_shared<service::XGBoost>();
        } else if (requestType == "BOOSTGL") {
            useBoostGL = true;
            boostgl = std::make_shared<service::BoostGL>();
        } else if (requestType == "MILVUS_MOBILENETV2") {
            useMilvusMobileNetV2 = true;
            milvusmobilenetv2 = std::make_shared<service::MilvusMobileNetV2>("mobilenet_v2_embeddings.onnx");
        } else if (requestType == "MOBILENETV2INT8") {
            useMobileNetV2Int8 = true;
            mobilenetv2_int8 = std::make_shared<service::MobileNetV2Int8>("models/mobilenetv2_int8.bin");
        } else if (requestType == "PARAM_SENSITIVITY" || requestType == "PARAM-SENS") {
            // No specific service for PARAM_SENSITIVITY, just a placeholder
        } else if (requestType == "ALL") {
        } else {
            spdlog::error("Unknown request type: {}", requestType);
            throw std::runtime_error("Unknown request type: " + requestType);
        }

        requestHandlers.insert({
            {static_cast<long>(RequestType::VIT), [this](std::shared_ptr<TaskDescriptor> task) {
                return handleVITRequest_(task);
            }},
            {static_cast<long>(RequestType::MOBILENETV2), [this](std::shared_ptr<TaskDescriptor> task) {
                return handleMobileNetV2Request_(task);
            }},
            {static_cast<long>(RequestType::XGBOOST), [this](std::shared_ptr<TaskDescriptor> task) {
                return handleXGBoostRequest_(task);
            }},
            {static_cast<long>(RequestType::PAGERANK), [this](std::shared_ptr<TaskDescriptor> task) {
                return handlePageRank_(task);
            }},
            {static_cast<long>(RequestType::MILVUS_MOBILENETV2), [this](std::shared_ptr<TaskDescriptor> task) {
                return handleMilvusMobileNetV2Request_(task);
            }},
            {static_cast<long>(RequestType::MOBILENETV2INT8), [this](std::shared_ptr<TaskDescriptor> task) {
                return handleMobileNetV2Int8Request_(task);
            }},
            {static_cast<long>(RequestType::PARAM_SENSITIVITY), [this](std::shared_ptr<TaskDescriptor> task) {
                return handleParamSensitivity_(task);
            }},
        });

        // spdlog::set_level(spdlog::level::debug);
    }

    static void printStats(int signal) {
        int64_t duration = std::chrono::duration_cast<std::chrono::microseconds>(lastReqTime - firstReqTime).count();
        fprintf(stderr, "[results/server/uptime] %ld\n", duration);
        fprintf(stderr, "[results/server/request_count] %d\n", requestCount);
        fprintf(stderr, "[results/server/image_count] %d\n", imageCount);
        spdlog::info("signal({}) received", signal);
        std::exit(signal);
    }

    void runConnectionHandler_() {
        spdlog::info("Connection handler started");
        ipc::Message rawMessage;
        while (isConnectionHandlerRunning) {
            if (globalQueue->receive(ipc::Direction::FROM_CLIENT_TO_SERVER, rawMessage)) {
                spdlog::error("Failed to receive message");
                continue;
            }
            Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
            // spdlog::info("[runConnectionHandler_] Message received, type: 0x{:X}, 0x{:X}", rawMessage.mtype, static_cast<uint32_t>(message.type));
            if (message.type == async_ipc::MessageType::CONNECT) {
                spdlog::info("CONNECT message received");
                async_ipc::Connect& connect = message.connect;
                int returnCode = 0;

                std::shared_ptr<ClientControlBlock> ccb = std::make_shared<ClientControlBlock>();
                key_t clientKey = connect.clientKey;
                auto localQueue = std::make_shared<ipc::MessageQueue>(clientKey);
                if (localQueue->attach()) {
                    spdlog::error("Failed to attach to the message queue");
                    returnCode = -1;
                }

                auto localBuffer = std::make_shared<ipc::SharedMemory>(clientKey, 0);
                if (localBuffer->attach()) {
                    spdlog::error("Failed to attach to the shared memory");
                    returnCode = -1;
                }
                ccb->clientKey = clientKey;
                ccb->localQueue = localQueue;
                ccb->localBuffer = localBuffer;
                
                auto isDSA = connect.isDSA;
                ccb->isDSA = isDSA;
                if (isDSA) {
                    key_t clientDSAKey = connect.clientDSAKey;
                    auto localCompRecords = std::make_shared<ipc::SharedMemory>(clientDSAKey, 0);
                    if (localCompRecords->attach()) {
                        spdlog::error("Failed to attach to the shared memory");
                        returnCode = -1;
                    }
                    ccb->clientDSAKey = connect.clientDSAKey;
                    ccb->localCompRecords = localCompRecords;
                }

                spdlog::debug("clientKey: {}, isDSA: {}, clientDSAKey: {}", clientKey, isDSA, ccb->clientDSAKey);

                if (returnCode == 0) {
                    clientControlBlocks.insert(clientKey, ccb);
                    localQueues.insert(clientKey, localQueue);
                    
                }
                createConnectResponse_(rawMessage, returnCode);
                spdlog::debug("returnCode: {}, inPacket returnCode: {}", returnCode, message.connectResponse.returnCode);
                uint32_t* forDebug = reinterpret_cast<uint32_t*>(&rawMessage);
                size_t size = sizeof(message.connectResponse);
                spdlog::debug("rawMessage size: {}", size);
                for (size_t i = 0; i < size; i += 4) {
                    spdlog::debug("rawMessage[{}]: {:#X}", i, forDebug[i]);
                }
                if (localQueue->send(rawMessage)) {
                    spdlog::error("Failed to send message");
                }
            } else {
                spdlog::warn("Unknown message type: 0x{:X}", static_cast<long>(message.type));
            }
        }
    }

    void stopConnectionHandler_() {
        globalQueue->remove();
        spdlog::info("Connection handler stopped");
    }

    void createConnectResponse_(ipc::Message& rawMessage, int returnCode) {
        rawMessage.mtype = static_cast<long>(ipc::Direction::FROM_SERVER_TO_CLIENT);
        Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::CONNECT_RESPONSE;
        message.connectResponse.returnCode = returnCode;
    }

    void requestDispatcher_() {
        while (isRequesDispatcherRunning) {
            for (const auto &pair : localQueues.getMapCopy()) {
                if (pair.second == nullptr) {
                    spdlog::warn("localQueue is nullptr");
                    continue;
                }
                key_t clientKey = pair.first;
                std::shared_ptr<ipc::MessageQueue> localQueue = pair.second;
                ipc::Message rawMessage;
                int ret = localQueue->receive(ipc::Direction::FROM_CLIENT_TO_SERVER, rawMessage, false);
                if (ret == 0) {
                    async_ipc::Message& message = reinterpret_cast<async_ipc::Message&>(rawMessage.mdata);
                    spdlog::debug("[requestDispatcher_] Message received, type: 0x{:X}", static_cast<long>(message.type));
                    if (isRequest_(message)) {
                        rawMessage = enqueueRequest_(message);
                        if (localQueue->send(rawMessage)) {
                            spdlog::error("Failed to send message");
                        }
                    } else if (isQuery_(message)) {
                        handleQuery_(message);
                    } else if (isDisconnect_(message)) {
                        async_ipc::Disconnect& disconnect = message.disconnect;
                        handleDisconnect_(disconnect);
                    } else {
                        spdlog::warn("Unknown message type: 0x{:X}", static_cast<long>(message.type));
                    }
                    // todo: some return13\0=]741
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        }
    }

    static inline bool isRequest_(const async_ipc::Message& message) {
        // 다시 구현해야함 // 왜?
        return static_cast<long>(message.type) == static_cast<long>(async_ipc::MessageType::REQUEST);
    }

    static inline bool isQuery_(const async_ipc::Message& message) {
        return static_cast<long>(message.type) == static_cast<long>(async_ipc::MessageType::QUERY);
    }

    static inline bool isDisconnect_(const async_ipc::Message& message) {
        return static_cast<long>(message.type) == static_cast<long>(async_ipc::MessageType::DISCONNECT);
    }

    ipc::Message enqueueRequest_(const async_ipc::Message& recvMessage) {
        spdlog::debug("enqueueRequest_");
        const async_ipc::Request& request = recvMessage.request;
        bool isDSA = request.isDSA;
        key_t clientKey = recvMessage.clientKey;
        // spdlog::debug("requestType: {:#X}, inputOffset: {}, returnOffset: {}, compRecOffset: {}", \
        //     request.requestType, request.inputOffset, request.returnOffset, request.compRecOffset);
        if (isFirstRequest) {
            AsyncIPCServer::firstReqTime = std::chrono::high_resolution_clock::now();
            isFirstRequest = false;
        }
        AsyncIPCServer::requestCount++;

        int jobId = this->jobId.fetch_add(1) + 1;
        
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_SERVER_TO_CLIENT),};
        async_ipc::Message& message = reinterpret_cast<async_ipc::Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::RESPONSE;

        uint8_t* completionRecords = static_cast<uint8_t*>(clientControlBlocks[clientKey]->localCompRecords->getBuffer());
        dsa_completion_record* completionRecord = reinterpret_cast<dsa_completion_record*>(completionRecords + request.compRecOffset);
        volatile uint8_t* completeStatus = &completionRecord->status;
        
        auto taskDescriptor = std::make_shared<TaskDescriptor>(
            TaskDescriptor{
                request.requestType,
                TaskStatus::PENDING,
                clientKey,
                jobId,
                isDSA,
                reinterpret_cast<uintptr_t>(completionRecords),
                request.inputOffset,
                request.returnOffset,
                request.compRecOffset
            }
        );

        spdlog::debug("taskDescriptor created");
        spdlog::debug("clientKey: {}, jobId: {}", clientKey, jobId);
        spdlog::debug("taskDescriptor: requestType: {:#X}, inputOffset: {}, returnOffset: {}, compRecOffset: {}", \
            taskDescriptor->requestType, taskDescriptor->inputOffset, taskDescriptor->returnOffset, taskDescriptor->compRecOffset);

        uint8_t* sharedBuffer = static_cast<uint8_t*>(clientControlBlocks[clientKey]->localBuffer->getBuffer()) \
                                + request.inputOffset;

        if (request.requestType == static_cast<long>(async_ipc::RequestType::VIT) || \
            request.requestType == static_cast<long>(async_ipc::RequestType::MOBILENETV2) || \
            request.requestType == static_cast<long>(async_ipc::RequestType::MILVUS_MOBILENETV2) || \
            request.requestType == static_cast<long>(async_ipc::RequestType::MOBILENETV2INT8)) {
            int64_t* inputTensor = reinterpret_cast<int64_t*>(sharedBuffer);
            int64_t batchSize = inputTensor[0];
            int64_t channels = inputTensor[1];
            int64_t height = inputTensor[2];
            int64_t width = inputTensor[3];
    
            AsyncIPCServer::imageCount += batchSize;
            
            size_t headerSize = 4;
            size_t dataSize = batchSize * channels * height * width * sizeof(float) + headerSize * sizeof(int64_t);
            spdlog::debug("Task with jobId: {} was pushed into requestQueue with data of datasize:{}, derived from : {} x {} x {} x {}",jobId, dataSize,batchSize, channels,height, width  );
            taskDescriptors.insert(std::make_pair(clientKey, jobId), taskDescriptor);
            requestQueue.push(taskDescriptor, completeStatus, dataSize);
        } else if (request.requestType == static_cast<long>(async_ipc::RequestType::XGBOOST)) {
            float* inputBuffer = reinterpret_cast<float*>(sharedBuffer);
            size_t *header = reinterpret_cast<size_t*>(inputBuffer);
            size_t numRows = header[0];
            size_t numCols = header[1];
            size_t headerSize = 2;
            // size_t dataSize = numRows * (numCols + 1) * sizeof(float) + headerSize * sizeof(size_t);
            size_t dataSize = 120 * 1024 * 1024; // 120MB

            AsyncIPCServer::imageCount += numRows;
            taskDescriptors.insert(std::make_pair(clientKey, jobId), taskDescriptor);
            requestQueue.push(taskDescriptor, completeStatus, dataSize);
        } else if (request.requestType == static_cast<long>(async_ipc::RequestType::PAGERANK)) {
            int* inputBuffer = reinterpret_cast<int*>(sharedBuffer);
            int *header = reinterpret_cast<int*>(inputBuffer);
            int numNodes = header[0];
            int numEdges = header[1];
            int headerSize = 2;
            size_t dataSize = numEdges * 2 * sizeof(int) + headerSize * sizeof(int);

            AsyncIPCServer::imageCount += numEdges;
            taskDescriptors.insert(std::make_pair(clientKey, jobId), taskDescriptor);
            requestQueue.push(taskDescriptor, completeStatus, dataSize); 
        } else if (request.requestType == static_cast<long>(async_ipc::RequestType::PARAM_SENSITIVITY)) {
            int *inputBuffer = reinterpret_cast<int*>(sharedBuffer);
            int *header = reinterpret_cast<int*>(inputBuffer);
            int size = header[0];
            int cache = header[1];

            taskDescriptors.insert(std::make_pair(clientKey, jobId), taskDescriptor);
            requestQueue.push(taskDescriptor, completeStatus, size);
        } else {
            spdlog::error("Unknown request type: {:#X}", request.requestType);
            throw std::runtime_error("Unknown request type");
        }

        async_ipc::Response& response = message.response;
        response.jobId = jobId;
        response.returnCode = 0;
        return rawMessage;
    }

    void handleQuery_(const Message& message) {
        spdlog::debug("handleQuery_");
        const Query& query = message.query;
        key_t clientKey = query.clientKey;
        int jobId = query.jobId;
        TaskDescriptor& taskDescriptor = *taskDescriptors[std::make_pair(clientKey, jobId)];
        TaskStatus status = taskDescriptor.status;
        ipc::Message rawResponse{static_cast<long>(ipc::Direction::FROM_SERVER_TO_CLIENT), };
        Message& response = reinterpret_cast<Message&>(rawResponse.mdata);
        response.type = MessageType::QUERY_RESPONSE;
        response.clientKey = clientKey;

        QueryResponse& queryResponse = response.queryResponse;
        queryResponse.requestType = taskDescriptor.requestType;
        queryResponse.status = static_cast<long>(status);
        queryResponse.returnCode = 0;

        spdlog::info("Handling Query with clientKey: {}, jobId: {}, status: {}  ", query.clientKey, query.jobId , static_cast<int> (taskDescriptor.status));

        if (queryResponse.status == static_cast<long>(TaskStatus::COMPLETED)) {
            taskDescriptors.erase(std::make_pair(clientKey, jobId));
            queryResponse.returnOffset = taskDescriptor.returnOffset;
        }

        if (localQueues[clientKey]->send(rawResponse)) {
            spdlog::error("Failed to send message");
        }
    }

    void handleDisconnect_(const async_ipc::Disconnect& disconnect) {
        spdlog::debug("handleDisconnect_");
        key_t clientKey = disconnect.clientKey;
        key_t clientDSAKey = disconnect.clientDSAKey;
        bool isDSA = disconnect.isDSA;

        ClientControlBlock& ccb = *clientControlBlocks[clientKey];
        ipc::MessageQueue& localQueue = *ccb.localQueue;
        ipc::SharedMemory& localBuffer = *ccb.localBuffer;
        ipc::SharedMemory& localCompRecords = *ccb.localCompRecords;

        ipc::Message rawResponse{static_cast<long>(ipc::Direction::FROM_SERVER_TO_CLIENT), };
        async_ipc::Message& response = reinterpret_cast<async_ipc::Message&>(rawResponse.mdata);
        response.type = async_ipc::MessageType::DISCONNECT_RESPONSE;
        DisconnectResponse& disconnectResponse = response.disconnectResponse;
        disconnectResponse.returnCode = 0;
        
        if (localQueue.send(rawResponse)) {
            spdlog::error("Failed to send message");
        }

        localQueue.detach();
        localBuffer.detach();
        if (isDSA) localCompRecords.detach();

        localQueues.erase(clientKey);
        clientControlBlocks.erase(clientKey);
    }

    void requestHandler_() {
        spdlog::debug("requestHandler_");
        while (isRequestHandlerRunning) {
            // std::shared_ptr<TaskDescriptor> task = requestQueue.waitAndPop();
            std::chrono::high_resolution_clock::time_point start, end;
            start = std::chrono::high_resolution_clock::now();
            std::shared_ptr<TaskDescriptor> task = requestQueue.popAvailable();
            end = std::chrono::high_resolution_clock::now();
            fprintf(stderr, "[results/server/memcpy/%s] %ld\n", "wait", std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
            // spdlog::debug("requestHandler_ request received");
            if (task) {
                auto handler = requestHandlers[task->requestType];
                taskDescriptors[std::make_pair(task->clientKey, task->jobId)]->status = TaskStatus::IN_PROGRESS;
                if (handler == nullptr) {
                    spdlog::error("handler is null!!!");
                    spdlog::error("the type is: {:#x}", task->requestType);
                    std::runtime_error("Can't find the handler for the request type: " + std::to_string(task->requestType));
                }
                int response = handler(task); // shared ptr
                if (response != 0) {
                    spdlog::error("Failed to handle the request");
                    taskDescriptors[std::make_pair(task->clientKey, task->jobId)]->status = TaskStatus::FAILED;
                } else {
                    spdlog::debug("Request handled successfully");
                    taskDescriptors[std::make_pair(task->clientKey, task->jobId)]->status = TaskStatus::COMPLETED;
                }
                lastReqTime = std::chrono::high_resolution_clock::now();
            }
        }
    }

    void startRequestDispatcher_() {
        isRequesDispatcherRunning = true;
        requestDispatcherThread = std::thread(&AsyncIPCServer::requestDispatcher_, this);
    }

    void stopRequestDispatcher_() {
        isRequesDispatcherRunning = false;
        if (requestDispatcherThread.joinable()) {
            requestDispatcherThread.join();
        }
    }

    void startRequestHandler_() {
        isRequestHandlerRunning = true;
        for (int i = 0; i < 2; i++) {
            requestHandlerThreads.emplace_back(std::thread(&AsyncIPCServer::requestHandler_, this));
        }
    }

    void stopRequestHandler_() {
        isRequestHandlerRunning = false;
        for (auto &t : requestHandlerThreads) {
            if (t.joinable()) {
                t.join();
            }
        }
    }

    int handleVITRequest_(std::shared_ptr<TaskDescriptor> task) {
        spdlog::debug("handleVITRequest_");
        key_t clientKey = task->clientKey;
        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(clientControlBlocks[clientKey]->localBuffer->getBuffer());

        float* inputBody = reinterpret_cast<float*>(baseAddr + task->inputOffset + 4 * sizeof(int64_t));
        int64_t* inputShape = reinterpret_cast<int64_t*>(baseAddr + task->inputOffset);
        int64_t batchSize = inputShape[0];
        int64_t inputChannels = inputShape[1];
        int64_t imgSize = inputShape[2]; // width=height, inputShape[3] is also imgSize
        size_t inputBodySize = batchSize * inputChannels * imgSize * imgSize; // size here actually means the number of elements, not bytes
        size_t inputShapeSize = 4; // as well as the number of elements
        float* outputPtr = reinterpret_cast<float*>(baseAddr + task->returnOffset + 2 * sizeof(int64_t));
        int64_t* outputShape = reinterpret_cast<int64_t*>(baseAddr + task->returnOffset);
        
        spdlog::debug("inputOffset: {:X}, returnOffset: {:X}", task->inputOffset, task->returnOffset);
        spdlog::debug("inputShape: {:X}, {:X}, {:X}, {:X}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
        spdlog::debug("inputData: {}, {}, {}, {}", inputBody[0], inputBody[1], inputBody[2], inputBody[3]);
        spdlog::debug("outputShape(pre): {:X}, {:X}", outputShape[0], outputShape[1]);
        if (vit->run(inputBody, inputBodySize, inputShape, inputShapeSize, outputPtr, outputShape)) {
            spdlog::error("Failed to run VIT");
            return -1;
        }
        spdlog::debug("outputShape(post): {}, {}", outputShape[0], outputShape[1]);
        return 0;
    }

    int handleMobileNetV2Request_(std::shared_ptr<TaskDescriptor> task) {
        spdlog::debug("handleMobileNetV2Request_ called with task clientKey: {} and jobId: {}", task->clientKey, static_cast<int> (task->jobId));
        key_t clientKey = task->clientKey;
        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(clientControlBlocks[clientKey]->localBuffer->getBuffer());

        float* inputBody = reinterpret_cast<float*>(baseAddr + task->inputOffset + 4 * sizeof(int64_t));
        int64_t* inputShape = reinterpret_cast<int64_t*>(baseAddr + task->inputOffset);
        int64_t batchSize = inputShape[0];
        int64_t inputChannels = inputShape[1];
        int64_t imgSize = inputShape[2]; // width=height, inputShape[3] is also imgSize
        size_t inputBodySize = batchSize * inputChannels * imgSize * imgSize; // size here actually means the number of elements, not bytes
        size_t inputShapeSize = 4; // as well as the number of elements
        float* outputPtr = reinterpret_cast<float*>(baseAddr + task->returnOffset + 2 * sizeof(int64_t));
        int64_t* outputShape = reinterpret_cast<int64_t*>(baseAddr + task->returnOffset);
        
        spdlog::debug("inputOffset: {:X}, returnOffset: {:X}", task->inputOffset, task->returnOffset);
        spdlog::debug("inputShape: {:X}, {:X}, {:X}, {:X}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
        spdlog::debug("inputData: {}, {}, {}, {}", inputBody[0], inputBody[1], inputBody[2], inputBody[3]);
        spdlog::debug("outputShape(pre): {:X}, {:X}", outputShape[0], outputShape[1]);
        if (mobilenetv2->run(inputBody, inputBodySize, inputShape, inputShapeSize, outputPtr, outputShape)) {
            spdlog::error("Failed to run MobileNetV2");
            return -1;
        }
        spdlog::debug("outputShape(post): {}, {} for handleMobileNetV2Request_ with task clientKey: {} and jobId: {}", outputShape[0], outputShape[1], task->clientKey, static_cast<int> (task->jobId));
        return 0;
    }

    int handleXGBoostRequest_(std::shared_ptr<TaskDescriptor> task) {
        spdlog::debug("handleXGBoostRequest_");
        key_t clientKey = task->clientKey;
        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(clientControlBlocks[clientKey]->localBuffer->getBuffer());

        size_t *header = reinterpret_cast<size_t*>(baseAddr + task->inputOffset);
        size_t numRows = header[0];
        size_t numCols = header[1];
        float *rows = reinterpret_cast<float*>(baseAddr + task->inputOffset + 2 * sizeof(size_t));
        float *output = reinterpret_cast<float*>(baseAddr + task->returnOffset);

        auto start = std::chrono::high_resolution_clock::now();
        if (xgboost->run(numRows, numCols, rows, output)) {
            spdlog::error("Failed to predict");
            return -1;
        }
        auto end = std::chrono::high_resolution_clock::now();
        int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        
        return 0;
    }

    int handlePageRank_(std::shared_ptr<TaskDescriptor> task) {
        spdlog::debug("handlePageRank_");
        key_t clientKey = task->clientKey;
        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(clientControlBlocks[clientKey]->localBuffer->getBuffer());

        size_t *header = reinterpret_cast<size_t*>(baseAddr + task->inputOffset);
        size_t numNodes = header[0];
        size_t numEdges = header[1];
        int *edges = reinterpret_cast<int*>(baseAddr + task->inputOffset + 2 * sizeof(size_t));
        double *output = reinterpret_cast<double*>(baseAddr + task->returnOffset);

        auto start = std::chrono::high_resolution_clock::now();
        if (boostgl->pagerank(numNodes, numEdges, edges, output)) {
            spdlog::error("Failed to run PageRank");
            return -1;
        }
        auto end = std::chrono::high_resolution_clock::now();
        int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        
        return 0;
    }
    int handleMilvusMobileNetV2Request_(std::shared_ptr<TaskDescriptor> task) {
        spdlog::debug("handleMilvusMobileNetV2Request_");
        spdlog::debug("handleMilvusMobileNetV2Request_ called with task clientKey: {} and jobId: {}", task->clientKey, static_cast<int> (task->jobId));
        key_t clientKey = task->clientKey;
        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(clientControlBlocks[clientKey]->localBuffer->getBuffer());

        float* inputBody = reinterpret_cast<float*>(baseAddr + task->inputOffset + 4 * sizeof(int64_t));
        int64_t* inputShape = reinterpret_cast<int64_t*>(baseAddr + task->inputOffset);
        int64_t batchSize = inputShape[0];
        int64_t inputChannels = inputShape[1];
        int64_t imgSize = inputShape[2]; // width=height, inputShape[3] is also imgSize
        size_t inputBodySize = batchSize * inputChannels * imgSize * inputShape[3]; // size here actually means the number of elements, not bytes
        spdlog::debug("Using inputBodySize: {} which comes from {} * {} * {} * {}", inputBodySize, batchSize, inputChannels, imgSize, inputShape[3]);
        size_t inputShapeSize = 4; // as well as the number of elements
        float* outputPtr = reinterpret_cast<float*>(baseAddr + task->returnOffset + 2 * sizeof(int64_t));
        int64_t* outputShape = reinterpret_cast<int64_t*>(baseAddr + task->returnOffset);
        spdlog::debug("Server has received start of input as: {} and start of output as: {}", static_cast<const void *>(inputShape), static_cast<const void *>(outputShape));

        spdlog::debug("inputOffset: {:X}, returnOffset: {:X}", task->inputOffset, task->returnOffset);
        spdlog::debug("inputShape: {:}, {:X}, {:X}, {:X}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
        spdlog::debug("inputData: {}, {}, {}, {}", inputBody[0], inputBody[1], inputBody[2], inputBody[3]);
        spdlog::debug("outputShape(pre): {:X}, {:X}", outputShape[0], outputShape[1]);
        spdlog::debug("Async IPC Server is calling Milvusmobilenetv2 service with jobId: {}", task->jobId);
        if (milvusmobilenetv2->run(inputBody, inputBodySize, inputShape, inputShapeSize, outputPtr, outputShape)) {
            spdlog::error("Failed to run MobileNetV2");
            return -1;
        }
        spdlog::debug("outputShape(post): {}, {} for handleMilvusMobileNetV2Request_ with task clientKey: {} and jobId: {}", outputShape[0], outputShape[1], task->clientKey, static_cast<int> (task->jobId));
        return 0;
    }

    int handleMobileNetV2Int8Request_(std::shared_ptr<TaskDescriptor> task) {
        spdlog::debug("handleMobileNetV2Int8Request_ called with task clientKey: {} and jobId: {}", task->clientKey, static_cast<int> (task->jobId));
        key_t clientKey = task->clientKey;
        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(clientControlBlocks[clientKey]->localBuffer->getBuffer());

        float* inputBody = reinterpret_cast<float*>(baseAddr + task->inputOffset + 4 * sizeof(int64_t));
        int64_t* inputShape = reinterpret_cast<int64_t*>(baseAddr + task->inputOffset);
        int64_t batchSize = inputShape[0];
        int64_t inputChannels = inputShape[1];
        int64_t imgSize = inputShape[2]; // width=height, inputShape[3] is also imgSize
        size_t inputBodySize = batchSize * inputChannels * imgSize * imgSize; // size here actually means the number of elements, not bytes
        size_t inputShapeSize = 4; // as well as the number of elements
        float* outputPtr = reinterpret_cast<float*>(baseAddr + task->returnOffset + 2 * sizeof(int64_t));
        int64_t* outputShape = reinterpret_cast<int64_t*>(baseAddr + task->returnOffset);
        
        spdlog::debug("inputOffset: {:X}, returnOffset: {:X}", task->inputOffset, task->returnOffset);
        spdlog::debug("inputShape: {:X}, {:X}, {:X}, {:X}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
        spdlog::debug("inputData: {}, {}, {}, {}", inputBody[0], inputBody[1], inputBody[2], inputBody[3]);
        spdlog::debug("outputShape(pre): {:X}, {:X}", outputShape[0], outputShape[1]);
        if (mobilenetv2_int8->run(inputBody, inputBodySize, inputShape, inputShapeSize, outputPtr, outputShape)) {
            spdlog::error("Failed to run MobileNetV2Int8");
            return -1;
        }
        spdlog::debug("outputShape(post): {}, {} for handleMobileNetV2Int8Request_ with task clientKey: {} and jobId: {}", outputShape[0], outputShape[1], task->clientKey, static_cast<int> (task->jobId));
        return 0;
    }

    int handleParamSensitivity_(std::shared_ptr<TaskDescriptor> task) {
        spdlog::debug("handleParamSensitivity_");
        // Implement the logic for handling parameter sensitive requests
        key_t clientKey = task->clientKey;
        uintptr_t baseAddr = reinterpret_cast<uintptr_t>(clientControlBlocks[clientKey]->localBuffer->getBuffer());

        int* input = reinterpret_cast<int*>(baseAddr + task->inputOffset);
        int* output = reinterpret_cast<int*>(baseAddr + task->returnOffset);
        int inputSize = input[0];
        int outputSize = inputSize/64;
        bool cacheTest = input[1] == 1? true : false;

        if (cacheTest) {
            size_t stride = 64;
            size_t numElements = inputSize / stride;
            for (size_t i = 0; i < numElements; ++i) {
                output[i] = input[i * stride + 2]; // Assuming the first two elements
                fprintf(stderr, "Value at index %zu: %d\n", i, output[i]);
            }
        }
        return 0;
    }
};

} // namespace async_ipc

#endif // ASYNC_IPC_SERVER_HPP