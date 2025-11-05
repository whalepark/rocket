

#include <memory>
#include <map>
#include <any>
#include <thread>
#include <chrono>
#include "spdlog/spdlog.h"
#include "ipc/ipc_server.hpp"
#include "ipc/configs.hpp"
#include "ipc/shmem_server.hpp"
#include "ipc/shmem/message.hpp"
#include "ipc/shmem/queue.hpp"
#include "misc/streaming.hpp"
#include <onnxruntime_cxx_api.h>

shmem::Server::Server(key_t key, bool memoryPinned, uint32_t numThreads) : key(key), threadPool(numThreads) {
    globalQueue = std::make_unique<shmem::Queue>(key, true, false, memoryPinned);
    globalQueue->setRole(shmem::Queue::Role::SERVER);
    this->memoryPinned = memoryPinned;
    this->numThreads = numThreads;
    threadPool.run();
}

shmem::Server::~Server() noexcept {
    removeGlobalQueue_();
    terminateRequestServingThread_();
    threadPool.shutDown();
}

std::map<shmem::MessageType, void (shmem::Server::*)(std::shared_ptr<shmem::Message>)> shmem::Server::handlers = {
    {MessageType::CONNECT, &shmem::Server::connect_},
    {MessageType::DISCONNECT, &shmem::Server::disconnect_},
    {MessageType::ECHO, &shmem::Server::echo_},
    {MessageType::NOP, &shmem::Server::nop_},
    {MessageType::CONFIGURE, &shmem::Server::configure_},
    {MessageType::REQUEST_FRAME, &shmem::Server::requestFrame_},
    {MessageType::REQUEST_FRAME_GAUSSIAN, &shmem::Server::requestFrameGaussian_},
    // {MessageType::REQUEST_FRAME_N, &shmem::Server::requestFrameN_},
    {MessageType::REQUEST_FRAME_GAUSSIAN_N, &shmem::Server::requestFrameGaussianN_},
    {MessageType::REQUEST_SERVICE_GAUSSIAN, &shmem::Server::requestServiceGaussian_},
    {MessageType::REQUEST_MATMUL, &shmem::Server::requestMatmul_},
    {MessageType::REQUEST_VISION_TRANSFORMER, &shmem::Server::requestVisionTransformer_},
    {MessageType::REQUEST_MOBILENETV2, &shmem::Server::requestMobileNetV2_},
    {MessageType::REQUEST_XGBOOST_PREDICTION, &shmem::Server::requestXGBoostPrediction_},
    {MessageType::REQUEST_PAGERANK, &shmem::Server::requestPageRank_},
    {MessageType::REQUEST_MILVUSMOBILENETV2, &shmem::Server::requestMilvusMobileNetV2_},
    {MessageType::REQUEST_MOBILENETV2INT8, &shmem::Server::requestMobileNetV2Int8_},

    {MessageType::PARAM_SENSITIVITY, &shmem::Server::paramSensitivity_},
};


void shmem::Server::Wait() {
    requestServingThread = std::make_unique<std::thread>(&shmem::Server::serveRequests_, this);
    while (true) {
        std::shared_ptr<shmem::Message> message = globalQueue->read(true);
        switch (static_cast<shmem::MessageType>(message->type)) {
            case MessageType::CONNECT:
                spdlog::info("CONNECT");
                connect_(message);
                break;
            default:
                spdlog::error("Unknown message type: 0x{:X}", message->type);
                break;
        }
    }
}

long long shmem::Server::getUpTime() {
    if (isFirstConnect) {
        return 0;
    }
    auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(lastDisconnectTime - firstConnectTime);
    return microseconds.count();
}

int64_t shmem::Server::getEffectiveUpTime() {
    return std::chrono::duration_cast<std::chrono::microseconds>(lastReqTime - firstReqTime).count();
}

int shmem::Server::getNumRequests() {
    return numRequests;
}

int shmem::Server::getImageCount() {
    return imageCount;
}

int shmem::Server::getRequestCount() {
    return requestCount;
}

