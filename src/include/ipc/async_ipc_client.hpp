#ifndef IPC_CLIENT_ASYNC_HPP
#define IPC_CLIENT_ASYNC_HPP

#include "spdlog/spdlog.h"
#include "ipc/ipc_primitives.hpp"
#include "ipc/async_ipc_message.hpp"
#include "misc/modular_dsa.hpp" //work descriptor를 shmem으로 전달하기 위해

namespace async_ipc {

enum class Mode {
    SYNC,
    ASYNC
};

struct Constants {
    static constexpr size_t MAX_NUM_OF_DATA = 2;
    static constexpr size_t MAX_SIZE_OF_DATA = 200 * 1024 * 1024 + 16;
    static constexpr size_t INPUT_SHAPE_SIZE = 4 * sizeof(int64_t);
    static constexpr size_t OUTPUT_SHAPE_SIZE = 2 * sizeof(int64_t);
    static constexpr size_t BUFFERING_DEPTH = 21;
    static constexpr size_t COMPLETION_RECORD_BUFFER_SIZE = sizeof(dsa_completion_record) * BUFFERING_DEPTH;

    static constexpr size_t VIT_BATCH_SIZE = 100;
    static constexpr size_t VIT_ONE_OUTPUT_SIZE = VIT_BATCH_SIZE * 1000 * sizeof(float) + OUTPUT_SHAPE_SIZE; // size in byte, this 1000 is unique to VIT
    static constexpr size_t VIT_ONE_INPUT_SIZE = sizeof(float) * (VIT_BATCH_SIZE * 3 * 384 * 384) + INPUT_SHAPE_SIZE; // size in float(4B), 141557792?
    // batchSize * 3 * inputSize * inputSize + headerOffset; // size in float(4B)
    static constexpr size_t VIT_BUFFER_SIZE = (VIT_ONE_INPUT_SIZE + VIT_ONE_OUTPUT_SIZE) * BUFFERING_DEPTH;

    static constexpr size_t MOBILENETV2_BATCH_SIZE = 200;
    static constexpr size_t MOBILENETV2_ONE_OUTPUT_SIZE = MOBILENETV2_BATCH_SIZE * 1001 * sizeof(float) + OUTPUT_SHAPE_SIZE; // size in byte, this 1001 is unique to MOBILENETV2
    static constexpr size_t MOBILENETV2_ONE_INPUT_SIZE = sizeof(float) * (MOBILENETV2_BATCH_SIZE * 3 * 224 * 224) + INPUT_SHAPE_SIZE; // size in float(4B)
    static constexpr size_t MOBILENETV2_BUFFER_SIZE = (MOBILENETV2_ONE_INPUT_SIZE + MOBILENETV2_ONE_OUTPUT_SIZE) * BUFFERING_DEPTH;

    static constexpr size_t IMG_SIZE = 224 * 224 * 3;
    static constexpr size_t SIMILAR_IMAGES_PER_IMAGE = 3;
    static constexpr size_t EMBEDDING_DIM = 1280;
    static constexpr size_t MILVUS_MOBILENETV2_BATCH_SIZE = 200;
    static constexpr size_t MILVUS_MOBILENETV2_ONE_OUTPUT_SIZE = MILVUS_MOBILENETV2_BATCH_SIZE * IMG_SIZE * SIMILAR_IMAGES_PER_IMAGE * sizeof(float) + OUTPUT_SHAPE_SIZE; // size in byte
    static constexpr size_t MILVUS_MOBILENETV2_ONE_INPUT_SIZE = sizeof(float) * (MILVUS_MOBILENETV2_BATCH_SIZE * EMBEDDING_DIM) + INPUT_SHAPE_SIZE; // size in float(4B)
    static constexpr size_t MILVUS_MOBILENETV2_BUFFER_SIZE = (MILVUS_MOBILENETV2_ONE_INPUT_SIZE + MILVUS_MOBILENETV2_ONE_OUTPUT_SIZE) * BUFFERING_DEPTH;

    static constexpr size_t XGBOOST_NUM_ROWS = 120 * 1024 * 1024 / sizeof(float) / 31; // ~120MB of data
    static constexpr size_t XGBOOST_NUM_FEATURES = 30; // number of features
    // static constexpr size_t XGBOOST_ONE_INPUT_SIZE = ((XGBOOST_NUM_FEATURES + 1) * XGBOOST_NUM_ROWS + 2); // size in float(4B)
    static constexpr size_t XGBOOST_ONE_INPUT_SIZE = 120 * 1024 * 1024 / sizeof(float); // ~120MB of data
    static constexpr size_t XGBOOST_ONE_OUTPUT_SIZE = XGBOOST_NUM_ROWS * sizeof(float); // size in byte
    static constexpr size_t XGBOOST_BUFFER_SIZE = (XGBOOST_ONE_INPUT_SIZE + XGBOOST_ONE_OUTPUT_SIZE) * BUFFERING_DEPTH;

    static constexpr size_t PAGERANK_NUM_NODES = 1000000;
    static constexpr size_t PAGERANK_NUM_EDGES = 10000000;
    static constexpr size_t PAGERANK_ONE_INPUT_SIZE = (PAGERANK_NUM_EDGES * 2 + 2); // size in int
    static constexpr size_t PAGERANK_ONE_OUTPUT_SIZE = PAGERANK_NUM_NODES * sizeof(double); // size in byte
    static constexpr size_t PAGERANK_BUFFER_SIZE = (PAGERANK_ONE_INPUT_SIZE + PAGERANK_ONE_OUTPUT_SIZE) * BUFFERING_DEPTH;

};

class IPCReturn {
private:
public:
    int returnCode;
    int jobId;

    IPCReturn() : returnCode(0) {}
};

class AsyncIPCClient final {
private:
    static constexpr key_t serverKey = 0x1004;
    key_t clientKey;
    key_t clientDSAKey = clientKey + 20000; // to avoid conflict with clientKey

