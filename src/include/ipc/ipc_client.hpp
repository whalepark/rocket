#ifndef IPC_CLIENT_HPP
#define IPC_CLIENT_HPP

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <any>
#include <cstdlib>
#include <random>

#include <sys/mman.h>

#include "ipc/shmem_client.hpp"
#include "spdlog/spdlog.h"
#include "ipc/shmem/message.hpp"
#include "misc/utils.hpp"
#include "proto/somekindaservice.grpc.pb.h"
#include "ipc/configs.hpp"
#include "ipc/shmem/async_copy.hpp"


// namespace shmem {
//     class Client;
// }

class IPCReturn {
public:
    IPCReturn() = default;
    IPCReturn(int32_t returnCode, const std::string& results) : returnCode(returnCode) {
        // spdlog::debug("IPCReturn(int32_t returnCode, const std::string& results)");
        size_t pos = 0;
        std::string token;
        std::string resultsStr = results;
        while ((pos = resultsStr.find(":")) != std::string::npos) {
            token = resultsStr.substr(0, pos);
            size_t pos2 = token.find("=");
            std::string key = token.substr(0, pos2);
            std::string value = token.substr(pos2+1);
            if (key != "key" && misun::Utils::isDigit(value)) {
                this->results[key] = std::stoi(value);
            } else {
                this->results[key] = value;
            }
            resultsStr.erase(0, pos + 1);
        }
    }

    IPCReturn(int32_t returnCode, 
              const std::string& results,
              const std::string& data) : returnCode(returnCode) {
        // spdlog::debug("IPCReturn(int32_t returnCode, const std::string& results, const std::string& data)");
        size_t pos = 0;
        std::string token;
        std::string resultsStr = results;
        while ((pos = resultsStr.find(":")) != std::string::npos) {
            token = resultsStr.substr(0, pos);
            size_t pos2 = token.find("=");
            std::string key = token.substr(0, pos2);
            std::string value = token.substr(pos2+1);
            if (key != "key" && misun::Utils::isDigit(value)) {
                this->results[key] = std::stoi(value);
            } else {
                this->results[key] = value;
            }
            resultsStr.erase(0, pos + 1);
        }
        // this->data.insert(this->data.end(), data.begin(), data.end());
        this->data[0] = malloc(data.size());
        this->dataSize[0] = data.size();
        memcpy(this->data, data.c_str(), data.size());
        dataAllocated = true;
    }

    IPCReturn(const std::shared_ptr<shmem::Message>& message, bool isString = false) {
        // spdlog::debug("IPCReturn(const std::shared_ptr<shmem::Message>& message, bool isString = false)");
        this->returnCode = message->status.returnCode;
        if (message->status.returnCode != 0) {
            this->results["errorNo"] = std::to_string(message->status.errorNo);
        }

        if (message->isWait()) {
            asyncCopy = message->asyncCopy;
            async = true;
        }
        
        if (isString && message->header.numOfData > 0) {
            if (message->header.numOfData > 1) {
                spdlog::warn("Too many data fields in the message. Only the first one will be used. numOfData: {}", message->header.numOfData);
            }
            size_t pos = 0;
            std::string token;
            std::string_view resultsStr(static_cast<const char*>(message->data[0]));

            while ((pos = resultsStr.find(":")) != std::string::npos) {
                token = resultsStr.substr(0, pos);
                size_t pos2 = token.find("=");
                std::string key = token.substr(0, pos2);
                std::string value = token.substr(pos2+1);

                if (key != "key" && misun::Utils::isDigit(value)) {
                    this->results[key] = std::stoi(value);
                    spdlog::debug("[isDigit=true] key: {}, value: {}", key, std::stoi(value));
                } else {
                    this->results[key] = value;
                    spdlog::debug("[isDigit=false] key: {}, value: {}", key, value);
                }

                resultsStr.remove_prefix(pos + 1);
            }
        } else if (!isString && (message->header.numOfData > 0)) {
            for (uint32_t i = 0; i < message->header.numOfData; i++) {
                // // dataPtr[i] = malloc(message->header.sizes[i]);
                // // memcpy(dataPtr[i], message->data[i], message->header.sizes[i]);
                // data.reserve(message->header.sizes[i]);
                // std::copy(static_cast<unsigned char*>(message->data[i]), \
                //           static_cast<unsigned char*>(message->data[i]) + message->header.sizes[i], \
                //           std::back_inserter(data));
                dataSize[i] = message->header.sizes[i];
                data[i] = message->data[i];
                dataAllocated = false;
            }
        }
    }
    ~IPCReturn() {
        if (dataAllocated) {
            for (uint32_t i = 0; i < shmem::Constants::MAX_NUM_OF_DATA; i++) {
                if (data[i]) {
                    free(data[i]);
                    data[i] = nullptr;
                }
            }
        }
    }

