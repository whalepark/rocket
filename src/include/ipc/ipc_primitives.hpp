#ifndef IPC_PRIMITIVES_HPP
#define IPC_PRIMITIVES_HPP

#include <unistd.h> // for getpid
#include <sys/types.h> // for key_t
#include <sys/msg.h> // for message queue
#include <sys/ipc.h> // for IPC_CREAT, IPC_RMID
#include <sys/shm.h> // for shared memory
#include <sys/mman.h> // for mlock
#include <errno.h> // for errno

#include "spdlog/spdlog.h"
#include "ipc/async_ipc_message.hpp"

namespace ipc {

enum class Direction : long {
    FROM_CLIENT_TO_SERVER = 1,
    FROM_SERVER_TO_CLIENT = 2,
};

constexpr size_t MESSAGE_SIZE = sizeof(async_ipc::Message);
struct Message {
    long mtype;  // message type: Direction
    char mdata[MESSAGE_SIZE]; // message data
};

class MessageQueue {
private:
    int queueId;
    key_t key;
    bool attached;
    bool owner;
public:
    explicit MessageQueue() {
        key = getpid();
        owner = false;
        attached = false;
    }
    explicit MessageQueue(key_t key) : key(key) {
        owner = false;
        attached = false;
    }
    ~MessageQueue() { 
        if (owner && attached) {
            remove();
        }
    }

    MessageQueue(const MessageQueue&) = delete;
    MessageQueue& operator=(const MessageQueue&) = delete;
    MessageQueue(MessageQueue&&) = delete;
    MessageQueue& operator=(MessageQueue&&) = delete;

    int create() {
        if (attached) {
            spdlog::error("Message queue is already attached");
            return -1;
        }

        constexpr int retryCount = 3;
        for (int i=0; i<retryCount; ++i) {
            queueId = msgget(key, IPC_CREAT | IPC_EXCL | 0666);
            if (queueId == -1) {
                if (errno == EEXIST) {
                    spdlog::warn("Message queue already exists. Retry..");
                    queueId = msgget(key, 0666);
                    int ret = msgctl(queueId, IPC_RMID, nullptr);
                    if (ret == -1) {
                        spdlog::error("msgctl ipc remove id");
                        return -1;
                    }
                } else {
                    spdlog::error("Failed to create message queue ({})", errno);
                    return -1;
                }
            }
            break;
        }
        // queueId = msgget(key, IPC_CREAT | IPC_EXCL | 0666);
        // if (queueId == -1) {
        //     spdlog::error("Failed to create message queue ({})", errno);
        //     return -1;
        // }
        attached = true;
        owner = true;
        return 0;
    }

    int attach() {
        if (attached) {
            spdlog::error("Message queue is already attached");
            return -1;
        }

        queueId = msgget(key, 0666);
        if (queueId == -1) {
            spdlog::error("Failed to attach message queue ({})", errno);
            return -1;
        }
        attached = true;
        return 0;
    }

    int detach() {
        if (!attached) {
            spdlog::error("Message queue is not attached");
            return -1;
        }
        key = -1;
        owner = false;
        attached = false;
        return 0;
    }

    int remove() {
        if (!attached) {
            spdlog::error("Message queue is not attached");
            return -1;
        }
        if (!owner) {
            spdlog::error("Message queue is not owned by this process");
            return -1;
        }

        if (msgctl(queueId, IPC_RMID, nullptr) == -1) {
            spdlog::error("Failed to remove message queue ({})", errno);
            return -1;
        }
        attached = false;
        return 0;
    }

    int
    send(const Message & message) {
        if (!attached) {
            spdlog::error("Message queue is not attached");
            return -1;
        }

        if (msgsnd(queueId, \
                   &message, \
                   sizeof(message.mdata), \
                   0) == -1) {
            spdlog::error("Failed to send message ({})", errno);
            return -1;
        }
        return 0;
    }