int shmem::Server::config(const std::string& command) {
    if (command == "vit") {
        spdlog::info("config: vit");
        vit = std::make_shared<service::VIT>("vit_large_patch16_384.onnx");
        return 0;
    } else if (command == "mobilenetv2") {
        spdlog::info("config: mobilenetv2");
        mobilenetv2 = std::make_shared<service::MobileNetV2>("mobilenet_v2.onnx");
        return 0;
    } else if (command == "xgboost") {
        spdlog::info("config: xgboost");
        xgboost = std::make_shared<service::XGBoost>();
        return 0;
    } else if (command == "boostgl") {
        spdlog::info("config: boostgl");
        boostgl = std::make_shared<service::BoostGL>();
        return 0;
    } else if (command == "milvus_mobilenetv2") {
        spdlog::info("config: milvus_mobilenetv2");
        milvusmobilenetv2 = std::make_shared<service::MilvusMobileNetV2>("mobilenet_v2_embeddings.onnx");
        return 0;
    } else if (command == "mobilenetv2-int8") {
        spdlog::info("config: mobilenetv2-int8");
        mobilenetv2_int8 = std::make_shared<service::MobileNetV2Int8>("models/mobilenetv2_int8.bin");
        return 0;
    } else if (command == "param-sens") {
        spdlog::info("config: param-sens");
        return 0;
    } else {
        spdlog::error("Unknown command: {}", command);
        return 1;
    }
}

void shmem::Server::connect_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("connect_");
    if (isFirstConnect) {
        isFirstConnect = false;
        firstConnectTime = std::chrono::steady_clock::now();
    }
    shmem::Message response(*message);
    std::shared_ptr<shmem::Queue> localQueue = attachLocalQueue_(message->header);
    // localQueues[message->header.key] = localQueue;
    localQueues.insert(message->header.key, localQueue);
    localQueue->write(response);
}

void shmem::Server::disconnect_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("disconnect_");
    lastDisconnectTime = std::chrono::steady_clock::now();
    shmem::Message response(*message);
    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    localQueue->write(response);
    removeLocalQueue_(message->header.key);
    auto globalConfigs = ShmemIPCServer::instance->configurations;

    try {
        if (globalConfigs[message->header.key].count("command") > 0) {
            std::string command = std::any_cast<std::string>(globalConfigs[message->header.key]["command"]);
            if (command == "streaming") {
                if (globalConfigs[message->header.key].count("videoCapture") > 0) {
                    auto spVideoCapture = std::any_cast<std::shared_ptr<cv::VideoCapture>>(globalConfigs[message->header.key]["videoCapture"]);
                    spVideoCapture->release();
                    spdlog::debug("spVideoCapture use count: {}", spVideoCapture.use_count());
                }
            }
        }
    } catch (const std::bad_any_cast& e) {
        spdlog::info("Handled bad any_cast for key '{}': {}", message->header.key, e.what());
    }

    globalConfigs.erase(message->header.key);
}