    IPCReturn(const IPCReturn& other) = delete;
    // IPCReturn(IPCReturn&& other) = delete;
    IPCReturn(IPCReturn&& other) {
        returnCode = other.returnCode;
        results = std::move(other.results);
        for (uint32_t i = 0; i < shmem::Constants::MAX_NUM_OF_DATA; i++) {
            data[i] = other.data[i];
            dataSize[i] = other.dataSize[i];
        }
        dataAllocated = other.dataAllocated;
        async = other.async;
        asyncCopy = other.asyncCopy;
    }

    IPCReturn& operator=(const IPCReturn& other) = delete;
    IPCReturn& operator=(IPCReturn&& other) {
        returnCode = other.returnCode;
        results = std::move(other.results);
        for (uint32_t i = 0; i < shmem::Constants::MAX_NUM_OF_DATA; i++) {
            data[i] = other.data[i];
            dataSize[i] = other.dataSize[i];
        }
        dataAllocated = other.dataAllocated;
        async = other.async;
        asyncCopy = other.asyncCopy;
        return *this;
    }

    void wait() {
        if (async) {
            // asyncCopy->wait();
            spdlog::warn("wait() is not implemented yet");
        }
    }

    // std::vector<uint8_t> getPayload() {
    void * getPayload(int index = 0) {
        // assuming that the first data field is the payload
        // return dataPtr[0];
        return data[index];
    }

    size_t getPayloadSize(int index = 0) {
        // assuming that the first data field is the payload
        // return data.size();
        return dataSize[index];
    }

    int32_t returnCode;
    std::unordered_map<std::string, std::any> results;
    // void* dataPtr[shmem::Constants::MAX_NUM_OF_DATA] = {0,};
    // std::vector<uint8_t> data;
    void * data[shmem::Constants::MAX_NUM_OF_DATA] = {nullptr,};
    size_t dataSize[shmem::Constants::MAX_NUM_OF_DATA] = {0,};
    bool dataAllocated = false;
    bool async = false;
    std::shared_ptr<shmem::AsyncCopy> asyncCopy;
};

class IPCClientBase {
public:
    IPCClientBase() = default;
    virtual ~IPCClientBase() noexcept = default;

    virtual std::string echo(const std::string& message) = 0;
    virtual std::string nop(const std::string& message) = 0;

