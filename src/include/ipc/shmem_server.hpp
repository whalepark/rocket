#ifndef SHMEM_SERVER_HPP
#define SHMEM_SERVER_HPP

#include <memory>
#include <map>
#include <thread>
#include <atomic>
#include <mutex>
#include <cstdlib>
// #include "containers/map.hpp"
#include "concurrent/threadpool.hpp"
#include "containers/map.hpp"
#include "ipc/shmem/queue.hpp"
#include "ipc/shmem/message.hpp"
#include "service/vit.hpp"
#include "service/mobilenetv2_onnx.hpp"
#include "service/xgboost.hpp"
#include "service/boostgl.hpp"
#include "service/milvusmobilenetv2.hpp"
#include "service/mobilenetv2_int8.hpp"

namespace shmem {

class Server {
public:
    Server(key_t key, bool memoryPinned = false, uint32_t numThreads = 1);
    ~Server() noexcept;

    Server(const Server& other) = delete;
    Server(Server&& other) = delete;
    Server& operator=(const Server& other) = delete;
    Server& operator=(Server&& other) = delete;

    static std::map<shmem::MessageType, void (Server::*)(std::shared_ptr<shmem::Message>)> handlers;

    void Wait();
    long long getUpTime();
    int getNumRequests();
    int64_t getEffectiveUpTime();
    int getImageCount();
    int getRequestCount();
    int config(const std::string& command);

private:
    key_t key;
    std::unique_ptr<shmem::Queue> globalQueue;
    ThreadPool threadPool;
    uint32_t numThreads;
    ThreadSafeMap<key_t, std::shared_ptr<shmem::Queue>> localQueues;
    std::atomic<bool> isServingRequests = true;
    std::unique_ptr<std::thread> requestServingThread;
    bool memoryPinned;
    std::atomic<int> numRequests = 0;
    std::atomic<bool> isFirstConnect = true;
    std::chrono::steady_clock::time_point firstConnectTime, lastDisconnectTime;

    bool isFirstReq = true;
    std::atomic<int> requestCount = 0;
    std::atomic<int> imageCount = 0;
    std::mutex lastReqTimeMutex;
    std::chrono::high_resolution_clock::time_point firstReqTime, lastReqTime;
    std::unordered_map<std::string, std::vector<double>> tmp_profiling; // *****


    std::shared_ptr<service::VIT> vit;
    std::shared_ptr<service::MobileNetV2> mobilenetv2;
    std::shared_ptr<service::XGBoost> xgboost;
    std::shared_ptr<service::BoostGL> boostgl;
    std::shared_ptr<service::MilvusMobileNetV2> milvusmobilenetv2;
    std::shared_ptr<service::MobileNetV2Int8> mobilenetv2_int8;

    void removeGlobalQueue_();
    void removeLocalQueue_(key_t key);
    void terminateRequestServingThread_();
    std::shared_ptr<shmem::Queue> attachLocalQueue_(const Message::Header& header);
    void serveRequests_();

    void connect_(std::shared_ptr<shmem::Message> message);
    void disconnect_(std::shared_ptr<shmem::Message> message);
    void echo_(std::shared_ptr<shmem::Message> message);
    void nop_(std::shared_ptr<shmem::Message> message);
    void configure_(std::shared_ptr<shmem::Message> message);
    void requestFrame_(std::shared_ptr<shmem::Message> message);
    // void requestFrameN_(std::shared_ptr<shmem::Message> message);
    void requestFrameGaussian_(std::shared_ptr<shmem::Message> message);
    void requestFrameGaussianN_(std::shared_ptr<shmem::Message> message);
    void requestServiceGaussian_(std::shared_ptr<shmem::Message> message);
    void requestMatmul_(std::shared_ptr<shmem::Message> message);
    void requestVisionTransformer_(std::shared_ptr<shmem::Message> message);
    void requestMobileNetV2_(std::shared_ptr<shmem::Message> message);
    void requestXGBoostPrediction_(std::shared_ptr<shmem::Message> message);
    void requestPageRank_(std::shared_ptr<shmem::Message> message);
    void requestMilvusMobileNetV2_(std::shared_ptr<shmem::Message> message);
    void requestMobileNetV2Int8_(std::shared_ptr<shmem::Message> message);

    void paramSensitivity_(std::shared_ptr<shmem::Message> message);
};

}  // namespace shmem

#endif  // SHMEM_SERVER_HPP