void shmem::Server::serveRequests_() {
    spdlog::info("serveRequests_");

    while (isServingRequests) {
        for (const auto& pair : localQueues.getMapCopy()) {
            if (pair.second == nullptr) {
                spdlog::warn("localQueue is nullptr");
                continue;
            }
            key_t localQueueKey = pair.first;
            std::shared_ptr<shmem::Queue> localQueue = pair.second;
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
            std::shared_ptr<shmem::Message> message = localQueue->read(false);
            std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
            if (message) {
                if (isFirstReq) {
                    isFirstReq = false;
                    firstReqTime = std::chrono::high_resolution_clock::now();
                }
                auto handler = handlers[static_cast<shmem::MessageType>(message->type)];
                if (handler == nullptr) {
                    spdlog::error("handler is null!!!");
                    spdlog::error("the type is: {:#x}", message->type);
                    throw std::runtime_error("Can't find the handler for the message type: " + std::to_string(message->type));
                }
                threadPool.enqueue([this, handler, message]() {
                    (this->*handler)(message);
                    message->deAllocate();
                    {
                        std::lock_guard<std::mutex> lock(lastReqTimeMutex);
                        lastReqTime = std::chrono::high_resolution_clock::now();
                    }
                    if (message->type != static_cast<int>(shmem::MessageType::CONFIGURE)) {
                        requestCount.fetch_add(1);
                    }
                });
            }
            tmp_profiling["read_time"].emplace_back(std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
        }
    }
}

std::shared_ptr<shmem::Queue> shmem::Server::attachLocalQueue_(const Message::Header& header) {
    std::shared_ptr<shmem::Queue> localQueue = std::make_shared<shmem::Queue>(header.key, false, true, memoryPinned, header.numOfData, const_cast<size_t *>(header.sizes));
    localQueue->setRole(shmem::Queue::Role::SERVER);
    return localQueue;
}

void shmem::Server::removeLocalQueue_(key_t key) {
    std::shared_ptr<shmem::Queue> localQueue = localQueues[key];
    localQueue->remove();
    localQueues.erase(key);
    spdlog::info("localQueue removed, key: 0x{:X}", key);
}

void shmem::Server::removeGlobalQueue_() {
    globalQueue->remove();
}

void shmem::Server::terminateRequestServingThread_() {
    isServingRequests = false;
    if (requestServingThread && requestServingThread->joinable()) {
        requestServingThread->join();
    }
}

void shmem::Server::echo_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("echo_");
    shmem::Message response(*message);

    response.header.numOfData = 1;
    response.header.sizes[0] = message->header.sizes[0];

    // @ Todo: memory leaking here?
    // copiedData ?
    // message->data ?
    auto start = std::chrono::steady_clock::now();
    std::unique_ptr<char[]> copiedData(new char[message->header.sizes[0]]);
    memcpy(copiedData.get(), message->data[0], message->header.sizes[0]);
    response.data[0] = copiedData.get();
    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    localQueue->write(response);
}

void shmem::Server::nop_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("nop_");
    shmem::Message response(*message);
    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    localQueue->write(response);
}

void shmem::Server::configure_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("configure_");
    /*
    message -> 
        1. streaming
            .data[0] = "command=streaming:clipTitle=bunny.mp4:messageSize={someNumber}"
    response -> 
        1. streaming
            "command=streaming:clipTitle=bunny.mp4:messageSize=someNumber"
            type: the same type as the request
            header.key = {the same key}
            header.numOfData = {num} (1)
            header.sizes = {Size}
            status.returnCode = {ReturnCode::OK or ReturnCode::ERROR}
            status.errorNo = {errorNo}
            data[0] = serialized frame
    */
    ConfigsForServer tempConfigs(std::string(static_cast<char*>(message->data[0])));
    std::unordered_map<std::string, std::any> configs = tempConfigs.getConfigs();

    auto& globalConfigs = ShmemIPCServer::instance->configurations;
    globalConfigs[message->header.key] = configs;

    shmem::Message response(*message);
    std::string command = std::any_cast<std::string>(globalConfigs[message->header.key]["command"]);

    spdlog::debug("message->data[0]: {}", static_cast<char*>(message->data[0]));

    if (command == "streaming") {
        spdlog::info("config/command=streaming");
        std::string clipTitle = std::any_cast<std::string>(globalConfigs[message->header.key]["clipTitle"]);
        auto video = service::Streaming::getVideoCapture(clipTitle);
        globalConfigs[message->header.key]["videoCapture"] = video;
        globalConfigs[message->header.key]["totalNumMessages"] = service::Streaming::getTotalNumMessages(video.get());
        // globalConfigs[message->header.key]["totalNumMessages"] = service::Streaming::getTotalNumMessages(clipTitle);
        globalConfigs[message->header.key]["messageProgress"] = -1;

        response.putConfig(globalConfigs[message->header.key]);
        response.status.returnCode = static_cast<int32_t>(shmem::ReturnCode::OK);
        response.status.errorNo = 0;
    } else if (command == "kernel-service") {
        spdlog::info("config/command=kernel-service");
        std::string service = std::any_cast<std::string>(globalConfigs[message->header.key]["service"]);
        globalConfigs[message->header.key]["service"] = service;
        if (service == "gaussian") {
            response.putConfig(globalConfigs[message->header.key]);
            response.status.returnCode = static_cast<int32_t>(shmem::ReturnCode::OK);
            response.status.errorNo = 0;
        } else {
            spdlog::error("Unknown service: {}", std::any_cast<std::string>(globalConfigs[message->header.key]["service"]));
            response.status.returnCode = static_cast<int32_t>(shmem::ReturnCode::ERROR);
            response.status.errorNo = 1;
        }
    } else {
        spdlog::error("Unknown command: {}", std::any_cast<std::string>(globalConfigs[message->header.key]["command"]));
        response.status.returnCode = static_cast<int32_t>(shmem::ReturnCode::ERROR);
        response.status.errorNo = 1;
    }
    
    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    localQueue->write(response);
}