    int
    receive(Direction direction,
            Message & message,
            bool wait = true) { // block/unblock
        if (!attached) {
            spdlog::error("Message queue is not attached");
            return -1;
        }

        if (msgrcv(queueId, \
                   &message, \
                   sizeof(message.mdata), \
                   static_cast<long>(direction),
                   wait ? 0 : IPC_NOWAIT) == -1) {

            // spdlog::debug("wait={}, msgflg={}", wait, wait?0:IPC_NOWAIT);
            if (!wait && errno == ENOMSG) {
                // spdlog::debug("no message that we're waiting..");
                return -1;
            } else {
                spdlog::error("Failed to receive message: {} ({})", strerror(errno), errno);
                throw std::runtime_error("Failed to receive message.");
            }
        }

        return 0;
    }

    int getQueueId() const { return queueId; }
    key_t getKey() const { return key; }
};

class SharedMemory {
private:
    void* buffer;
    int shmId;
    key_t key;
    size_t size;
    bool attached;
    bool pinned;
    bool owner;


public:
    explicit SharedMemory(key_t key, size_t size) : key(key), size(size) {
        buffer = nullptr;
        shmId = -1;
        attached = false;
        pinned = false;
    }
    
    ~SharedMemory() { 
        if (pinned) {
            unpin();
        }
        if (attached) {
            if (owner) {
                remove();
            } else {
                detach();
            }
        }
    }

    SharedMemory(const SharedMemory&) = delete;
    SharedMemory& operator=(const SharedMemory&) = delete;
    SharedMemory(SharedMemory&&) = delete;
    SharedMemory& operator=(SharedMemory&&) = delete;

    int pin() {
        if (mlock(buffer, size) == -1) {
            spdlog::error("Failed to pin shared memory ({})", errno);
            return -1;
        }
        pinned = true;
        return 0;
    }

    int unpin() {
        if (munlock(buffer, size) == -1) {
            spdlog::error("Failed to unpin shared memory ({})", errno);
            return -1;
        }
        pinned = false;
        return 0;
    }

    int create() {
        if (attached) {
            spdlog::error("Shared memory is already attached");
            return -1;
        }
        shmId = shmget(key, size, IPC_CREAT | 0666);
        if (shmId == -1) {
            spdlog::error("Failed to create shared memory ({})", errno);
            return -1;
        }
        buffer = shmat(shmId, nullptr, 0);
        if (buffer == (void*)-1) {
            spdlog::error("Failed to attach shared memory ({})", errno);
            return -1;
        }
        attached = true;
        owner = true;
        return 0;
    }

    int attach() {
        if (attached) {
            spdlog::error("Shared memory is already attached");
            return -1;
        }
        shmId = shmget(key, size, 0666);
        if (shmId == -1) {
            spdlog::error("Failed to attach shared memory ({})", errno);
            return -1;
        }
        buffer = shmat(shmId, nullptr, 0);
        if (buffer == (void*)-1) {
            spdlog::error("Failed to attach shared memory ({})", errno);
            return -1;
        }
        attached = true;
        return 0;
    }

    int detach() {
        if (!attached) {
            spdlog::error("Detach failed: Shared memory is not attached");
            return -1;
        }
        if (shmdt(buffer) == -1) {
            spdlog::error("Failed to detach shared memory ({})", errno);
            return -1;
        }
        attached = false;
        return 0;
    }

    int remove() {
        if (!attached) {
            spdlog::error("Remove failed: Shared memory is not attached");
            return -1;
        }
        if (shmctl(shmId, IPC_RMID, nullptr) == -1) {
            spdlog::error("Failed to remove shared memory ({})", errno);
            return -1;
        }
        attached = false;
        return 0;
    }

    void* getBuffer() {
        return buffer;
    }

    int getShmId() const {  return shmId; }
    key_t getKey() const { return key; }
    size_t getSize() const { return size;  }


};

} // namespace ipc

#endif  // IPC_PRIMITIVES_HPP