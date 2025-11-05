#ifndef THREADPOOL_HPP
#define THREADPOOL_HPP

#include <iostream>
#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>

#include "ipc/shmem/message.hpp"
#include "spdlog/spdlog.h"
#include "profile/profiler.hpp"

class ThreadPool {
public:
    ThreadPool(size_t threads) : numThreads(threads), stop(false) {

    }

    template<class F, class... Args>
    void enqueue(F&& f, Args&&... args) {
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            tasks.emplace(std::bind(std::forward<F>(f), std::forward<Args>(args)...));
        }
        condition.notify_one();
    }

    void run() {
        for(size_t i = 0; i < numThreads; ++i) {
            workers.emplace_back([this] {
                // profile::Profiler profiler("shmem", "server");
                // std::vector<profile::Counters>& counters = *profile::Profiler::getCounters();
                
                while(true) {
                    // profiler.init(counters);
                    std::function<void()> task;
                    {
                        std::unique_lock<std::mutex> lock(this->queueMutex);
                        this->condition.wait(lock, [this]{ return this->stop || !this->tasks.empty(); });
                        if(this->stop && this->tasks.empty()) return;
                        task = std::move(this->tasks.front());
                        this->tasks.pop();
                    }
                    // profiler.record();
                    task();
                    // profiler.pause();
                    // profiler.finish();
                    // profiler.print();
                    // profiler.reset();
                }
            });
        }
    }

    void shutDown() {
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            stop = true;
        }
        condition.notify_all();
        for(std::thread &worker: workers) {
            worker.join();
        }
    }

private:
    size_t numThreads;
    std::vector<std::thread> workers;
    std::queue<std::function<void()>> tasks;
    std::mutex queueMutex;
    std::condition_variable condition;
    bool stop;
};

#endif  // THREADPOOL_HPP