// void shmem::Server::requestFrameN_(std::shared_ptr<shmem::Message> message) {
//     spdlog::info("requestFrameN_");

//     numRequests++;
//     static_cast<char *>(message->data[0])[message->header.sizes[0]] = '\0';  // [1]

//     std::unordered_map<std::string, std::any> request = misun::Utils::stringToMap(static_cast<const char*>(message->data[0]));
//     auto& configs = ShmemIPCServer::instance->configurations[message->header.key];

//     int32_t requestedFrameId = std::any_cast<int>(request["frameId"]);
//     int32_t prevFrameId = std::any_cast<int>(request["prevFrameId"]);
//     std::string clipTitle = std::any_cast<std::string>(request["clipTitle"]);
//     int32_t numFrames = std::any_cast<int>(request["numFrames"]);
//     auto videoCapture = std::any_cast<std::shared_ptr<cv::VideoCapture>>(configs["videoCapture"]);
    
//     assert(clipTitle == std::any_cast<std::string>(configs["clipTitle"]));

//     auto start = std::chrono::steady_clock::now();
    
//     std::vector<cv::Mat> cvFrames;
//     if (prevFrameId == std::any_cast<int>(configs["messageProgress"])) {
//         for (int i = 0; i < numFrames; i++) {
//             cvFrames.emplace_back(service::Streaming::getFrame(videoCapture.get()));
//         }
//     } else {
//         cvFrames.emplace_back(service::Streaming::getFrame(videoCapture.get(), requestedFrameId));
//         for (int i = 1; i < numFrames; i++) {
//             cvFrames.emplace_back(service::Streaming::getFrame(videoCapture.get()));
//         }
//     }

//     std::vector<std::vector<uint8_t>> frames;
//     for (auto& cvFrame : cvFrames) {
//         std::vector<uint8_t> frame;
//         cv::imencode(".jpg", cvFrame, frame);
//         frames.emplace_back(frame);
//     }

//     configs["messageProgress"] = requestedFrameId + numFrames - 1;

//     shmem::Message response(*message);
//     response.putRequestedFrames(frames);
//     auto end = std::chrono::steady_clock::now();
//     int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
//     fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

//     std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
//     localQueue->write(response);
//     std::chrono::steady_clock::time_point t7 = std::chrono::steady_clock::now();
// }

