#ifndef BLOCKINGQUEUE_HPP
#define BLOCKINGQUEUE_HPP

#include <thread>
#include <deque>
#include <chrono>
#include "misc/modular_dsa.hpp"

template <typename T>
class BlockingQueue {
private:
    std::deque<T> queue_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop = false;

public:
    BlockingQueue() = default;

    // void push(const T& item, volatile uint8_t* comp, size_t copySize) {
    //     {
    //         std::unique_lock<std::mutex> lock(mutex_);
    //         queue_.push(item);
    //         // if (comp) {
    //         //     DSA::wait(comp, copySize); // 100ms interval sleep
    //         // }
    //     }
    //     // cv_.notify_one();
        
    //     std::thread([this, comp, copySize]() {
    //         auto waitStart = std::chrono::high_resolution_clock::now();
    //         if (comp) {
    //             spdlog::debug("wait.., copySize={}", copySize);
    //             DSA::wait(comp, copySize); // 100ms interval sleep
    //         }
    //         auto waitEnd = std::chrono::high_resolution_clock::now();
    //         fprintf(stderr, "[result/server/memcpy] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(waitEnd - waitStart).count());
    //         cv_.notify_one();
    //     }).detach();
    // }

    // T waitAndPop() {
    //     std::unique_lock<std::mutex> lock(mutex_);
    //     cv_.wait(lock, [this]() {
    //         return !queue_.empty();
    //     });
    //     T item = queue_.front();
    //     queue_.pop();
    //     return item;
    // }

    void push(const T& item, volatile uint8_t* comp, size_t copySize) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            queue_.push_back(item);
        }
        cv_.notify_one();
    }

    T popAvailable() {
        // int delay = 10 * 1000; // 100ms
        // int delay_min = 1000; // 1ms
        while (true) {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                cv_.wait(lock, [this]() {
                    return !queue_.empty();
                });
                
                spdlog::debug("Inside BlockingQueue::popAvailable, number of elements in queue is : {}", queue_.size());
                int i=0;
                for (auto it = queue_.begin(); it != queue_.end(); ++it) {
                    T item = *it;
                    uintptr_t baseaddr = item->compRecBaseAddr;
                    uint64_t offset = item->compRecOffset;
                    dsa_completion_record* compRec = reinterpret_cast<dsa_completion_record*>(baseaddr + offset);
                    volatile uint8_t* comp = &compRec->status;
                    
                    spdlog::debug("Item {} has jobId : {} and dsa comp status: {}", i, item->jobId, static_cast<int>(*comp));

                    if (*comp != 0) {
                        queue_.erase(it);
                        return item;
                    }
                    i++;
                }
            }
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            // std::this_thread::sleep_for(std::chrono::microseconds(delay));
            // delay = (delay/2 < delay_min) ? delay_min : delay / 2;
        }
    }

};

#endif // BLOCKINGQUEUE_HPP