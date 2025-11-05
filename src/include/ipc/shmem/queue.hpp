#ifndef IPC_SHMEM_QUEUE_HPP
#define IPC_SHMEM_QUEUE_HPP

#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/shm.h>
#include <cerrno>
#include <sys/mman.h>

#include "ipc/shmem/message.hpp"
#include "spdlog/spdlog.h"
#include "misc/dsa.hpp"
#include "ipc/rocket_selftune.hpp"

namespace shmem {

struct AsyncCopy;

// @ Todo: thread safety --> std::mutex
class Queue {
public:
    enum class Role {
        NONE,
        SERVER,
        CLIENT
    };
    Queue(key_t key, bool owner, bool memorySegment, bool memoryPinned = false, size_t numSizes = 0, size_t sizes[] = nullptr) : key(key), owner(owner), memorySegment(memorySegment) {
        uint32_t flag = 0666;
        size_t shmSize = 0;
        if (owner) {
            flag = 0666 | IPC_CREAT | IPC_EXCL;
        }
        if (memorySegment) {
            if (numSizes == 0 && sizes == nullptr) {
                shmSize = Constants::MAX_NUM_OF_DATA * Constants::MAX_SIZE_OF_DATA + 10 * Constants::MAX_NUM_OF_DATA;
                segNum = Constants::MAX_NUM_OF_DATA;
            } else {
                for (size_t i = 0; i < numSizes; ++i) {
                    shmSize += (sizes[i] + 10);
                }
                segNum = numSizes;
            }
            if ((shmemID = shmget(key, shmSize, flag)) == -1) {
                spdlog::error("shmget");
                perror("shmget");
                spdlog::info("shmSize: {}", shmSize);
                throw std::runtime_error("shmget failed");
            }
            if ((shmemBuffer[0] = shmat(shmemID, nullptr, 0)) == (void *) -1) {
                spdlog::error("shmat");
                perror("shmat");
                throw std::runtime_error("shmat failed");
            }
            if (memoryPinned) {
                spdlog::info("Memory pinned");
                if (mlock(shmemBuffer[0], shmSize) == -1) {
                    spdlog::error("mlock");
                    perror("mlock");
                    throw std::runtime_error("mlock failed");
                }
            } else {
                spdlog::info("Memory not pinned");
            }
            for (int i=1; i<segNum; ++i) {
                if (numSizes == 0 && sizes == nullptr) {
                    shmemBuffer[i] = (char *) shmemBuffer[i-1] + Constants::MAX_SIZE_OF_DATA + 10;
                    memset(shmemBuffer[i], 0, Constants::MAX_SIZE_OF_DATA);
                } else {
                    shmemBuffer[i] = (char *) shmemBuffer[i-1] + sizes[i-1] + 10;
                    memset(shmemBuffer[i], 0, sizes[i-1]);
                }
            }
        }

        char * envSelfTuning = std::getenv("ROCKET_SELF_TUNING");
        if (envSelfTuning != nullptr && std::strcmp(envSelfTuning, "on") == 0) {
            selfTuningEnabled = true;
            spdlog::info("ROCKET_SELF_TUNING is enabled");
        } else { 
            char * envCacheInjection = std::getenv("DSA_CACHE_INJECTION");
            if (envCacheInjection != nullptr && std::strcmp(envCacheInjection, "on") == 0) {
                spdlog::info("Cache injection enabled");
                cacheInjection = true;
            } else {
                spdlog::info("Cache injection disabled");
                fprintf(stderr, "Cache injection disabled: %s\n", envCacheInjection);
            }
        }

        const int retryCount = 3;
        for (int i = 0; i < retryCount; ++i) {
            queueID = msgget(key, flag);
            if (queueID == -1) {
                if (owner && errno == EEXIST) {
                    queueID = msgget(key, 0666);
                    int ret = msgctl(queueID, IPC_RMID, NULL);
                    if (ret == -1) {
                        spdlog::error("msgctl ipc remove id");
                        perror("msgctl");
                        throw std::runtime_error("msgctl failed");
                    }
                } else {
                    spdlog::error("msgget");
                    perror("msgget");
                    throw std::runtime_error("msgget failed, errno: " + std::to_string(errno));
                }
            } else {
                break;
            }
        }

        spdlog::info("Queue created, key: 0x{:X}, queueID: 0x{:X}", key, queueID);
        if (std::getenv("IPC_DSA") != nullptr && \
            std::strcmp(std::getenv("IPC_DSA"), "on") == 0 && \
            !dsa.isInitialized()) {
            dsa.init();
            spdlog::info("IPC_DSA is enabled");
            spdlog::info("DSA GENCAP: {:#X}", dsa.getGenCap());
        } else {
            spdlog::info("IPC_DSA enabling skipped");
        }
        // throw std::runtime_error("for debugging purpose");
    }