void shmem::Server::requestFrame_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestFrame_");

    numRequests++;
    static_cast<char *>(message->data[0])[message->header.sizes[0]] = '\0';  // [1]

    std::unordered_map<std::string, std::any> request = misun::Utils::stringToMap(static_cast<const char*>(message->data[0]));
    auto& configs = ShmemIPCServer::instance->configurations[message->header.key];

    int32_t requestedFrameId = std::any_cast<int>(request["frameId"]);
    int32_t prevFrameId = std::any_cast<int>(request["prevFrameId"]);
    std::string clipTitle = std::any_cast<std::string>(request["clipTitle"]);
    auto videoCapture = std::any_cast<std::shared_ptr<cv::VideoCapture>>(configs["videoCapture"]);
    
    assert(clipTitle == std::any_cast<std::string>(configs["clipTitle"]));

    auto start = std::chrono::steady_clock::now();
    
    cv::Mat cvFrame;
    if (prevFrameId == std::any_cast<int>(configs["messageProgress"])) {
        cvFrame = service::Streaming::getFrame(videoCapture.get());
    } else {
        cvFrame = service::Streaming::getFrame(videoCapture.get(), requestedFrameId);
    }
    std::vector<uint8_t> frame;
    cv::imencode(".jpg", cvFrame, frame);

    configs["messageProgress"] = requestedFrameId;

    shmem::Message response(*message);
    response.putRequestedFrame(frame);
    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    // fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    localQueue->write(response);
    std::chrono::steady_clock::time_point t7 = std::chrono::steady_clock::now();
}

void shmem::Server::requestFrameGaussian_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestFrameGaussian_");

    numRequests++;

    static_cast<char *>(message->data[0])[message->header.sizes[0]] = '\0';  // [1]
    std::unordered_map<std::string, std::any> request = misun::Utils::stringToMap(static_cast<const char*>(message->data[0]));
    auto& configs = ShmemIPCServer::instance->configurations[message->header.key];

    int32_t requestedFrameId = std::any_cast<int>(request["frameId"]);
    int32_t prevFrameId = std::any_cast<int>(request["prevFrameId"]);
    std::string clipTitle = std::any_cast<std::string>(request["clipTitle"]);
    auto videoCapture = std::any_cast<std::shared_ptr<cv::VideoCapture>>(configs["videoCapture"]);
    
    assert(clipTitle == std::any_cast<std::string>(configs["clipTitle"]));
    
    auto start = std::chrono::steady_clock::now();
    cv::Mat cvFrame;
    if (prevFrameId == std::any_cast<int>(configs["messageProgress"])) {
        cvFrame = service::Streaming::getFrame(videoCapture.get());
    } else {
        cvFrame = service::Streaming::getFrame(videoCapture.get(), requestedFrameId);
    }

    cv::Mat gaussianFrame = service::ImageKernel::gaussianBlur(cvFrame);
    std::vector<uint8_t> frame;
    cv::imencode(".jpg", gaussianFrame, frame);
    // cv::Mat grayScaleFrame = service::ImageKernel::grayScale(gaussianFrame);
    // std::vector<uint8_t> frame(grayScaleFrame.data, grayScaleFrame.data + grayScaleFrame.total() * grayScaleFrame.channels());

    configs["messageProgress"] = requestedFrameId;

    shmem::Message response(*message);
    response.putRequestedFrame(frame);
    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    // fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    localQueue->write(response);
}

void shmem::Server::requestFrameGaussianN_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestFrameGaussianN_");

    numRequests++;

    static_cast<char *>(message->data[0])[message->header.sizes[0]] = '\0';  // [1]
    std::unordered_map<std::string, std::any> request = misun::Utils::stringToMap(static_cast<const char*>(message->data[0]));
    auto& configs = ShmemIPCServer::instance->configurations[message->header.key];

    int32_t requestedFrameId = std::any_cast<int>(request["frameId"]);
    int32_t prevFrameId = std::any_cast<int>(request["prevFrameId"]);
    std::string clipTitle = std::any_cast<std::string>(request["clipTitle"]);
    auto videoCapture = std::any_cast<std::shared_ptr<cv::VideoCapture>>(configs["videoCapture"]);
    
    assert(clipTitle == std::any_cast<std::string>(configs["clipTitle"]));
    
    auto start = std::chrono::steady_clock::now();
    cv::Mat cvFrame;
    if (prevFrameId == std::any_cast<int>(configs["messageProgress"])) {
        cvFrame = service::Streaming::getFrame(videoCapture.get());
    } else {
        cvFrame = service::Streaming::getFrame(videoCapture.get(), requestedFrameId);
    }

    cv::Mat gaussianFrame = service::ImageKernel::gaussianBlur(cvFrame);
    std::vector<uint8_t> frame;
    cv::imencode(".jpg", gaussianFrame, frame);
    // cv::Mat grayScaleFrame = service::ImageKernel::grayScale(gaussianFrame);
    // std::vector<uint8_t> frame(grayScaleFrame.data, grayScaleFrame.data + grayScaleFrame.total() * grayScaleFrame.channels());

    configs["messageProgress"] = requestedFrameId;

    shmem::Message response(*message);
    response.putRequestedFrame(frame);
    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    // fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    localQueue->write(response);
}