    std::shared_ptr<ipc::MessageQueue> localQueue;
    std::shared_ptr<ipc::SharedMemory> sharedBuffer;
    std::shared_ptr<ipc::SharedMemory> completionRecords;
    int currentBufferIndex = 0;

    bool isDSAEnabled;
    DSA& dsa = DSA::getInstance();
    bool cacheInjection;

    std::shared_ptr<ipc::MessageQueue> globalQueue;

    std::string requestType; // VIT or MOBILENETV2
    bool memoryPinned = false;

    // todo: delete (not used)
    Mode mode;  // SYNC or ASYNC
    bool dynamicBuffer;
    size_t numSizes;
    size_t *sizes;
public:
    explicit AsyncIPCClient(const std::string requestType, 
                            Mode mode,
                            bool dynamicBuffer,
                            size_t numSizes,
                            size_t *sizes,
                            bool cacheInjection = false) : 
        mode(mode), dynamicBuffer(dynamicBuffer), numSizes(numSizes), sizes(sizes), cacheInjection(cacheInjection) {
        // spdlog::set_level(spdlog::level::debug);
        this->requestType = requestType;
        std::transform(this->requestType.begin(), this->requestType.end(), this->requestType.begin(), ::toupper);
        // spdlog::info("sizeof(dsa_completion_record): {}", sizeof(dsa_completion_record)); // for debugging: was 32 bytes.
        if (mode == Mode::ASYNC) {
            char * envCacheInjection = std::getenv("DSA_CACHE_INJECTION");
            if (envCacheInjection != nullptr && std::strcmp(envCacheInjection, "on") == 0) {
                spdlog::info("Cache injection enabled");
                cacheInjection = true;
            }

            globalQueue = std::make_shared<ipc::MessageQueue>(serverKey);
            if (globalQueue->attach()) {
                spdlog::error("Failed to attach to the message queue");
                throw std::runtime_error("Failed to attach to the message queue");
            }

            prepConnection();
            ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER),};
            createConnectMessage(rawMessage);
            if (globalQueue->send(rawMessage)) {
                spdlog::error("Failed to send a connect message");
                throw std::runtime_error("Failed to send a connect message");
            }
            if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
                spdlog::error("Failed to receive a connect response");
                throw std::runtime_error("Failed to receive a connect response");
            }
            Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
            ConnectResponse& response = reinterpret_cast<ConnectResponse&>(message.connectResponse);
            if (response.returnCode != 0) {
                spdlog::error("Failed to connect {}", response.returnCode);
                throw std::runtime_error("Failed to connect");
            } else {
                spdlog::info("Connected to the server");
            }
        } else {
            spdlog::info("Sync mode is for test purpose only");
            throw std::runtime_error("Not implemented yet");
        }
    }

    ~AsyncIPCClient() {
        // disconnect
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER),};
        spdlog::debug("Inside AsyncIPCClient, Sending a disconnect message now.");
        createDisconnectMessage(rawMessage);
        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
        }
        async_ipc::Message message = reinterpret_cast<async_ipc::Message&>(rawMessage.mdata);
        DisconnectResponse& response = reinterpret_cast<DisconnectResponse&>(message.disconnectResponse);
        if (response.returnCode != 0) {
            spdlog::error("returnCode: {}", response.returnCode);
            spdlog::error("Failed to disconnect: {} ({})", strerror(errno), errno);
            // throw std::runtime_error("Failed to disconnect");
        }
        localQueue->remove();
        sharedBuffer->remove();
        if (isDSAEnabled) {
            completionRecords->remove();
        }
    }
    AsyncIPCClient(const AsyncIPCClient&) = delete;
    AsyncIPCClient& operator=(const AsyncIPCClient&) = delete;
    AsyncIPCClient(AsyncIPCClient&&) = delete;
    AsyncIPCClient& operator=(AsyncIPCClient&&) = delete;

    void setMemoryPinned(bool memoryPinned) {
        this->memoryPinned = memoryPinned;
    }

    void prepConnection() {
        clientKey = getpid();
        localQueue = std::make_shared<ipc::MessageQueue>(clientKey);
        localQueue->create();
        if (requestType == "VIT") {
            sharedBuffer = std::make_shared<ipc::SharedMemory>(clientKey, Constants::VIT_BUFFER_SIZE);
        } else if (requestType == "MOBILENETV2") {
            sharedBuffer = std::make_shared<ipc::SharedMemory>(clientKey, Constants::MOBILENETV2_BUFFER_SIZE);
        } else if (requestType == "XGBOOST") {
            sharedBuffer = std::make_shared<ipc::SharedMemory>(clientKey, Constants::XGBOOST_BUFFER_SIZE);
        } else if (requestType == "PAGERANK") {
            sharedBuffer = std::make_shared<ipc::SharedMemory>(clientKey, Constants::PAGERANK_BUFFER_SIZE);
        } else if (requestType == "MILVUS_MOBILENETV2") {
            sharedBuffer = std::make_shared<ipc::SharedMemory>(clientKey, Constants::MILVUS_MOBILENETV2_BUFFER_SIZE);
        } else if (requestType == "MOBILENETV2INT8") {
            sharedBuffer = std::make_shared<ipc::SharedMemory>(clientKey, Constants::MOBILENETV2_BUFFER_SIZE);
        } else if (requestType == "PARAM_SENSITIVITY" || requestType == "PARAM-SENS") {
            sharedBuffer = std::make_shared<ipc::SharedMemory>(clientKey, Constants::MAX_SIZE_OF_DATA);
        } else {
            spdlog::error("Unknown requestType: {}", requestType);
            throw std::runtime_error("Unknown requestType");
        }
        sharedBuffer->create();
        if (std::getenv("IPC_DSA") != nullptr && \
                std::strcmp(std::getenv("IPC_DSA"), "on") == 0 && \
                !dsa.isInitialized()) {
            completionRecords = std::make_shared<ipc::SharedMemory>(clientDSAKey, Constants::COMPLETION_RECORD_BUFFER_SIZE);
            completionRecords->create();
            completionRecords->pin();
            dsa.init();
            isDSAEnabled = true;
            spdlog::info("IPC_DSA is enabled");
            spdlog::info("DSA GENCAP: {:#X}", dsa.getGenCap());
            // dsa.initCompRecords(reinterpret_cast<dsa_completion_record*>(completionRecords->getBuffer()),
                                // cacheInjection);

            // void* bufferAddr = copyDescriptors->getBuffer();
            // void* alignedBufferAddr_32B = reinterpret_cast<void*>((reinterpret_cast<uint64_t>(bufferAddr) + 31) & ~31);
            // if (bufferAddr != alignedBufferAddr_32B) {
            //     spdlog::error("Buffer is not aligned to 32 bytes");
            //     std::runtime_error("Buffer is not aligned to 32 bytes");
            // } else {
            //     spdlog::info("Buffer is aligned to 32 bytes");
            // }
        } else {
            spdlog::info("IPC_DSA enabling skipped");
            isDSAEnabled = false;
        }
    }

    void createConnectMessage(ipc::Message& rawMessage) {
        rawMessage.mtype = static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER);
        Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = MessageType::CONNECT;
        message.connect.clientKey = clientKey;
        message.connect.isDSA = isDSAEnabled;
        message.connect.clientDSAKey = clientDSAKey;
    }

    void createDisconnectMessage(ipc::Message& rawMessage) {
        rawMessage.mtype = static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER);
        Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = MessageType::DISCONNECT;
        message.disconnect.clientKey = clientKey;
        message.disconnect.isDSA = isDSAEnabled;
        message.disconnect.clientDSAKey = clientDSAKey;
    }

    inline int getCurrentBufferIndex() const {
        return currentBufferIndex;
    }

    inline int incrementCurrentBufferIndex() {
        currentBufferIndex++;
        if (currentBufferIndex == Constants::BUFFERING_DEPTH) {
            currentBufferIndex = 0;
        }
        return currentBufferIndex;
    }

    Response requestVisionTransformer(float* inputTensor) {
        spdlog::info("requestVisionTransformerAsync");
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::REQUEST;
        message.clientKey = clientKey;
        async_ipc::Request& request = message.request;
        request.requestType = static_cast<long>(RequestType::VIT);

        if (isDSAEnabled) {
            int currentBufferIndex = getCurrentBufferIndex();

            dsa_completion_record* completionRecord = reinterpret_cast<dsa_completion_record*>(
                static_cast<uint8_t*>(completionRecords->getBuffer()) + sizeof(dsa_completion_record) * currentBufferIndex
            );
            uint8_t* inputBuffer;
            if (requestType == "VIT") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (Constants::VIT_ONE_INPUT_SIZE + Constants::VIT_ONE_OUTPUT_SIZE) * currentBufferIndex;
            } else if (requestType == "MOBILENETV2") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (Constants::MOBILENETV2_ONE_INPUT_SIZE + Constants::MOBILENETV2_ONE_OUTPUT_SIZE) * currentBufferIndex;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            uint8_t* returnBuffer;
            spdlog::debug("returnBuffer: {:X}", reinterpret_cast<uintptr_t>(returnBuffer));
            if (requestType == "VIT") {
                returnBuffer = inputBuffer + Constants::VIT_ONE_INPUT_SIZE;
            } else if (requestType == "MOBILENETV2") {
                returnBuffer = inputBuffer + Constants::MOBILENETV2_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }

            { // wait until the buffer is ready
                while (*reinterpret_cast<volatile uint32_t*>(returnBuffer) == 0xdeadbeef) {
                    usleep(100000);
                }
                *reinterpret_cast<volatile uint32_t*>(returnBuffer) = 0xdeadbeef;
            }
            incrementCurrentBufferIndex();

            if (reinterpret_cast<uintptr_t>(completionRecord) % alignof(dsa_completion_record) != 0) {
                throw std::runtime_error("Pointer is not properly aligned for dsa_completion_record");
            }
            
            if (reinterpret_cast<uintptr_t>(completionRecord) % 32 != 0) {
                throw std::runtime_error("Pointer is not properly aligned to 32 bytes");
            }

            // spdlog::info("completionRecord: {:#X}", reinterpret_cast<uintptr_t>(completionRecord));
            size_t memcpySize;
            if (requestType == "VIT") {
                memcpySize = Constants::VIT_ONE_INPUT_SIZE;
            } else if (requestType == "MOBILENETV2") {
                memcpySize = Constants::MOBILENETV2_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }


            volatile uint8_t* completeStatus = &completionRecord->status;
            dsa.memcpy(reinterpret_cast<void*>(inputBuffer),
                       reinterpret_cast<const void*>(inputTensor),
                       memcpySize,
                       completionRecord,
                       cacheInjection);

            // for ::debug
            // volatile uint8_t* completeStatus = &completionRecord->status;
            // while (*completeStatus == 0) {
            //     usleep(100000);
            // }
            // int64_t* inputShape = reinterpret_cast<int64_t*>(inputBuffer);
            // spdlog::debug("inputshape[3]: {}, {}, {}, {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
            // spdlog::debug("inputBuffer: {:X}", reinterpret_cast<uintptr_t>(inputBuffer));
            // float* inputBody = reinterpret_cast<float*>(inputBuffer + 4 * sizeof(int64_t));
            // spdlog::debug("inputData: {}, {}, {}, {}", inputBody[0], inputBody[1], inputBody[2], inputBody[3]);


            request.isDSA = isDSAEnabled;
            request.inputOffset = reinterpret_cast<uint64_t>(inputBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.returnOffset = reinterpret_cast<uint64_t>(returnBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.compRecOffset = reinterpret_cast<uint64_t>(completionRecord) - reinterpret_cast<uint64_t>(completionRecords->getBuffer());
            // uintptr_t destinationshouldbe = reinterpret_cast<uintptr_t>(sharedBuffer->getBuffer()) + request.inputOffset;
            // int64_t* inputShapePtr = reinterpret_cast<int64_t*>(destinationshouldbe);
            // spdlog::debug("inputShapePtr: {}, {}, {}, {}", inputShapePtr[0], inputShapePtr[1], inputShapePtr[2], inputShapePtr[3]);
            // spdlog::debug("inputOffset: {:X}, returnOffset: {:X}, compRecOffset: {:X}", request.inputOffset, request.returnOffset, request.compRecOffset);
        } else {
            spdlog::error("DSA is not enabled");
            throw std::runtime_error("DSA is not enabled");
        }
        
        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::Response response = reinterpret_cast<Message&>(rawMessage.mdata).response;
        return response;
    }

    Response requestMobileNetV2(float* inputTensor) {
        spdlog::info("requestMobileNetV2");
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::REQUEST;
        message.clientKey = clientKey;
        async_ipc::Request& request = message.request;
        request.requestType = static_cast<long>(RequestType::MOBILENETV2);

        if (isDSAEnabled) {
            int currentBufferIndex = getCurrentBufferIndex();

            dsa_completion_record* completionRecord = reinterpret_cast<dsa_completion_record*>(
                static_cast<uint8_t*>(completionRecords->getBuffer()) + sizeof(dsa_completion_record) * currentBufferIndex
            );
            uint8_t* inputBuffer;
            if (requestType == "VIT") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (Constants::VIT_ONE_INPUT_SIZE + Constants::VIT_ONE_OUTPUT_SIZE) * currentBufferIndex;
            } else if (requestType == "MOBILENETV2") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (Constants::MOBILENETV2_ONE_INPUT_SIZE + Constants::MOBILENETV2_ONE_OUTPUT_SIZE) * currentBufferIndex;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            uint8_t* returnBuffer;
            if (requestType == "VIT") {
                returnBuffer = inputBuffer + Constants::VIT_ONE_INPUT_SIZE;
            } else if (requestType == "MOBILENETV2") {
                returnBuffer = inputBuffer + Constants::MOBILENETV2_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }

            { // wait until the buffer is ready
                while (*reinterpret_cast<volatile uint32_t*>(returnBuffer) == 0xdeadbeef) {
                    usleep(100000);
                }
                *reinterpret_cast<volatile uint32_t*>(returnBuffer) = 0xdeadbeef;
            }
            incrementCurrentBufferIndex();

            if (reinterpret_cast<uintptr_t>(completionRecord) % alignof(dsa_completion_record) != 0) {
                throw std::runtime_error("Pointer is not properly aligned for dsa_completion_record");
            }
            
            if (reinterpret_cast<uintptr_t>(completionRecord) % 32 != 0) {
                throw std::runtime_error("Pointer is not properly aligned to 32 bytes");
            }

            // spdlog::info("completionRecord: {:#X}", reinterpret_cast<uintptr_t>(completionRecord));
            size_t memcpySize;
            if (requestType == "VIT") {
                memcpySize = Constants::VIT_ONE_INPUT_SIZE;
            } else if (requestType == "MOBILENETV2") {
                memcpySize = Constants::MOBILENETV2_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            volatile uint8_t* completeStatus = &completionRecord->status;
            
            spdlog::debug("requestMobileNetV2 with currentBufferIndex: {}, completionRecord address: {}, inputBuffer address: {}, and returnBuffer address: {}",  getCurrentBufferIndex(), static_cast<const void*>(completionRecord), static_cast<const void *>(inputBuffer), static_cast<const void *>(returnBuffer));
            
            dsa.memcpy(reinterpret_cast<void*>(inputBuffer),
                       reinterpret_cast<const void*>(inputTensor),
                       memcpySize,
                       completionRecord,
                       cacheInjection);

            // volatile uint8_t* completeStatus = &completionRecord->status;
            // while (*completeStatus == 0) {
            //     usleep(100000);
            // }
            // int64_t* inputShape = reinterpret_cast<int64_t*>(inputBuffer);
            // spdlog::debug("inputshape[3]: {}, {}, {}, {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
            // spdlog::debug("inputBuffer: {:X}", reinterpret_cast<uintptr_t>(inputBuffer));
            // float* inputBody = reinterpret_cast<float*>(inputBuffer + 4 * sizeof(int64_t));
            // spdlog::debug("inputData: {}, {}, {}, {}", inputBody[0], inputBody[1], inputBody[2], inputBody[3]);


            request.isDSA = isDSAEnabled;
            request.inputOffset = reinterpret_cast<uint64_t>(inputBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.returnOffset = reinterpret_cast<uint64_t>(returnBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.compRecOffset = reinterpret_cast<uint64_t>(completionRecord) - reinterpret_cast<uint64_t>(completionRecords->getBuffer());

            uintptr_t destinationshouldbe = reinterpret_cast<uintptr_t>(sharedBuffer->getBuffer()) + request.inputOffset;
            int64_t* inputShapePtr = reinterpret_cast<int64_t*>(destinationshouldbe);
            spdlog::debug("inputShapePtr: {}, {}, {}, {}", inputShapePtr[0], inputShapePtr[1], inputShapePtr[2], inputShapePtr[3]);
            spdlog::debug("inputOffset: {:X}, returnOffset: {:X}, compRecOffset: {:X}", request.inputOffset, request.returnOffset, request.compRecOffset);
        } else {
            spdlog::error("DSA is not enabled");
            throw std::runtime_error("DSA is not enabled");
        }
        
        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::Response response = reinterpret_cast<Message&>(rawMessage.mdata).response;
        return response;
    }

    Response requestXGBoost(float *input) {
        spdlog::info("requestXGBoost");
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::REQUEST;
        message.clientKey = clientKey;
        async_ipc::Request& request = message.request;
        request.requestType = static_cast<long>(RequestType::XGBOOST);

        if (isDSAEnabled) {
            int currentBufferIndex = getCurrentBufferIndex();

            dsa_completion_record* completionRecord = reinterpret_cast<dsa_completion_record*>(
                static_cast<uint8_t*>(completionRecords->getBuffer()) + sizeof(dsa_completion_record) * currentBufferIndex
            );
            uint8_t* inputBuffer;
            if (requestType == "XGBOOST") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (Constants::XGBOOST_ONE_INPUT_SIZE + Constants::XGBOOST_ONE_OUTPUT_SIZE) * currentBufferIndex;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            uint8_t* returnBuffer;
            if (requestType == "XGBOOST") {
                returnBuffer = inputBuffer + Constants::XGBOOST_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }

            { // wait until the buffer is ready
                while (*reinterpret_cast<volatile uint32_t*>(returnBuffer) == 0xdeadbeef) {
                    // __sync_synchronize();  // memory barrier
                    usleep(1000);
                }
                *reinterpret_cast<volatile uint32_t*>(returnBuffer) = 0xdeadbeef;
            }
            incrementCurrentBufferIndex();

            if (reinterpret_cast<uintptr_t>(completionRecord) % alignof(dsa_completion_record) != 0) {
                throw std::runtime_error("Pointer is not properly aligned for dsa_completion_record");
            }
            
            if (reinterpret_cast<uintptr_t>(completionRecord) % 32 != 0) {
                throw std::runtime_error("Pointer is not properly aligned to 32 bytes");
            }

            // spdlog::info("completionRecord: {:#X}", reinterpret_cast<uintptr_t>(completionRecord));
            size_t memcpySize;
            if (requestType == "XGBOOST") {
                memcpySize = Constants::XGBOOST_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            volatile uint8_t* completeStatus = &completionRecord->status;
            dsa.memcpy(reinterpret_cast<void*>(inputBuffer),
                       reinterpret_cast<const void*>(input),
                       memcpySize,
                       completionRecord,
                       cacheInjection);

            request.isDSA = isDSAEnabled;
            request.inputOffset = reinterpret_cast<uint64_t>(inputBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.returnOffset = reinterpret_cast<uint64_t>(returnBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.compRecOffset = reinterpret_cast<uint64_t>(completionRecord) - reinterpret_cast<uint64_t>(completionRecords->getBuffer());

            uintptr_t destinationshouldbe = reinterpret_cast<uintptr_t>(sharedBuffer->getBuffer()) + request.inputOffset;
            int64_t* inputShapePtr = reinterpret_cast<int64_t*>(destinationshouldbe);
            spdlog::debug("inputShapePtr: {}, {}, {}, {}", inputShapePtr[0], inputShapePtr[1], inputShapePtr[2], inputShapePtr[3]);
            spdlog::debug("inputOffset: {:X}, returnOffset: {:X}, compRecOffset: {:X}", request.inputOffset, request.returnOffset, request.compRecOffset);
        } else {
            spdlog::error("DSA is not enabled");
            throw std::runtime_error("DSA is not enabled");
        }

        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::Response response = reinterpret_cast<Message&>(rawMessage.mdata).response;
        return response;
    }

    Response requestPageRank(int *input) {
        spdlog::info("requestPageRank");
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::REQUEST;
        message.clientKey = clientKey;
        async_ipc::Request& request = message.request;
        request.requestType = static_cast<long>(RequestType::PAGERANK);

        if (isDSAEnabled) {
            int currentBufferIndex = getCurrentBufferIndex();

            dsa_completion_record* completionRecord = reinterpret_cast<dsa_completion_record*>(
                static_cast<uint8_t*>(completionRecords->getBuffer()) + Constants::COMPLETION_RECORD_BUFFER_SIZE * currentBufferIndex
            );
            uint8_t* inputBuffer;
            if (requestType == "PAGERANK") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (Constants::PAGERANK_ONE_INPUT_SIZE + Constants::PAGERANK_ONE_OUTPUT_SIZE) * currentBufferIndex;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            uint8_t* returnBuffer;
            if (requestType == "PAGERANK") {
                returnBuffer = inputBuffer + Constants::PAGERANK_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }

            { // wait until the buffer is ready
                while (*reinterpret_cast<volatile uint32_t*>(returnBuffer) == 0xdeadbeef) {
                    // __sync_synchronize();  // memory barrier
                    usleep(1000);
                }
                *reinterpret_cast<volatile uint32_t*>(returnBuffer) = 0xdeadbeef;
            }
            incrementCurrentBufferIndex();

            if (reinterpret_cast<uintptr_t>(completionRecord) % alignof(dsa_completion_record) != 0) {
                throw std::runtime_error("Pointer is not properly aligned for dsa_completion_record");
            }
            
            if (reinterpret_cast<uintptr_t>(completionRecord) % 32 != 0) {
                throw std::runtime_error("Pointer is not properly aligned to 32 bytes");
            }

            // spdlog::info("completionRecord: {:#X}", reinterpret_cast<uintptr_t>(completionRecord));
            size_t memcpySize;
            if (requestType == "PAGERANK") {
                memcpySize = Constants::PAGERANK_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            volatile uint8_t* completeStatus = &completionRecord->status;
            dsa.memcpy(reinterpret_cast<void*>(inputBuffer),
                       reinterpret_cast<const void*>(input),
                       memcpySize,
                       completionRecord,
                       cacheInjection);

            request.isDSA = isDSAEnabled;
            request.inputOffset = reinterpret_cast<uint64_t>(inputBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.returnOffset = reinterpret_cast<uint64_t>(returnBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.compRecOffset = reinterpret_cast<uint64_t>(completionRecord) - reinterpret_cast<uint64_t>(completionRecords->getBuffer());

            uintptr_t destinationshouldbe = reinterpret_cast<uintptr_t>(sharedBuffer->getBuffer()) + request.inputOffset;
            int64_t* inputShapePtr = reinterpret_cast<int64_t*>(destinationshouldbe);
            spdlog::debug("inputShapePtr: {}, {}, {}, {}", inputShapePtr[0], inputShapePtr[1], inputShapePtr[2], inputShapePtr[3]);
            spdlog::debug("inputOffset: {:X}, returnOffset: {:X}, compRecOffset: {:X}", request.inputOffset, request.returnOffset, request.compRecOffset);
        } else {
            spdlog::error("DSA is not enabled");
            throw std::runtime_error("DSA is not enabled");
        }
        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::Response response = reinterpret_cast<Message&>(rawMessage.mdata).response;
        return response;
    }

    Response requestMilvusMobileNetV2(float* inputTensor) {
        spdlog::info("requestMilvusMobileNetV2");
        //spdlog::debug("requestMilvusMobileNetV2 with currentBufferIndex {}",  getCurrentBufferIndex());
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::REQUEST;
        message.clientKey = clientKey;
        async_ipc::Request& request = message.request;
        request.requestType = static_cast<long>(RequestType::MILVUS_MOBILENETV2);
        spdlog::debug("Using total bufferlength: {}", Constants::BUFFERING_DEPTH);

        if (isDSAEnabled) {
            int currentBufferIndex = getCurrentBufferIndex();

            spdlog::debug("Using \nMILVUS_MOBILENETV2_BATCH_SIZE {}\n MILVUS_MOBILENETV2_ONE_OUTPUT_SIZE {}\nMILVUS_MOBILENETV2_ONE_INPUT_SIZE {}\nMILVUS_MOBILENETV2_BUFFER_SIZE {}", Constants::MILVUS_MOBILENETV2_BATCH_SIZE, Constants::MILVUS_MOBILENETV2_ONE_OUTPUT_SIZE, Constants::MILVUS_MOBILENETV2_ONE_INPUT_SIZE, Constants::MILVUS_MOBILENETV2_BUFFER_SIZE);

            dsa_completion_record* completionRecord = reinterpret_cast<dsa_completion_record*>(
                static_cast<uint8_t*>(completionRecords->getBuffer()) + sizeof(dsa_completion_record) * currentBufferIndex
            );
            uint8_t* inputBuffer;
            if (requestType == "MILVUS_MOBILENETV2") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (Constants::MILVUS_MOBILENETV2_ONE_INPUT_SIZE + Constants::MILVUS_MOBILENETV2_ONE_OUTPUT_SIZE) * currentBufferIndex;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            uint8_t* returnBuffer;
            if (requestType == "MILVUS_MOBILENETV2") {
                returnBuffer = inputBuffer + Constants::MILVUS_MOBILENETV2_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            spdlog::debug("Start of inputbuffer is: {} and Sending address to server: {}", static_cast<const void*>(inputBuffer), static_cast<const void*>(returnBuffer));

            { // wait until the buffer is ready
                while (*reinterpret_cast<volatile uint32_t*>(returnBuffer) == 0xdeadbeef) {
                    usleep(100000);
                }
                *reinterpret_cast<volatile uint32_t*>(returnBuffer) = 0xdeadbeef;
            }
            incrementCurrentBufferIndex();

            if (reinterpret_cast<uintptr_t>(completionRecord) % alignof(dsa_completion_record) != 0) {
                throw std::runtime_error("Pointer is not properly aligned for dsa_completion_record");
            }
            
            if (reinterpret_cast<uintptr_t>(completionRecord) % 32 != 0) {
                throw std::runtime_error("Pointer is not properly aligned to 32 bytes");
            }

            // spdlog::info("completionRecord: {:#X}", reinterpret_cast<uintptr_t>(completionRecord));
            size_t memcpySize;
            if (requestType == "MILVUS_MOBILENETV2") {
                memcpySize = Constants::MILVUS_MOBILENETV2_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            volatile uint8_t* completeStatus = &completionRecord->status;
            spdlog::debug("requestMobileNetV2 with currentBufferIndex: {}, completionRecord address: {}, inputBuffer address: {}, and returnBuffer address: {}",  getCurrentBufferIndex(), static_cast<const void*>(completionRecord), static_cast<const void *>(inputBuffer), static_cast<const void *>(returnBuffer));
            dsa.memcpy(reinterpret_cast<void*>(inputBuffer),
                       reinterpret_cast<const void*>(inputTensor),
                       memcpySize,
                       completionRecord,
                       cacheInjection);

            // volatile uint8_t* completeStatus = &completionRecord->status;
            // while (*completeStatus == 0) {
            //     usleep(100000);
            // }
            // int64_t* inputShape = reinterpret_cast<int64_t*>(inputBuffer);
            // spdlog::debug("inputshape[3]: {}, {}, {}, {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
            // spdlog::debug("inputBuffer: {:X}", reinterpret_cast<uintptr_t>(inputBuffer));
            // float* inputBody = reinterpret_cast<float*>(inputBuffer + 4 * sizeof(int64_t));
            // spdlog::debug("inputData: {}, {}, {}, {}", inputBody[0], inputBody[1], inputBody[2], inputBody[3]);

            request.isDSA = isDSAEnabled;
            request.inputOffset = reinterpret_cast<uint64_t>(inputBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.returnOffset = reinterpret_cast<uint64_t>(returnBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.compRecOffset = reinterpret_cast<uint64_t>(completionRecord) - reinterpret_cast<uint64_t>(completionRecords->getBuffer());

            uintptr_t destinationshouldbe = reinterpret_cast<uintptr_t>(sharedBuffer->getBuffer()) + request.inputOffset;
            int64_t* inputShapePtr = reinterpret_cast<int64_t*>(destinationshouldbe);
            spdlog::debug("inputShapePtr: {}, {}, {}, {}", inputShapePtr[0], inputShapePtr[1], inputShapePtr[2], inputShapePtr[3]);
            spdlog::debug("inputOffset: {:X}, returnOffset: {:X}, compRecOffset: {:X}", request.inputOffset, request.returnOffset, request.compRecOffset);
            spdlog::debug("Raw inputOffset: {}, returnOffset: {}, compRecOffset: {}", request.inputOffset, request.returnOffset, request.compRecOffset);
            spdlog::debug("Server writing at: {}", static_cast<const void*>(inputShapePtr));
        } else {
            spdlog::error("DSA is not enabled");
            throw std::runtime_error("DSA is not enabled");
        }
        spdlog::debug("Sending message to server for requesting inference");
        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }

        spdlog::debug("Waiting to receive message from server of inference");
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        spdlog::debug("Succesfully received message from server of inference");
        async_ipc::Response response = reinterpret_cast<Message&>(rawMessage.mdata).response;
        return response;
    }

    Response requestMobileNetV2Int8(float* inputTensor) {
        spdlog::info("requestMobileNetV2Int8");
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::REQUEST;
        message.clientKey = clientKey;
        async_ipc::Request& request = message.request;
        request.requestType = static_cast<long>(RequestType::MOBILENETV2INT8);

        if (isDSAEnabled) {
            int currentBufferIndex = getCurrentBufferIndex();

            dsa_completion_record* completionRecord = reinterpret_cast<dsa_completion_record*>(
                static_cast<uint8_t*>(completionRecords->getBuffer()) + sizeof(dsa_completion_record) * currentBufferIndex
            );
            uint8_t* inputBuffer;
            if (requestType == "MOBILENETV2INT8") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (Constants::MOBILENETV2_ONE_INPUT_SIZE + Constants::MOBILENETV2_ONE_OUTPUT_SIZE) * currentBufferIndex;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            uint8_t* returnBuffer;
            if (requestType == "MOBILENETV2INT8") {
                returnBuffer = inputBuffer + Constants::MOBILENETV2_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }

            { // wait until the buffer is ready
                while (*reinterpret_cast<volatile uint32_t*>(returnBuffer) == 0xdeadbeef) {
                    usleep(100000);
                }
                *reinterpret_cast<volatile uint32_t*>(returnBuffer) = 0xdeadbeef;
            }
            incrementCurrentBufferIndex();

            if (reinterpret_cast<uintptr_t>(completionRecord) % alignof(dsa_completion_record) != 0) {
                throw std::runtime_error("Pointer is not properly aligned for dsa_completion_record");
            }
            
            if (reinterpret_cast<uintptr_t>(completionRecord) % 32 != 0) {
                throw std::runtime_error("Pointer is not properly aligned to 32 bytes");
            }

            // spdlog::info("completionRecord: {:#X}", reinterpret_cast<uintptr_t>(completionRecord));
            size_t memcpySize;
            if (requestType == "MOBILENETV2INT8") {
                memcpySize = Constants::MOBILENETV2_ONE_INPUT_SIZE;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            volatile uint8_t* completeStatus = &completionRecord->status;
            
            spdlog::debug("requestMobileNetV2 with currentBufferIndex: {}, completionRecord address: {}, inputBuffer address: {}, and returnBuffer address: {}",  getCurrentBufferIndex(), static_cast<const void*>(completionRecord), static_cast<const void *>(inputBuffer), static_cast<const void *>(returnBuffer));
            
            dsa.memcpy(reinterpret_cast<void*>(inputBuffer),
                       reinterpret_cast<const void*>(inputTensor),
                       memcpySize,
                       completionRecord,
                       cacheInjection);

            // volatile uint8_t* completeStatus = &completionRecord->status;
            // while (*completeStatus == 0) {
            //     usleep(100000);
            // }
            // int64_t* inputShape = reinterpret_cast<int64_t*>(inputBuffer);
            // spdlog::debug("inputshape[3]: {}, {}, {}, {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3]);
            // spdlog::debug("inputBuffer: {:X}", reinterpret_cast<uintptr_t>(inputBuffer));
            // float* inputBody = reinterpret_cast<float*>(inputBuffer + 4 * sizeof(int64_t));
            // spdlog::debug("inputData: {}, {}, {}, {}", inputBody[0], inputBody[1], inputBody[2], inputBody[3]);


            request.isDSA = isDSAEnabled;
            request.inputOffset = reinterpret_cast<uint64_t>(inputBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.returnOffset = reinterpret_cast<uint64_t>(returnBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.compRecOffset = reinterpret_cast<uint64_t>(completionRecord) - reinterpret_cast<uint64_t>(completionRecords->getBuffer());

            uintptr_t destinationshouldbe = reinterpret_cast<uintptr_t>(sharedBuffer->getBuffer()) + request.inputOffset;
            int64_t* inputShapePtr = reinterpret_cast<int64_t*>(destinationshouldbe);
            spdlog::debug("inputShapePtr: {}, {}, {}, {}", inputShapePtr[0], inputShapePtr[1], inputShapePtr[2], inputShapePtr[3]);
            spdlog::debug("inputOffset: {:X}, returnOffset: {:X}, compRecOffset: {:X}", request.inputOffset, request.returnOffset, request.compRecOffset);
        } else {
            spdlog::error("DSA is not enabled");
            throw std::runtime_error("DSA is not enabled");
        }
        
        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::Response response = reinterpret_cast<Message&>(rawMessage.mdata).response;
        return response;
    }

    Response paramSensitivity(int* input, int size, bool cacheTest = false) {
        spdlog::info("paramSensitivity");
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::REQUEST;
        message.clientKey = clientKey;
        async_ipc::Request& request = message.request;
        request.requestType = static_cast<long>(RequestType::PARAM_SENSITIVITY);

        if (isDSAEnabled) {
            int currentBufferIndex = getCurrentBufferIndex();

            dsa_completion_record* completionRecord = reinterpret_cast<dsa_completion_record*>(
                static_cast<uint8_t*>(completionRecords->getBuffer()) + sizeof(dsa_completion_record) * currentBufferIndex
            );
            uint8_t* inputBuffer;
            if (requestType == "PARAM_SENSITIVITY") {
                inputBuffer = reinterpret_cast<uint8_t*>(sharedBuffer->getBuffer()) + (size + size/64) * currentBufferIndex;
                // pointer of int to inputBuffer
                int* inputPtr = reinterpret_cast<int*>(inputBuffer);
                inputPtr[0] = size;
                inputPtr[1] = cacheTest ? 1 : 0; // placeholder for the second value
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            uint8_t* returnBuffer;
            if (requestType == "PARAM_SENSITIVITY") {
                returnBuffer = inputBuffer + size;
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }

            { // wait until the buffer is ready
                while (*reinterpret_cast<volatile uint32_t*>(returnBuffer) == 0xdeadbeef) {
                    usleep(100000);
                }
                *reinterpret_cast<volatile uint32_t*>(returnBuffer) = 0xdeadbeef;
            }
            incrementCurrentBufferIndex();

            if (reinterpret_cast<uintptr_t>(completionRecord) % alignof(dsa_completion_record) != 0) {
                throw std::runtime_error("Pointer is not properly aligned for dsa_completion_record");
            }
            
            if (reinterpret_cast<uintptr_t>(completionRecord) % 32 != 0) {
                throw std::runtime_error("Pointer is not properly aligned to 32 bytes");
            }

            size_t memcpySize;
            if (requestType == "PARAM_SENSITIVITY") {
                memcpySize = size; // this is dynamically set. Assume the size is passed correctly
            } else {
                spdlog::error("Unknown requestType: {}", requestType);
                throw std::runtime_error("Unknown requestType");
            }
            volatile uint8_t* completeStatus = &completionRecord->status;
            spdlog::debug("paramSensitivity with currentBufferIndex: {}, completionRecord address: {}, inputBuffer address: {}, and returnBuffer address: {}",  getCurrentBufferIndex(), static_cast<const void*>(completionRecord), static_cast<const void *>(inputBuffer), static_cast<const void *>(returnBuffer));
            dsa.memcpy(reinterpret_cast<void*>(inputBuffer),
                       reinterpret_cast<const void*>(input),
                       memcpySize,
                       completionRecord,
                       cacheInjection);
            
            request.isDSA = isDSAEnabled;
            request.inputOffset = reinterpret_cast<uint64_t>(inputBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.returnOffset = reinterpret_cast<uint64_t>(returnBuffer) - reinterpret_cast<uint64_t>(sharedBuffer->getBuffer());
            request.compRecOffset   = reinterpret_cast<uint64_t>(completionRecord) - reinterpret_cast<uint64_t>(completionRecords->getBuffer());

            spdlog::debug("Input Offset: {:X}, Return Offset: {:X}, Completion Record Offset: {:X}", request.inputOffset, request.returnOffset, request.compRecOffset);
            uintptr_t destinationshouldbe = reinterpret_cast<uintptr_t>(sharedBuffer->getBuffer()) + request.inputOffset;
            int64_t* inputShapePtr = reinterpret_cast<int64_t*>(destinationshouldbe);
            spdlog::debug("inputShapePtr: {}, {}, {}, {}", inputShapePtr[0], inputShapePtr[1], inputShapePtr[2], inputShapePtr[3]);
            spdlog::debug("inputOffset: {:X}, returnOffset: {:X}, compRecOffset: {:X}", request.inputOffset, request.returnOffset, request.compRecOffset);
        } else {
            spdlog::error("DSA is not enabled");
            throw std::runtime_error("DSA is not enabled");
        }

        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::Response response = reinterpret_cast<Message&>(rawMessage.mdata).response;
        return response;
    }
    
    QueryResponse queryCOCO(int jobId) {
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::QUERY;
        message.clientKey = clientKey;
        async_ipc::Query& query = message.query;
        query.clientKey = clientKey;
        query.jobId = jobId;

        spdlog::debug("QueryCOCO sending a query message to ask about task status.");

        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::QueryResponse response = reinterpret_cast<Message&>(rawMessage.mdata).queryResponse;
        return response;
    }

    QueryResponse queryXGBoost(int jobId) {
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::QUERY;
        message.clientKey = clientKey;
        async_ipc::Query& query = message.query;
        query.clientKey = clientKey;
        query.jobId = jobId;

        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::QueryResponse response = reinterpret_cast<Message&>(rawMessage.mdata).queryResponse;
        return response;
    }

    QueryResponse queryPageRank(int jobId) {
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::QUERY;
        message.clientKey = clientKey;
        async_ipc::Query& query = message.query;
        query.clientKey = clientKey;
        query.jobId = jobId;

        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::QueryResponse response = reinterpret_cast<Message&>(rawMessage.mdata).queryResponse;
        return response;
    }

    QueryResponse queryParamSensitivity(int jobId) {
        ipc::Message rawMessage{static_cast<long>(ipc::Direction::FROM_CLIENT_TO_SERVER), };
        async_ipc::Message& message = reinterpret_cast<Message&>(rawMessage.mdata);
        message.type = async_ipc::MessageType::QUERY;
        message.clientKey = clientKey;
        async_ipc::Query& query = message.query;
        query.clientKey = clientKey;
        query.jobId = jobId;

        if (localQueue->send(rawMessage)) {
            spdlog::error("Failed to send a message");
            throw std::runtime_error("Failed to send a message");
        }
        if (localQueue->receive(ipc::Direction::FROM_SERVER_TO_CLIENT, rawMessage)) {
            spdlog::error("Failed to receive a message");
            throw std::runtime_error("Failed to receive a message");
        }
        async_ipc::QueryResponse response = reinterpret_cast<Message&>(rawMessage.mdata).queryResponse;
        return response;
    }



/// misc
    std::shared_ptr<ipc::SharedMemory> getLocalBuffer() {
        return sharedBuffer;
    }

};

} // namespace async_ipc


#endif // IPC_CLIENT_ASYNC_HPP