    virtual IPCReturn configure(const ConfigsForServer& configs) = 0;
    virtual IPCReturn requestFrame(int32_t frameId, \
                                   int32_t prevFrameId, \
                                   const std::string& clipTitle) = 0;
    virtual IPCReturn requestFrameGaussian(int32_t frameId, \
                                           int32_t prevFrameId, \
                                           const std::string& clipTitle) = 0;
    virtual IPCReturn requestServiceGaussian(std::vector<uint8_t>& data) = 0;
    virtual IPCReturn requestMatmul(std::shared_ptr<int[]> a, \
                                    std::shared_ptr<int[]> b, \
                                    int size) = 0;
    virtual IPCReturn requestMatmulAsync(std::shared_ptr<int[]> a, \
                                         std::shared_ptr<int[]> b, \
                                         int size) = 0;
    virtual IPCReturn requestVisionTransformer(std::shared_ptr<float[]> inputTensor) = 0;
    virtual IPCReturn requestVisionTransformerAsync(std::shared_ptr<float[]> inputTensor) = 0;
    virtual IPCReturn requestMobileNetV2(std::shared_ptr<float[]> inputTensor) = 0;
    virtual IPCReturn requestMobileNetV2Async(std::shared_ptr<float[]> inputTensor) = 0;
    virtual IPCReturn requestXGBoostPrediction(std::shared_ptr<float[]> inputTensor) = 0;
    virtual IPCReturn requestPageRank(std::shared_ptr<int[]> inputTensor) = 0;
    virtual IPCReturn requestPageRankAsync(std::shared_ptr<int[]> inputTensor) = 0;
    virtual IPCReturn requestMilvusMobileNetV2(std::shared_ptr<float[]> inputTensor) = 0;
    virtual IPCReturn requestMilvusMobileNetV2Async(std::shared_ptr<float[]> inputTensor) = 0;
    virtual IPCReturn requestMobileNetV2Int8(std::shared_ptr<float[]> inputTensor) = 0;
    virtual IPCReturn requestMobileNetV2Int8Async(std::shared_ptr<float[]> inputTensor) = 0;

    virtual IPCReturn paramSensitivity(std::shared_ptr<int[]> input, size_t size, bool cacheTest) = 0;
    virtual IPCReturn paramSensitivityAsync(std::shared_ptr<int[]> input, size_t size, bool cacheTest) = 0;
};

class gRPCClient final : public IPCClientBase {
public:
    static const std::string defaultAddress;
    static gRPCClient * instance;
    int32_t connectionId = -1;


    gRPCClient(bool memoryPinned = false);
    ~gRPCClient() noexcept override;

    gRPCClient(const gRPCClient& other) = delete;
    gRPCClient(gRPCClient&& other) = delete;

    gRPCClient& operator=(const gRPCClient& other) = delete;
    gRPCClient& operator=(gRPCClient&& other) = delete;

    inline void gRPCProcedureCallInit_() {
        if (memoryPinned) {
            spdlog::info("Memory pinned");
            mlockall(MCL_FUTURE);
        }
    }

    inline void gRPCProcedureCallFin_() {
        if (memoryPinned) {
            munlockall();
        }
    }

    std::string echo(const std::string& message) override;
    std::string nop(const std::string& message) override;

    IPCReturn configure(const ConfigsForServer& configs) override;
    IPCReturn requestFrame(int32_t frameId, \
                           int32_t prevFrameId, \
                           const std::string& clipTitle) override;
    IPCReturn requestFrameGaussian(int32_t frameId, \
                                           int32_t prevFrameId, \
                                           const std::string& clipTitle) override;

    IPCReturn requestServiceGaussian(std::vector<uint8_t>& data) override;

    IPCReturn requestMatmul(std::shared_ptr<int[]> a, \
                            std::shared_ptr<int[]> b, \
                            int size) override;
    IPCReturn requestMatmulAsync(std::shared_ptr<int[]> a, \
                                 std::shared_ptr<int[]> b, \
                                 int size) override;