void shmem::Server::requestServiceGaussian_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestServiceGaussian_");

    numRequests++;

    auto start = std::chrono::steady_clock::now();
    cv::Mat cvFrame = Serialization::deserializeFrame(static_cast<uint8_t*>(message->data[0]), message->header.sizes[0]);
    cv::Mat gaussianFrame = service::ImageKernel::gaussianBlur(cvFrame);
    std::vector<uint8_t> frame;
    cv::imencode(".jpg", gaussianFrame, frame);

    shmem::Message response(*message);
    response.putRequestedFrame(frame);
    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    // fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    localQueue->write(response);
}

void shmem::Server::requestMatmul_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestMatmul_");

    numRequests++;

    auto start = std::chrono::steady_clock::now();
    size_t size = message->header.row / sizeof(int);

    const int * a = reinterpret_cast<const int *>(message->data[0]);
    const int * b = reinterpret_cast<const int *>(message->data[1]);

    int row = message->header.row;
    int col = message->header.col;

    // std::shared_ptr<int[]> c = service::Compute::matmulInt(a, b, row);
    std::shared_ptr<int []> c(new int[row*row]);
    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    shmem::Message response(*message);
    response.header.numOfData = 1; // a, b, c: return value goes to data[2]
    response.header.hasData = true;
    response.putMatmulResult(c, size);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    if (response.isSync()) {
        localQueue->write(response);
    } else {
        localQueue->writeAsync(response);
    }
}

void shmem::Server::requestVisionTransformer_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestVisionTransformer_");

    numRequests++;

    auto start = std::chrono::steady_clock::now();

    int64_t *inputShape = reinterpret_cast<int64_t *>(message->data[0]);
    float *input = reinterpret_cast<float *>(inputShape + 4);

    int64_t batchSize = inputShape[0];
    int64_t inputChannels = inputShape[1];
    int64_t imgSize = inputShape[2];
    size_t inputSize = batchSize * inputChannels * imgSize * imgSize;

    imageCount.fetch_add(batchSize);

    size_t outputSize = batchSize * 1000 * sizeof(float) + 2 * sizeof(int64_t);
    // int64_t *outputShape = reinterpret_cast<int64_t *>(malloc(outputSize));
    // float *output = reinterpret_cast<float *>(outputShape + 2);
    std::shared_ptr<float[]> output(new float[batchSize * 1000 + 4]);
    int64_t *outputShape = reinterpret_cast<int64_t *>(output.get());
    outputShape[0] = batchSize;
    outputShape[1] = 1000; // 1000 classes
    float *outputPtr = output.get() + 4;

    vit->run(input, inputSize, inputShape, 4, outputPtr, outputShape);

    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    shmem::Message response(*message);
    response.dataAllocate(outputShape, outputSize);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    if (response.isSync()) {
        localQueue->write(response);
    } else {
        localQueue->writeAsync(response);
    }
}

