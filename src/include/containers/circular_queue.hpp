
#ifndef CIRCULAR_QUEUE_HPP
#define CIRCULAR_QUEUE_HPP

#include <vector>
#include <stdexcept>
// #include <mutex>

#include <thread> // sleep_for, sleep_until
#include <chrono> // chrono literals

#include "spdlog/spdlog.h"


template <typename T>
class CircularBuffer {
private:
    std::vector<std::shared_ptr<T>> buffer;
    size_t readPtr;
    size_t writePtr;
    size_t count;
    size_t capacity;
    // std::mutex mutex;

public:
    // explicit CircularBuffer(size_t size);
    explicit CircularBuffer(size_t size) : buffer(size), readPtr(0), writePtr(0), count(0), capacity(size) {}
    explicit CircularBuffer(size_t size, size_t sizeOfBuffer) : 
        buffer(size), readPtr(0), writePtr(0), count(0), capacity(size) {
        for (size_t i = 0; i < size; ++i) {
            buffer[i] = std::shared_ptr<T>(new T[sizeOfBuffer]);
        }
    }
    CircularBuffer(const CircularBuffer&) = delete;
    CircularBuffer& operator=(const CircularBuffer&) = delete;
    CircularBuffer(CircularBuffer&&) = delete;
    CircularBuffer& operator=(CircularBuffer&&) = delete;
    ~CircularBuffer() = default;

    void enqueue(const std::shared_ptr<T>& item) {
        // std::lock_guard<std::mutex> lock(mutex);
        if (isFull()) {
            throw std::overflow_error("Queue is full");
        }
        buffer[writePtr] = item;
        writePtr = (writePtr + 1) % capacity;
        ++count;
    }

    std::shared_ptr<T> dequeue() {
        // std::lock_guard<std::mutex> lock(mutex);
        if (isEmpty()) {
            throw std::underflow_error("Queue is empty");
        }
        std::shared_ptr<T> item = buffer[readPtr];
        readPtr = (readPtr + 1) % capacity;
        --count;
        return item;
    }

    std::shared_ptr<T> getWritePtr() {
        while (isFull()) {
            spdlog::info("Queue is full, waiting for {} seconds", 0.1);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return buffer[writePtr];
    }

    std::shared_ptr<T> getReadPtr() const {
        // std::lock_guard<std::mutex> lock(mutex);
        while (isEmpty()) {
            spdlog::info("Queue is empty, waiting for {} seconds", 0.1);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return buffer[readPtr];
    }

    void incrementReadPtr() {
        readPtr = (readPtr + 1) % capacity;
        --count;
    }

    void incrementWritePtr() {
        writePtr = (writePtr + 1) % capacity;
        ++count;
    }

    inline bool isEmpty() const {
        return count == 0;
    }

    inline bool isFull() const {
        return count == capacity;
    }

    inline size_t size() const {
        return count;
    }

};

#endif // CIRCULAR_QUEUE_HPP