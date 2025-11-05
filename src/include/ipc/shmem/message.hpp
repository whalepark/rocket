#ifndef MESSAGE_HPP
#define MESSAGE_HPP

#include <cstdlib>
#include <cstdint>
#include <memory>
#include <string>
#include <any>
#include "spdlog/spdlog.h"
#include "ipc/shmem/async_copy.hpp"

namespace shmem {

struct Constants {
    static const size_t MAX_NUM_OF_DATA = 2;
    static const size_t MAX_SIZE_OF_DATA = 200 * 1024 * 1024 + 16;
};

enum class MessageType : long {
    CONNECT     = 0x00000001,
    DISCONNECT,

    NOP         = 0x00001000,  
    ECHO,
    CONFIGURE,
    REQUEST_FRAME,
    REQUEST_FRAME_N,
    REQUEST_FRAME_GAUSSIAN,
    REQUEST_FRAME_GAUSSIAN_N,
    REQUEST_SERVICE_GAUSSIAN,
    REQUEST_MATMUL,
    REQUEST_MATMUL_ASYNC,

    REQUEST_VISION_TRANSFORMER,
    REQUEST_MOBILENETV2,

    REQUEST_XGBOOST_PREDICTION,

    REQUEST_PAGERANK,
    REQUEST_MILVUSMOBILENETV2,

    REQUEST_MOBILENETV2INT8,

    PARAM_SENSITIVITY,

    DUMMY       = 0x0000FFFF
};

enum class ReturnCode : uint32_t {
    OK          = 0,
    ERROR       = 1,
};

struct Message {
    long type;
    struct Header {
        key_t key;
        uint32_t numOfData;
        bool isSynchronous = true;
        bool isWait = false;
        bool hasData;
        bool cacheTest = false;
        int32_t connectionId;
        size_t sizes[Constants::MAX_NUM_OF_DATA] = {0,};
        uint32_t row, col;
    } header;
    struct Status {
        int32_t returnCode = 0;
        int32_t errorNo = 0;
    } status;
    std::shared_ptr<AsyncCopy> asyncCopy;

    void* data[Constants::MAX_NUM_OF_DATA] = {0,};
    bool dataAllocated = false;

    // used only for connection
    Message(long type, key_t key, size_t numSizes = 0, size_t sizes[] = nullptr) {
        header.numOfData = numSizes;
        if (numSizes > 0) {
            for (size_t i = 0; i < numSizes; ++i) {
                header.sizes[i] = sizes[i];
            }
        }
        header.key = key;
        header.hasData = false;
        status.returnCode = 0;
        status.errorNo = 0;
        this->type = type;
    }

    // used only for response
    Message(const Message &request, std::shared_ptr<AsyncCopy> task = nullptr) {
        type = request.type | 0x40000000;
        header.key = request.header.key;
        header.numOfData = 0;
        header.hasData = false;
        header.row = request.header.row;
        header.col = request.header.col;
        status.returnCode = static_cast<int32_t>(ReturnCode::OK);
        status.errorNo = 0;

        header.isSynchronous = request.header.isSynchronous;
        

        if (task) {
            header.isWait = true;
            asyncCopy = task;
        }
    }

    Message(long type, key_t key, size_t numOfData, size_t sizes[], void* data[], bool sync = true) : type(type) {
        header.numOfData = numOfData;
        header.key = key;
        header.isSynchronous = sync;
        if (numOfData > 0) {
            header.hasData = true;
            for (size_t i = 0; i < numOfData; ++i) {
                header.sizes[i] = sizes[i];
                this->data[i] = data[i];
            }
        }
    }

    ~Message() {
        deAllocate();
    }

    bool hasData() const {
        return header.hasData;
    }

    bool isSync() const {
        return header.isSynchronous;
    }

    bool isWait() const {
        return header.isWait;
    }

    void dataAllocate(void *data, size_t size) {
        dataAllocated = false;
        header.numOfData = 1;
        header.sizes[0] = size;
        this->data[0] = data;
        header.hasData = true;
    }

    void deAllocate() {
        for (uint32_t i = 0; i < header.numOfData; ++i) {
            // spdlog::info("Deallocating data[{}]={}", i, data[i]);
            if (data[i] && dataAllocated)
                free(data[i]); // malloc in Queue::receiveData_
                data[i] = nullptr;
        }
    }

    void putConfig(std::unordered_map<std::string, std::any>& configs) {
        spdlog::trace("putConfig");
        std::string serializedConfigs;
        for (auto& config : configs) {
            serializedConfigs += config.first + "=";
            if (config.second.type() == typeid(int)) {
                serializedConfigs += std::to_string(std::any_cast<int>(config.second));
            } else if (config.second.type() == typeid(double)) {
                serializedConfigs += std::to_string(std::any_cast<double>(config.second));
            } else if (config.second.type() == typeid(float)) {
                serializedConfigs += std::to_string(std::any_cast<float>(config.second));
            } else if (config.second.type() == typeid(std::string)) {
                serializedConfigs += std::any_cast<std::string>(config.second);
            } else {
                // Handle unsupported type or throw an exception
                spdlog::warn("Unknown type for config: {}", config.first);
                serializedConfigs += config.first + "(unknown)";
                continue;
            }
            serializedConfigs += ":";
        }
        if (!serializedConfigs.empty()) {
            serializedConfigs.pop_back();
        }
        header.numOfData = 1;
        header.sizes[0] = serializedConfigs.size();
        data[0] = malloc(header.sizes[0]);
        dataAllocated = true;
        memcpy(data[0], serializedConfigs.data(), header.sizes[0]);
    };

    void putRequestedFrame(const std::vector<uint8_t>& frame) {
        spdlog::trace("putRequestedFrame");
        header.numOfData = 1;
        header.sizes[0] = frame.size();
        data[0] = malloc(header.sizes[0]);
        dataAllocated = true;
        memcpy(data[0], frame.data(), header.sizes[0]);
    }

    void putRequestedFrames(const std::vector<std::vector<uint8_t>>& frames) {
        spdlog::trace("putRequestedFrames");
        header.numOfData = frames.size();
        for (uint32_t i = 0; i < frames.size(); ++i) {
            header.sizes[i] = frames[i].size();
            data[i] = malloc(header.sizes[i]);
            dataAllocated = true;
            memcpy(data[i], frames[i].data(), header.sizes[i]);
        }
    }

    void putMatmulResult(std::shared_ptr<int[]> c, size_t size) {
        spdlog::trace("putMatmulResult");
        header.numOfData = 1;

        header.sizes[0] = size * size * sizeof(int);
        data[0] = c.get();
        dataAllocated = false;
    }
};

}  // namespace shmem

#endif // MESSAGE_HPP