void shmem::Server::requestMobileNetV2_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestMobileNetV2_");

    numRequests++;

    auto start = std::chrono::steady_clock::now();

    int64_t *inputShape = reinterpret_cast<int64_t *>(message->data[0]);
    float *input = reinterpret_cast<float *>(inputShape + 4);

    int64_t batchSize = inputShape[0];
    int64_t inputChannels = inputShape[1];
    int64_t imgSize = inputShape[2];
    size_t inputSize = batchSize * inputChannels * imgSize * imgSize;

    imageCount.fetch_add(batchSize);

    size_t outputSize = batchSize * 1000 * sizeof(float) + 2 * sizeof(int64_t);
    // int64_t *outputShape = reinterpret_cast<int64_t *>(malloc(outputSize));
    // float *output = reinterpret_cast<float *>(outputShape + 2);
    std::shared_ptr<float[]> output(new float[batchSize * 1001 + 4]);
    int64_t *outputShape = reinterpret_cast<int64_t *>(output.get());
    outputShape[0] = batchSize;
    outputShape[1] = 1000; // 1000 classes
    float *outputPtr = output.get() + 4;

    // spdlog::debug("inputShape: {}, {}, {}", inputShape[0], inputShape[1], inputShape[2]);
    // spdlog::debug("outputShape: {}, {}", outputShape[0], outputShape[1]);
    mobilenetv2->run(input, inputSize, inputShape, 4, outputPtr, outputShape);

    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    shmem::Message response(*message);
    response.dataAllocate(outputShape, outputSize);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    if (response.isSync()) {
        localQueue->write(response);
    } else {
        localQueue->writeAsync(response);
    }
}

void shmem::Server::requestXGBoostPrediction_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestXGBoostPrediction_");

    numRequests++;
    
    // size_t size = message->header.row / sizeof(float);
    size_t *header = reinterpret_cast<size_t *>(message->data[0]);
    size_t numRows = header[0];
    size_t numCols = header[1];
    float *rows = reinterpret_cast<float *>(header + 2);

    imageCount.fetch_add(numRows);
    
    std::shared_ptr<float[]> output(new float[numRows]);
    auto start = std::chrono::high_resolution_clock::now();
    xgboost->run(numRows, numCols, rows, output.get());
    auto end = std::chrono::high_resolution_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    shmem::Message response(*message);
    response.dataAllocate(output.get(), numRows * sizeof(float));

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    if (response.isSync()) {
        localQueue->write(response);
    } else {
        localQueue->writeAsync(response);
    }

}

void shmem::Server::requestPageRank_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestPageRank_");

    numRequests++;

    int *header = reinterpret_cast<int *>(message->data[0]);
    int numNodes = header[0];
    int numEdges = header[1];
    int *edges = reinterpret_cast<int *>(header + 2);

    imageCount.fetch_add(numEdges);

    std::shared_ptr<double[]> output(new double[numNodes]);
    auto start = std::chrono::high_resolution_clock::now();
    boostgl->pagerank(numNodes, numEdges, edges, output.get());
    auto end = std::chrono::high_resolution_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    shmem::Message response(*message);
    response.dataAllocate(output.get(), numNodes * sizeof(double));

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    if (response.isSync()) {
        localQueue->write(response);
    } else {
        localQueue->writeAsync(response);
    }
}