    ~Queue() noexcept {
        if (!isRemoved) {
            remove();
        }
        // if (dsa.isInitialized() && owner) {
        //     dsa.cleanUp();
        // }
    }

    Queue(const Queue& other) = delete;
    Queue(Queue&& other) = delete;
    Queue& operator=(const Queue& other) = delete;
    Queue& operator=(Queue&& other) = delete;

    int write(const Message& message) {
        if (message.hasData()) {
            sendData_(message);
            // spdlog::debug("message has data done");
        }
        if (msgsnd(queueID, &message, sizeof(message) - sizeof(long), 0) == -1) {
            spdlog::error("msgsnd: {}", strerror(errno));
            spdlog::error("msqid: {}, msgsz: {}, msgflg: {}", queueID, sizeof(message) - sizeof(long), 0);
            perror("msgsnd");
            throw std::runtime_error("msgsnd failed");
        }
        spdlog::info("Message sent, queueId: 0x{:X}, key: 0x{:X}, type: 0x{:X}, header.key: 0x{:X}", queueID, key, message.type, message.header.key);
        return 0;
    }

    std::shared_ptr<AsyncCopy> writeAsync(const Message& message) {
        std::shared_ptr<AsyncCopy> asyncCopy = nullptr;
        if (message.hasData()) {
            asyncCopy = sendDataAsync_(message);
            if (dsa.getWaitMethod() == UMWAIT) {
                if (asyncCopy->wq) {
                    size_t sumSizes = 0;
                    for (size_t i = 0; i < message.header.numOfData; ++i) {
                        sumSizes += message.header.sizes[i];
                    }
                    while (*(asyncCopy->completeStatus) == 0) {
                        dsa.umwait(asyncCopy->completeStatus);
                    }
                }
            } else if (dsa.getWaitMethod() == OPTIMAL) {
                if (asyncCopy->wq) {
                    size_t dataSize = 0;
                    for (int i = 0; i < message.header.numOfData; ++i) {
                        dataSize += message.header.sizes[i];
                    }
                    if (dataSize < 30 * 1024 * 1024) {
                        static uint64_t intitialPlateau = 1060 * 0.95;
                        usleep(intitialPlateau);
                    } else {
                        uint64_t delay = 73.61 + 33.38 * (dataSize / 1024 / 1024) * 0.95;
                        usleep(delay);
                    }
                    while (*(asyncCopy->completeStatus) == 0) {
                        dsa.umwait(asyncCopy->completeStatus);
                    }
                }
            } else {
                if (asyncCopy->wq) {
                    while (*(asyncCopy->completeStatus) == 0) {
                        // sched_yield();
                        size_t sumSizes = 0;
                        for (size_t i = 0; i < message.header.numOfData; ++i) {
                            sumSizes += message.header.sizes[i];
                        }
                        usleep(sumSizes / 150);
                    }
                }
            }
        }
        if (msgsnd(queueID, &message, sizeof(message) - sizeof(long), 0) == -1) {
            spdlog::error("msgsnd: {}", strerror(errno));
            spdlog::error("msqid: {}, msgsz: {}, msgflg: {}", queueID, sizeof(message) - sizeof(long), 0);
            perror("msgsnd");
            throw std::runtime_error("msgsnd failed");
        }
        spdlog::info("Message sent, queueId: 0x{:X}, key: 0x{:X}, type: 0x{:X}, header.key: 0x{:X}", queueID, key, message.type, message.header.key);
        return asyncCopy;
    }

    std::shared_ptr<Message> read(bool blocking) {
        return read(0, blocking);
    }