    IPCReturn requestVisionTransformer(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestVisionTransformerAsync(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestMobileNetV2(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestMobileNetV2Async(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestXGBoostPrediction(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestPageRank(std::shared_ptr<int[]> inputTensor) override;
    IPCReturn requestPageRankAsync(std::shared_ptr<int[]> inputTensor) override;
    IPCReturn requestMilvusMobileNetV2(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestMilvusMobileNetV2Async(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestMobileNetV2Int8(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestMobileNetV2Int8Async(std::shared_ptr<float[]> inputTensor) override;

    IPCReturn paramSensitivity(std::shared_ptr<int[]> input, size_t size, bool cacheTest) override;
    IPCReturn paramSensitivityAsync(std::shared_ptr<int[]> input, size_t size, bool cacheTest) override;

    static void sigtermHandler(int signum) {
        if (instance->stub_) {
            instance->stub_.reset();
        }
        std::exit(signum);
    }

    int32_t genKey() {
        std::random_device rd;
        std::mt19937 gen(rd());

        std::uniform_int_distribution<int32_t> dis(0, std::numeric_limits<int32_t>::max());

        return dis(gen);
    }

private:
    std::string serverAddress;
    std::unique_ptr<SomeKindaService::Stub> stub_;
    bool memoryPinned;
};

class ShmemIPCClient final : public IPCClientBase {
public:
    static const key_t defaultKey;
    static ShmemIPCClient * instance;

    ShmemIPCClient(bool memoryPinned = false);
    ShmemIPCClient(bool memoryPinned, size_t numSizes, size_t* sizes);
    ~ShmemIPCClient() noexcept override;

    ShmemIPCClient(const ShmemIPCClient& other) = delete;
    ShmemIPCClient(ShmemIPCClient&& other) = delete;

    ShmemIPCClient& operator=(const ShmemIPCClient& other) = delete;
    ShmemIPCClient& operator=(ShmemIPCClient&& other) = delete;

    std::string echo(const std::string& message) override;
    std::string nop(const std::string& message) override;
    IPCReturn configure(const ConfigsForServer& configs) override;
    IPCReturn requestFrame(int32_t frameId, \
                           int32_t prevFrameId, \
                           const std::string& clipTitle) override;
    IPCReturn requestFrameGaussian(int32_t frameId, \
                                           int32_t prevFrameId, \
                                           const std::string& clipTitle) override;

    IPCReturn requestServiceGaussian(std::vector<uint8_t>& data) override;

    IPCReturn requestMatmul(std::shared_ptr<int[]> a, \
                            std::shared_ptr<int[]> b, \
                            int size) override;
    IPCReturn requestMatmulAsync(std::shared_ptr<int[]> a, \
                                 std::shared_ptr<int[]> b, \
                                 int size) override;

    IPCReturn requestVisionTransformer(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestVisionTransformerAsync(std::shared_ptr<float[]> inputTensor) override;

    IPCReturn requestMobileNetV2(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestMobileNetV2Async(std::shared_ptr<float[]> inputTensor) override;

    IPCReturn requestXGBoostPrediction(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestMilvusMobileNetV2(std::shared_ptr<float[]> inputTensor) override;

    IPCReturn requestMilvusMobileNetV2Async(std::shared_ptr<float[]> inputTensor) override;

    IPCReturn requestPageRank(std::shared_ptr<int[]> inputTensor) override;
    IPCReturn requestPageRankAsync(std::shared_ptr<int[]> inputTensor) override;
    IPCReturn requestMobileNetV2Int8(std::shared_ptr<float[]> inputTensor) override;
    IPCReturn requestMobileNetV2Int8Async(std::shared_ptr<float[]> inputTensor) override;

    IPCReturn paramSensitivity(std::shared_ptr<int[]> input, size_t size, bool cacheTest) override;
    IPCReturn paramSensitivityAsync(std::shared_ptr<int[]> input, size_t size, bool cacheTest) override;

    static void sigtermHandler(int signum) {
        if (instance->client_) {
            //// instance->client_.reset();
        }
        std::exit(signum);
    }

private:
    key_t key;
    std::unique_ptr<shmem::Client> client_;
    bool memoryPinned;
};

std::unique_ptr<IPCClientBase> create_client_object(const std::string& IPCType, bool memoryPinned = false, size_t numSizes = 0, size_t* sizes = nullptr);

#endif // IPC_CLIENT_HPP
