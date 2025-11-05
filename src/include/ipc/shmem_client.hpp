#ifndef SHMEM_SERVER_HPP
#define SHMEM_SERVER_HPP

#include <string>
#include <vector>
#include <memory>
#include <cstdlib>
#include <sched.h>
#include <unistd.h>

#include "spdlog/spdlog.h"
#include "ipc/shmem/queue.hpp"
#include "ipc/shmem/message.hpp"
#include "ipc/shmem/async_copy.hpp"


namespace shmem {
class Client {
public:
    Client(key_t key, bool memoryPinned = false) : globalKey(key) {
        localKey = generateLocalKey_();
        globalQueue = std::make_unique<shmem::Queue>(globalKey, false, false, memoryPinned);
        globalQueue->setRole(shmem::Queue::Role::CLIENT);
        this->memoryPinned = memoryPinned;
        spdlog::info("Client connected");
    }
    ~Client() noexcept {
        localQueue->remove();
        globalQueue->remove();
    }

    Client(const Client& other) = delete;
    Client(Client&& other) = delete;
    Client& operator=(const Client& other) = delete;
    Client& operator=(Client&& other) = delete;

    std::shared_ptr<shmem::Message> ipc(shmem::Message & message) {
        spdlog::info("type: {:X}, sync: {}", message.type, message.isSync());
        message.header.key = localKey;
        if (message.isSync()) {
            localQueue->write(message);
            std::shared_ptr<shmem::Message> response = localQueue->read(message.type, true);
            return response;
        } else { // async
            // localQueue->writeAsync(message);
            localQueue->write(message);
            // std::shared_ptr<shmem::Message> response = localQueue->readAsync(message.type);
            std::shared_ptr<shmem::Message> response = localQueue->read(message.type, true);
            return response;
        }
    }

    int connect(key_t key) {
        // if (unshare(CLONE_NEWIPC) == -1) {
        //     spdlog::error("unshare");
        //     perror("unshare");
        //     throw std::runtime_error("unshare failed");
        // }
        spdlog::info("connect");
        localQueue = std::make_unique<shmem::Queue>(localKey, true, true, memoryPinned);
        localQueue->setRole(shmem::Queue::Role::CLIENT);

        Message message(static_cast<long>(MessageType::CONNECT), localKey);
        globalQueue->write(message);
        std::shared_ptr<Message> response = localQueue->read(true);
        if (response->status.returnCode != static_cast<int32_t>(ReturnCode::OK)) {
            spdlog::error("Failed to connect to server");
            return -1;
        }
        spdlog::info("Connected to server");
        return 0;
    }

    int connect(key_t key, size_t numSizes, size_t* sizes) {
        spdlog::info("connect");
        localQueue = std::make_unique<shmem::Queue>(localKey, true, true, memoryPinned, numSizes, sizes);
        localQueue->setRole(shmem::Queue::Role::CLIENT);

        Message message(static_cast<long>(MessageType::CONNECT), localKey, numSizes, sizes);
        globalQueue->write(message);
        std::shared_ptr<Message> response = localQueue->read(true);
        if (response->status.returnCode != static_cast<int32_t>(ReturnCode::OK)) {
            spdlog::error("Failed to connect to server");
            return -1;
        }
        spdlog::info("Connected to server");
        return 0;
    }

    void disconnect() {
        spdlog::info("disconnect");
        Message message(static_cast<long>(MessageType::DISCONNECT), localKey);
        localQueue->write(message);
        std::shared_ptr<Message> response = localQueue->read(message.type, true);
        if (response->status.returnCode != static_cast<int32_t>(ReturnCode::OK)) {
            spdlog::error("Failed to disconnect from server");
            throw std::runtime_error("Failed to disconnect from server");
        }
    }

private:
    key_t globalKey;
    key_t localKey;
    std::unique_ptr<shmem::Queue> globalQueue;
    std::unique_ptr<shmem::Queue> localQueue;

    bool memoryPinned;

    key_t generateLocalKey_() {
        return globalKey + getpid();
    }

};  // class Client


}  // namespace shmem

#endif  // SHMEM_SERVER_HPP