    std::shared_ptr<Message> read(long type, bool blocking) {
        int flag = 0;

        if (type) {
            spdlog::debug("sent_type: 0x{:X}", type);
            type = type | 0x40000000;
        }
        if (!blocking) {
            flag = IPC_NOWAIT;
        }
        
        std::shared_ptr<Message> message = std::make_shared<Message>(type, key);
        uintptr_t message_ptr = reinterpret_cast<uintptr_t>(message.get());
        auto logger = spdlog::default_logger();
        logger->flush_on(spdlog::level::info);
        if (msgrcv(queueID, message.get(), sizeof(Message) - sizeof(long), type, flag) == -1) {
            if (errno == ENOMSG) {
                spdlog::trace("msgrcv: no message received, queueID=0x{:X}", queueID);
                return nullptr;
            } else {
                spdlog::warn("msgrcv: {} (queueID=0x{:X}, type=0x{:X})", strerror(errno), queueID, type);
                return nullptr;
            }
        } else if (role == shmem::Queue::Role::SERVER && ((message->type & 0x40000000) >> 30)) {
            if (msgsnd(queueID, message.get(), sizeof(Message) - sizeof(long), 0) == -1) {
                spdlog::error("msgsnd: {}", strerror(errno));
                spdlog::error("msqid: {}, msgsz: {}, msgflg: {}", queueID, sizeof(Message) - sizeof(long), 0);
                perror("msgsnd");
                throw std::runtime_error("msgsnd failed");
            }
            return nullptr;
        }
        if (message->hasData()) {
            // spdlog::debug("message has data");
            receiveData_(message);
        }
        spdlog::info("Message received, queueID: 0x{:X}, key: 0x{:X}, type: 0x{:X}, header.key: 0x{:X}", queueID, key, message->type, message->header.key);
        return message;
    }

    std::shared_ptr<Message> readAsync(long type) {
        if (type) {
            spdlog::debug("sent_type: 0x{:X}", type);
            type = type | 0x40000000;
        }
        
        std::shared_ptr<Message> message = std::make_shared<Message>(type, key);
        while (msgrcv(queueID, message.get(), sizeof(Message) - sizeof(long), type, IPC_NOWAIT) == -1) {
            if (errno == ENOMSG) {
                // sched_yield();
                usleep(1000);
                continue;
            } else {
                spdlog::warn("msgrcv: {} (queueID=0x{:X}, type=0x{:X})", strerror(errno), queueID, type);
                return nullptr;
            }
        }
        spdlog::info("Message received, queueID: 0x{:X}, key: 0x{:X}, type: 0x{:X}, header.key: 0x{:X}", queueID, key, message->type, message->header.key);
        if (message->hasData()) {
            // spdlog::debug("message has data");
            receiveData_(message);
        }
        return message;
    }

    void remove() {
        if (owner) {
            if (msgctl(queueID, IPC_RMID, nullptr) == -1) {
                spdlog::error("msgctl");
                perror("msgctl");
            }
            if (memorySegment) {
                if (memoryPinned) {
                    if (munlock(shmemBuffer[0], Constants::MAX_NUM_OF_DATA * Constants::MAX_SIZE_OF_DATA) == -1) {
                        spdlog::error("munlock");
                        perror("munlock");
                    }
                }
                if (shmdt(shmemBuffer[0]) == -1) {
                    spdlog::error("shmdt");
                    perror("shmdt");
                }
                if (shmctl(shmemID, IPC_RMID, nullptr) == -1) {
                    spdlog::error("shmctl");
                    perror("shmctl");
                }
            }
        }
        isRemoved = true;
    }

    void setRole(shmem::Queue::Role role) {
        this->role = role;
    }

    std::string getInfo() {
        return std::string("(") + std::to_string(owner) + std::string(", ") + std::to_string(memorySegment) + std::string(", ") + std::to_string(isRemoved) \
            + std::string(") key: 0x") + intToHex_(key) + std::string(", queueID: ") + intToHex_(queueID) \
            + std::string(", shmemID: ") + intToHex_(shmemID);
    }

private:
    key_t key;
    bool owner;
    shmem::Queue::Role role = shmem::Queue::Role::CLIENT;
    bool memorySegment;
    bool isRemoved = false;
    bool selfTuningEnabled = false;
    bool cacheInjection = false; // this value is meaningless if selfTuningEnabled is true
    bool memoryPinned;
    int queueID;
    int shmemID;
    void * shmemBuffer[Constants::MAX_NUM_OF_DATA];
    DSA& dsa = DSA::getInstance();
    uint32_t segNum;