void shmem::Server::requestMilvusMobileNetV2_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestMilvusMobileNetV2_");

    numRequests++;

    auto start = std::chrono::steady_clock::now();

    int64_t *inputShape = reinterpret_cast<int64_t *>(message->data[0]);
    float *input = reinterpret_cast<float *>(inputShape + 4);

    int64_t batchSize = inputShape[0];
    int64_t inputChannels = inputShape[1];
    int64_t imgSize = inputShape[2];
    size_t inputSize = batchSize * inputChannels * imgSize * inputShape[3];

    imageCount.fetch_add(batchSize);

    int similarImagesPerImage = 3;
    // size_t outputSize = batchSize * 4 * 256/4  * sizeof(float) + 2 * sizeof(int64_t);  //4 image file paths, each upto 256 characters long
    size_t outputSize = batchSize * similarImagesPerImage * 224 * 224 * 3  * sizeof(float) + 2 * sizeof(int64_t); //similarImagesPerImage similar images per image
    // int64_t *outputShape = reinterpret_cast<int64_t *>(malloc(outputSize));
    // float *output = reinterpret_cast<floareqet *>(outputShape + 2);
    std::shared_ptr<float[]> output(new float[batchSize * similarImagesPerImage * 224 * 224 * 3 + 4]);
    int64_t *outputShape = reinterpret_cast<int64_t *>(output.get());
    outputShape[0] = batchSize;
    outputShape[1] =  similarImagesPerImage * 224 * 224 * 3;
    float *outputPtr = output.get() + 4; 

    // spdlog::debug("inputShape: {}, {}, {}", inputShape[0], inputShape[1], inputShape[2]);
    // spdlog::debug("outputShape: {}, {}", outputShape[0], outputShape[1]);
    milvusmobilenetv2->run(input, inputSize, inputShape, 4, outputPtr, outputShape);

    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    spdlog::debug("Before creating response message");

    shmem::Message response(*message);
    spdlog::debug("Before allocating data on response message");
    response.dataAllocate(outputShape, outputSize);
    spdlog::debug("After allocating data on response message");

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    if (response.isSync()) {
        spdlog::debug("Before isSync write of response message");
        localQueue->write(response);
        spdlog::debug("After isSync write of response message");
    } else {
        localQueue->writeAsync(response);
    }
}


void shmem::Server::requestMobileNetV2Int8_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("requestMobileNetV2Int8_");

    numRequests++;

    auto start = std::chrono::steady_clock::now();

    int64_t *inputShape = reinterpret_cast<int64_t *>(message->data[0]);
    float *input = reinterpret_cast<float *>(inputShape + 4);

    int64_t batchSize = inputShape[0];
    int64_t inputChannels = inputShape[1];
    int64_t imgSize = inputShape[2];
    size_t inputSize = batchSize * inputChannels * imgSize * imgSize;

    imageCount.fetch_add(batchSize);

    size_t outputSize = batchSize * 1000 * sizeof(float) + 2 * sizeof(int64_t);
    // int64_t *outputShape = reinterpret_cast<int64_t *>(malloc(outputSize));
    // float *output = reinterpret_cast<float *>(outputShape + 2);
    std::shared_ptr<float[]> output(new float[batchSize * 1001 + 4]);
    int64_t *outputShape = reinterpret_cast<int64_t *>(output.get());
    outputShape[0] = batchSize;
    outputShape[1] = 1000; // 1000 classes
    float *outputPtr = output.get() + 4;

    // spdlog::debug("inputShape: {}, {}, {}", inputShape[0], inputShape[1], inputShape[2]);
    // spdlog::debug("outputShape: {}, {}", outputShape[0], outputShape[1]);
    mobilenetv2_int8->run(input, inputSize, inputShape, 4, outputPtr, outputShape);

    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    shmem::Message response(*message);
    response.dataAllocate(outputShape, outputSize);

    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    if (response.isSync()) {
        localQueue->write(response);
    } else {
        localQueue->writeAsync(response);
    }
}

void shmem::Server::paramSensitivity_(std::shared_ptr<shmem::Message> message) {
    spdlog::info("paramSensitivity_");
    numRequests++;
    size_t size = message->header.sizes[0];
    bool cacheTest = message->header.cacheTest;
    auto start = std::chrono::steady_clock::now();
    if (cacheTest) {
        // read the buffer with a stride of 64B (cache line size)
        size_t stride = 64;
        size_t numElements = size / stride;
        int *data = reinterpret_cast<int *>(message->data[0]);
        for (size_t i = 0; i < numElements; ++i) {
            int value = data[i * stride / sizeof(int)];
            // Do something with the value, e.g., print it
            fprintf(stderr, "Value at index %zu: %d\n", i, value);
        }
    }
    auto end = std::chrono::steady_clock::now();
    int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/handling_time/server/shmem] %ld us\n", diff);

    shmem::Message response(*message);
    std::shared_ptr<shmem::Queue> localQueue = localQueues[message->header.key];
    if (response.isSync()) {
        localQueue->write(response);
    } else {
        localQueue->writeAsync(response);
    }
}