    void sendData_(const Message& message) {
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        spdlog::debug("Started sendData_ routine, num of data is {}", message.header.numOfData);
        for (int i=0; i<message.header.numOfData; ++i) {
            spdlog::debug("For i, sizes is :{}",message.header.sizes[i]);
                
            if (!message.header.sizes[i])
                continue;

            if (selfTuningEnabled) {
                // size, 
                config = rocketTuningEngine.getConfig(message.header.sizes[i],
                                                      
            } else {
                if (dsa.isInitialized() && message.header.sizes[i] >= 6 * 1024) {
                    auto trueStart = std::chrono::steady_clock::now();
                    dsa.memcpy(shmemBuffer[i], message.data[i], message.header.sizes[i]);
                    auto trueEnd = std::chrono::steady_clock::now();
                    fprintf(stderr, "[results/%s/true_memcpy] %ld sync, size=%ld\n", role == shmem::Queue::Role::SERVER ? "server" : "client",
                        std::chrono::duration_cast<std::chrono::microseconds>(trueEnd - trueStart).count(), message.header.sizes[i]);
                } else {
                    spdlog::debug("Before memcpy for i: {}", i);
                    memcpy(shmemBuffer[i], message.data[i], message.header.sizes[i]);
                    spdlog::debug("After memcpy for i: {}", i);
                }
            }
        }
        std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
        std::string rolename = role == shmem::Queue::Role::SERVER ? "server" : "client";
        fprintf(stderr, "[results/%s/memcpy] %ld sync, size=%ld\n", rolename.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(end - start).count(), message.header.sizes[0]);
    }

    std::shared_ptr<AsyncCopy> sendDataAsync_(const Message& message) {
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        std::shared_ptr<AsyncCopy> asyncCopy = std::make_shared<AsyncCopy>(nullptr, 0, 0, 0, nullptr);
        for (int i=0; i<message.header.numOfData; ++i) {
            if (!message.header.sizes[i])
                continue;
            if (dsa.isInitialized() && message.header.sizes[i] >= 6 * 1024) {
                // spdlog::info("misun sendDataAsync_ DSA size={}", message.header.sizes[i]);
                dsa.memcpyAsync(shmemBuffer[i], message.data[i], message.header.sizes[i],
                                &asyncCopy->wq, &asyncCopy->copyDescriptor, &asyncCopy->completeStatus);
            } else {
                // spdlog::info("misun sendDataAsync_ CPU size={}", message.header.sizes[i]);
                memcpy(shmemBuffer[i], message.data[i], message.header.sizes[i]);
            }
        }
        std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
        std::string rolename = role == shmem::Queue::Role::SERVER ? "server" : "client";
        fprintf(stderr, "[results/%s/memcpy] %ld async, size=%ld\n", rolename.c_str(), std::chrono::duration_cast<std::chrono::microseconds>(end - start).count(), message.header.sizes[0]);
        return asyncCopy;
    }

    void receiveData_(std::shared_ptr<shmem::Message> message) {
        // std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        // // for data allocation
        // for (int i=0; i<message->header.numOfData; ++i) {
        //     message->dataAllocated = true;
        //     message->data[i] = malloc(message->header.sizes[i] + 1);
        // }
        // for (int i=0; i<message->header.numOfData; ++i) {
        //     if (dsa.isInitialized() && message->header.sizes[i] >= 6 * 1024) {
        //         dsa.memcpy(message->data[i], shmemBuffer[i], message->header.sizes[i]);
        //     } else {
        //         memcpy(message->data[i], shmemBuffer[i], message->header.sizes[i]);
        //     }
        //     char * data_ptr = static_cast<char*>(message->data[i]);
        //     data_ptr[message->header.sizes[i]] = '\0';
        //     // spdlog::debug("data_ptr: {}", data_ptr);
        //     // spdlog::debug("header.sizes[i]: {}", message->header.sizes[i]);
        // }

        // for pointer assignment
        for (int i=0; i<message->header.numOfData; i++) {
            message->dataAllocated = false;
            if (message->header.sizes[i] == 0) {
                continue;
            }
            message->data[i] = shmemBuffer[i];
            char * data_ptr = static_cast<char*>(message->data[i]);
            data_ptr[message->header.sizes[i]] = '\0';
        }
        // std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
    }

    std::string intToHex_(int value) {
        char buffer[10]; // Buffer for hexadecimal string representation
        sprintf(buffer, "%x", value); 
        return std::string(buffer);
    }
};  // class Queue


}  // namespace shmem

#endif  // IPC_SHMEM_QUEUE_HPP