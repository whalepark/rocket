#include <memory>
#include <string>
#include <cstdio>
#include <vector>
#include <csignal>
#include <grpcpp/grpcpp.h>
#include <google/protobuf/arena.h>

#include "ipc/ipc_client.hpp"
#include "ipc/shmem_client.hpp"
#include "ipc/shmem/message.hpp"
#include "ipc/shmem_server.hpp"
#include "proto/somekindaservice.pb.h"
#include "proto/somekindaservice.grpc.pb.h"
#include "spdlog/spdlog.h"


std::unique_ptr<IPCClientBase> create_client_object(const std::string& IPCType, bool memoryPinned, size_t numSizes, size_t* sizes) {
    if (IPCType == "grpc") {
        if (numSizes == 0) {
            return std::make_unique<gRPCClient>(memoryPinned);
        } else {
            throw std::runtime_error("gRPC does not support data transfer");
        }
    } else if (IPCType == "shmem") {
        if (numSizes == 0) {
            return std::make_unique<ShmemIPCClient>(memoryPinned);
        } else {
            return std::make_unique<ShmemIPCClient>(memoryPinned, numSizes, sizes);
        }
    } else {
        throw std::runtime_error("Unknown IPC type");
    }
}

const std::string gRPCClient::defaultAddress = "localhost:50051";
const key_t ShmemIPCClient::defaultKey = 0x0131;

gRPCClient * gRPCClient::instance = nullptr;
ShmemIPCClient * ShmemIPCClient::instance = nullptr;

gRPCClient::gRPCClient(bool memoryPinned) : serverAddress(defaultAddress){
    grpc::ChannelArguments args;
    args.SetMaxSendMessageSize(shmem::Constants::MAX_SIZE_OF_DATA+512);
    args.SetMaxReceiveMessageSize(shmem::Constants::MAX_SIZE_OF_DATA+512);
    std::shared_ptr<grpc::Channel> channel = grpc::CreateCustomChannel(serverAddress, grpc::InsecureChannelCredentials(), args);
    stub_ = SomeKindaService::NewStub(channel);

    std::signal(SIGTERM, gRPCClient::sigtermHandler);
    this->memoryPinned = memoryPinned;

    connectionId = genKey();

    gRPCClient::instance = this;
}

gRPCClient::~gRPCClient() noexcept {

}

std::string gRPCClient::echo(const std::string& message) {
    gRPCProcedureCallInit_();
    spdlog::info("echo");
    EchoRequest request;
    request.set_message(message);

    EchoResponse response;
    grpc::ClientContext context;
    context.set_compression_algorithm(GRPC_COMPRESS_NONE);

    grpc::Status status = stub_->Echo(&context, request, &response);

    if (status.ok()) {
        auto response_message = response.message();
        gRPCProcedureCallFin_();
        return response_message;
    } else {
        fprintf(stderr, "%d: %s\n", status.error_code(), status.error_message().c_str());
        gRPCProcedureCallFin_();
        return "RPC failed";
    }
}

std::string gRPCClient::nop(const std::string& message) {
    gRPCProcedureCallInit_();
    spdlog::info("nop");
    NopRequest request;
    request.set_message(message);

    NopResponse response;
    grpc::ClientContext context;
    context.set_compression_algorithm(GRPC_COMPRESS_NONE);

    grpc::Status status = stub_->Nop(&context, request, &response);

    if (status.ok()) {
        auto response_message = response.message();
        gRPCProcedureCallFin_();
        return response_message;
    } else {
        fprintf(stderr, "%d: %s\n", status.error_code(), status.error_message().c_str());
        gRPCProcedureCallFin_();
        return "RPC failed";
    }
}

IPCReturn gRPCClient::configure(const ConfigsForServer& configs) {
    spdlog::info("gRPCClient::configure");
    ConfigureRequest request;
    request.set_configurations(configs.configs);
    request.set_key(this->connectionId);

    ConfigureResponse response;
    grpc::ClientContext context;
    context.set_compression_algorithm(GRPC_COMPRESS_NONE);

    grpc::Status status = stub_->Configure(&context, request, &response);
    spdlog::debug("response.results(): {}", response.results());

    if (status.ok()) {
        return IPCReturn(response.returncode(), response.results());
    } else {
        spdlog::error("{}: {}", static_cast<int>(status.error_code()), status.error_message());
        return IPCReturn(response.returncode(), response.results());
    }

}

IPCReturn gRPCClient::requestFrame(int32_t frameId,
                                   int32_t prevFrameId,
                                   const std::string& clipTitle) {
    spdlog::info("gRPCClient::requestFrame");
    RequestFrameRequest request;
    request.set_key(this->connectionId);
    request.set_frameid(frameId);
    request.set_prevframeid(prevFrameId);
    request.set_cliptitle(clipTitle);

    RequestFrameResponse response;
    grpc::ClientContext context;
    context.set_compression_algorithm(GRPC_COMPRESS_NONE);

    grpc::Status status = stub_->RequestFrame(&context, request, &response);

    if (status.ok()) {
        return IPCReturn(response.returncode(), response.results(), response.frame());
    } else {
        spdlog::error("{}: {}", static_cast<int>(status.error_code()), status.error_message());
        return IPCReturn(response.returncode(), response.results());
    }    
}

IPCReturn gRPCClient::requestFrameGaussian(int32_t frameId,
                                           int32_t prevFrameId,
                                           const std::string& clipTitle) {
    spdlog::info("gRPCClient::requestFrameGaussian");
    RequestFrameRequest request;
    request.set_key(this->connectionId);
    request.set_frameid(frameId);
    request.set_prevframeid(prevFrameId);
    request.set_cliptitle(clipTitle);

    RequestFrameResponse response;
    grpc::ClientContext context;
    context.set_compression_algorithm(GRPC_COMPRESS_NONE);

    grpc::Status status = stub_->RequestFrameGaussian(&context, request, &response);

    if (status.ok()) {
        return IPCReturn(response.returncode(), response.results(), response.frame());
    } else {
        spdlog::error("{}: {}", static_cast<int>(status.error_code()), status.error_message());
        return IPCReturn(response.returncode(), response.results());
    }    
}

IPCReturn gRPCClient::requestServiceGaussian(std::vector<uint8_t>& data) {
    spdlog::info("gRPCClient::requestServiceGaussian");
    spdlog::error("Not implemented yet");
    throw std::runtime_error("Not implemented yet");
    size_t sizes[] = {data.size()};
    void* dataPtr[] = {data.data()};

    // shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_SERVICE_GAUSSIAN),
    //                        key,
    //                        1,
    //                        sizes,
    //                        dataPtr);
    
    // std::shared_ptr<shmem::Message> response = client_->ipc(message);
    // if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
    //     return IPCReturn(response, false); // isString=false: binary in data
    // } else {
    //     return IPCReturn(response, true);  // isString=true: string in data
    // }
    return IPCReturn();
}

// Not implemented yet, just deals with link errors
IPCReturn gRPCClient::requestMatmul(std::shared_ptr<int[]> a,
                                    std::shared_ptr<int[]> b,
                                    int size) {
    spdlog::info("gRPCClient::requestMatmul");
    // MatmulRequest request;
    // request.set_key(this->connectionId);
    // request.set_size(size);
    // for (int i = 0; i < size; i++) {
    //     request.add_a(a[i]);
    //     request.add_b(b[i]);
    // }

    // MatmulResponse response;
    // grpc::ClientContext context;
    // context.set_compression_algorithm(GRPC_COMPRESS_NONE);

    // grpc::Status status = stub_->Matmul(&context, request, &response);

    // if (status.ok()) {
    //     return IPCReturn(response.returncode(), response.results());
    // } else {
    //     spdlog::error("{}: {}", static_cast<int>(status.error_code()), status.error_message());
    //     return IPCReturn(response.returncode(), response.results());
    // }
    spdlog::error("Not implemented yet");
    throw std::runtime_error("Not implemented yet");
    return IPCReturn();
}

// Not implemented yet, just deals with link errors
IPCReturn gRPCClient::requestMatmulAsync(std::shared_ptr<int[]> a,
                                         std::shared_ptr<int[]> b,
                                         int size) {
    spdlog::info("gRPCClient::requestMatmulAsync");
    // MatmulRequest request;
    // request.set_key(this->connectionId);
    // request.set_size(size);
    // for (int i = 0; i < size; i++) {
    //     request.add_a(a[i]);
    //     request.add_b(b[i]);
    // }

    // MatmulResponse response;
    // grpc::ClientContext context;
    // context.set_compression_algorithm(GRPC_COMPRESS_NONE);

    // grpc::Status status = stub_->MatmulAsync(&context, request, &response);

    // if (status.ok()) {
    //     return IPCReturn(response.returncode(), response.results());
    // } else {
    //     spdlog::error("{}: {}", static_cast<int>(status.error_code()), status.error_message());
    //     return IPCReturn(response.returncode(), response.results());
    // }
    spdlog::error("Not implemented yet");
    throw std::runtime_error("Not implemented yet");
    return IPCReturn();
}

// Not implemented yet, just deals with link errors
IPCReturn gRPCClient::requestVisionTransformer(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

// Not implemented yet, just deals with link errors
IPCReturn gRPCClient::requestVisionTransformerAsync(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestMobileNetV2(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestMobileNetV2Async(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestXGBoostPrediction(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestPageRank(std::shared_ptr<int[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestPageRankAsync(std::shared_ptr<int[]> inputTensor) {
        throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestMilvusMobileNetV2(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestMilvusMobileNetV2Async(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestMobileNetV2Int8(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::requestMobileNetV2Int8Async(std::shared_ptr<float[]> inputTensor) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::paramSensitivity(std::shared_ptr<int[]> input, size_t size, bool cacheTest) {
    throw std::runtime_error("Not implemented yet");
}

IPCReturn gRPCClient::paramSensitivityAsync(std::shared_ptr<int[]> input, size_t size, bool cacheTest) {
    throw std::runtime_error("Not implemented yet");
}

ShmemIPCClient::ShmemIPCClient(bool memoryPinned) : key(defaultKey) {
    client_ = std::make_unique<shmem::Client>(key, memoryPinned);
    client_->connect(key);
    std::signal(SIGTERM, ShmemIPCClient::sigtermHandler);
    this->memoryPinned = memoryPinned;
    ShmemIPCClient::instance = this;
}

ShmemIPCClient::ShmemIPCClient(bool memoryPinned, size_t numSizes, size_t* sizes) : key(defaultKey) {
    client_ = std::make_unique<shmem::Client>(key, memoryPinned);
    client_->connect(key, numSizes, sizes);
    std::signal(SIGTERM, ShmemIPCClient::sigtermHandler);
    this->memoryPinned;
    ShmemIPCClient::instance = this;
}

ShmemIPCClient::~ShmemIPCClient() noexcept {
    client_->disconnect();
}

std::string ShmemIPCClient::echo(const std::string& string) {
    spdlog::info("echo");
    size_t sizes[] = {string.size()};
    void* data[] = {const_cast<void*>(static_cast<const void *>(string.c_str()))};

    shmem::Message message(static_cast<long>(shmem::MessageType::ECHO),
                           key,
                           1,
                           sizes,
                           data);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return std::string(static_cast<const char*>(response->data[0]), response->header.sizes[0]);
    } else {
        return "RPC failed";
    }
}

std::string ShmemIPCClient::nop(const std::string& string) {
    spdlog::info("nop");
    size_t sizes[] = {string.size()};
    void* data[] = {const_cast<void*>(static_cast<const void *>(string.c_str()))};

    shmem::Message message(static_cast<long>(shmem::MessageType::NOP),
                           key,
                           1,
                           sizes,
                           data);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return "RPC succeeded";
    } else {
        return "RPC failed";
    }
    return "RPC failed";
}

IPCReturn ShmemIPCClient::configure(const ConfigsForServer& configs) {
    spdlog::info("ShmemIPCClient::configure");
    size_t sizes[] = {configs.configs.size()};
    void* data[] = {const_cast<void*>(static_cast<const void *>(configs.configs.c_str()))};

    shmem::Message message(static_cast<long>(shmem::MessageType::CONFIGURE),
                           key,
                           1,
                           sizes,
                           data);
    // spdlog::debug("configs.configs: {}", configs.configs);
    // spdlog::debug("configs.configs: {}", configs.configs.c_str());
    // spdlog::debug("message.data[0]: {}", static_cast<const char*>(message.data[0]));
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);

    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, true); // isString=true: string in data
    } else {
        return IPCReturn(response, true); // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestFrame(int32_t frameId,
                                       int32_t prevFrameId,
                                       const std::string& clipTitle) {
    spdlog::info("ShmemIPCClient::requestFrame");
    std::string requestInfo = "frameId=" + std::to_string(frameId) + \
                              ":prevFrameId=" + std::to_string(prevFrameId) + \
                              ":clipTitle=" + clipTitle;
    void *data[] = {const_cast<void*>(static_cast<const void *>(requestInfo.c_str()))};
    size_t sizes[] = {requestInfo.size()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_FRAME),
                           key,
                           1,
                           sizes,
                           data);
    
    // spdlog::debug("message.data[0]: {}", static_cast<const char*>(message.data[0]));
    // spdlog::debug("message.data[0].size(): {}", message.header.sizes[0]);

    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        // spdlog::debug("sizeOfData: {}", response->header.sizes[0]);
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}


IPCReturn ShmemIPCClient::requestFrameGaussian(int32_t frameId,
                                               int32_t prevFrameId,
                                               const std::string& clipTitle) {
    spdlog::info("ShmemIPCClient::requestFrameGaussian");
    std::string requestInfo = "frameId=" + std::to_string(frameId) + \
                              ":prevFrameId=" + std::to_string(prevFrameId) + \
                              ":clipTitle=" + clipTitle;
    void *data[] = {const_cast<void*>(static_cast<const void *>(requestInfo.c_str()))};
    size_t sizes[] = {requestInfo.size()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_FRAME_GAUSSIAN),
                           key,
                           1,
                           sizes,
                           data);

    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        spdlog::debug("sizeOfData: {}", response->header.sizes[0]);
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestServiceGaussian(std::vector<uint8_t>& data) {
    spdlog::info("ShmemIPCClient::requestServiceGaussian");
    size_t sizes[] = {data.size()};
    void* dataPtr[] = {data.data()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_SERVICE_GAUSSIAN),
                           key,
                           1,
                           sizes,
                           dataPtr);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestMatmul(std::shared_ptr<int[]> a,
                                        std::shared_ptr<int[]> b,
                                        int size) {
    spdlog::info("ShmemIPCClient::requestMatmul");

    size_t sizes[] = {size * size * sizeof(int), size * size * sizeof(int)};
    void* data[] = {a.get(), b.get()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_MATMUL),
                           key,
                           2,
                           sizes,
                           data);
    message.header.row = size;
    message.header.col = size;
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestMatmulAsync(std::shared_ptr<int[]> a,
                                             std::shared_ptr<int[]> b,
                                             int size) {
    spdlog::info("ShmemIPCClient::requestMatmulAsync");

    size_t sizes[] = {size * size * sizeof(int), size * size * sizeof(int)};
    void* data[] = {a.get(), b.get()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_MATMUL),
                           key,
                           2,
                           sizes,
                           data,
                           false);
    message.header.row = size;
    message.header.col = size;
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestVisionTransformer(std::shared_ptr<float[]> inputTensor) {
    spdlog::info("ShmemIPCClient::requestVisionTransformer");

    int64_t *inputShape = reinterpret_cast<int64_t *>(inputTensor.get());
    size_t batchSize = inputShape[0];
    size_t inputChannels = inputShape[1];
    size_t imgSize = inputShape[2];

    size_t sizes[] = {batchSize * inputChannels * imgSize * imgSize * sizeof(float) + 8 * 4};
    void* data[] = {inputTensor.get()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_VISION_TRANSFORMER),
                           key,
                           1,
                           sizes,
                           data);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestVisionTransformerAsync(std::shared_ptr<float[]> inputTensor) {
    spdlog::info("ShmemIPCClient::requestVisionTransformerAsync");

    int64_t *inputShape = reinterpret_cast<int64_t *>(inputTensor.get());
    size_t batchSize = inputShape[0];
    size_t inputChannels = inputShape[1];
    size_t imgSize = inputShape[2];

    size_t sizes[] = {batchSize * inputChannels * imgSize * imgSize * sizeof(float) + 8 * 4};
    void* data[] = {inputTensor.get()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_VISION_TRANSFORMER),
                           key,
                           1,
                           sizes,
                           data,
                           false);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestMobileNetV2(std::shared_ptr<float[]> inputTensor) {
    spdlog::info("ShmemIPCClient::requestMobileNetV2");

    int64_t *inputShape = reinterpret_cast<int64_t *>(inputTensor.get());
    size_t batchSize = inputShape[0];
    size_t inputChannels = inputShape[1];
    size_t imgSize = inputShape[2];

    size_t sizes[] = {batchSize * inputChannels * imgSize * imgSize * sizeof(float) + 8 * 4};
    void* data[] = {inputTensor.get()};

    // return IPCReturn();
    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_MOBILENETV2),
                           key,
                           1,
                           sizes,
                           data);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestMobileNetV2Async(std::shared_ptr<float[]> inputTensor) {
    spdlog::info("ShmemIPCClient::requestMobileNetV2Async");

    int64_t *inputShape = reinterpret_cast<int64_t *>(inputTensor.get());
    size_t batchSize = inputShape[0];
    size_t inputChannels = inputShape[1];
    size_t imgSize = inputShape[2];

    size_t sizes[] = {batchSize * inputChannels * imgSize * imgSize * sizeof(float) + 8 * 4};
    void* data[] = {inputTensor.get()};

    // return IPCReturn();
    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_MOBILENETV2),
                           key,
                           1,
                           sizes,
                           data,
                           false);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestXGBoostPrediction(std::shared_ptr<float[]> rows) {
    spdlog::info("ShmemIPCClient::requestXGBoostPrediction");

    uintptr_t rawPtr = reinterpret_cast<uintptr_t>(rows.get());
    size_t *header = reinterpret_cast<size_t *>(rows.get());
    size_t numRows = header[0];
    size_t numCols = header[1];
    // size_t numRows = *reinterpret_cast<size_t *>(rawPtr);
    // size_t numCols = *reinterpret_cast<size_t *>(rawPtr + sizeof(size_t));
    size_t sizes[] = {numRows * (numCols + 1) * sizeof(float) + 2 * sizeof(size_t)};
    void* data[] = {rows.get()};

    // return IPCReturn();
    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_XGBOOST_PREDICTION),
                           key,
                           1,   // numOfData
                           sizes,
                           data,
                           true);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestPageRank(std::shared_ptr<int[]> edges) {
    spdlog::info("ShmemIPCClient::requestPageRank");

    int numNodes = edges[0];
    int numEdges = edges[1];
    size_t sizes[] = {(numEdges + 2) * sizeof(int)};
    void* data[] = {edges.get()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_PAGERANK),
                           key,
                           1,  // numOfData
                           sizes,
                           data);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestMilvusMobileNetV2(std::shared_ptr<float[]> inputTensor) {
    spdlog::info("ShmemIPCClient::requestMilvusMobileNetV2");

    int64_t *inputShape = reinterpret_cast<int64_t *>(inputTensor.get());
    size_t batchSize = inputShape[0];
    size_t inputChannels = inputShape[1];
    size_t imgSize = inputShape[2];

    size_t sizes[] = {batchSize * inputChannels * imgSize * inputShape[3] * sizeof(float) + 8 * 4};
    void* data[] = {inputTensor.get()};

    // return IPCReturn();
    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_MILVUSMOBILENETV2),
                           key,
                           1,
                           sizes,
                           data,
                           true);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestPageRankAsync(std::shared_ptr<int[]> edges) {
    spdlog::info("ShmemIPCClient::requestPageRankAsync");

    int numNodes = edges[0];
    int numEdges = edges[1];
    size_t sizes[] = {(numEdges + 2) * sizeof(int)};
    void* data[] = {edges.get()};

    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_PAGERANK),
                           key,
                           1,  // numOfData
                           sizes,
                           data,
                           false);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestMilvusMobileNetV2Async(std::shared_ptr<float[]> inputTensor) {
    spdlog::info("ShmemIPCClient::requestMilvusMobileNetV2");

    int64_t *inputShape = reinterpret_cast<int64_t *>(inputTensor.get());
    size_t batchSize = inputShape[0];
    size_t inputChannels = inputShape[1];
    size_t imgSize = inputShape[2];

    size_t sizes[] = {batchSize * inputChannels * imgSize * inputShape[3] * sizeof(float) + 8 * 4};
    void* data[] = {inputTensor.get()};

    // return IPCReturn();
    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_MILVUSMOBILENETV2),
                           key,
                           1,
                           sizes,
                           data,
                           false);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestMobileNetV2Int8(std::shared_ptr<float[]> inputTensor) {
    spdlog::info("ShmemIPCClient::requestMobileNetV2Int8");

    int64_t *inputShape = reinterpret_cast<int64_t *>(inputTensor.get());
    size_t batchSize = inputShape[0];
    size_t inputChannels = inputShape[1];
    size_t imgSize = inputShape[2];

    size_t sizes[] = {batchSize * inputChannels * imgSize * imgSize * sizeof(float) + 8 * 4};
    void* data[] = {inputTensor.get()};

    // return IPCReturn();
    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_MOBILENETV2INT8),
                           key,
                           1,
                           sizes,
                           data);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::requestMobileNetV2Int8Async(std::shared_ptr<float[]> inputTensor) {
    spdlog::info("ShmemIPCClient::requestMobileNetV2Int8Async");

    int64_t *inputShape = reinterpret_cast<int64_t *>(inputTensor.get());
    size_t batchSize = inputShape[0];
    size_t inputChannels = inputShape[1];
    size_t imgSize = inputShape[2];

    size_t sizes[] = {batchSize * inputChannels * imgSize * imgSize * sizeof(float) + 8 * 4};
    void* data[] = {inputTensor.get()};

    // return IPCReturn();
    shmem::Message message(static_cast<long>(shmem::MessageType::REQUEST_MOBILENETV2INT8),
                           key,
                           1,
                           sizes,
                           data,
                           false);
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::paramSensitivity(std::shared_ptr<int[]> input,
                                           size_t size,
                                           bool cacheTest) {
    spdlog::info("ShmemIPCClient::paramSensitivity");

    size_t sizes[] = {size};
    void* data[] = {input.get()};

    shmem::Message message(static_cast<long>(shmem::MessageType::PARAM_SENSITIVITY),
                           key,
                           1,  // numOfData
                           sizes,
                           data);
    message.header.cacheTest = cacheTest; // Set cache test flag if needed
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}

IPCReturn ShmemIPCClient::paramSensitivityAsync(std::shared_ptr<int[]> input,
                                                size_t size,
                                                bool cacheTest) {
    spdlog::info("ShmemIPCClient::paramSensitivityAsync");

    size_t sizes[] = {size};
    void* data[] = {input.get()};

    shmem::Message message(static_cast<long>(shmem::MessageType::PARAM_SENSITIVITY),
                           key,
                           1,  // numOfData
                           sizes,
                           data,
                           false);
    message.header.cacheTest = cacheTest; // Set cache test flag if needed
    
    std::shared_ptr<shmem::Message> response = client_->ipc(message);
    if (response->status.returnCode == static_cast<int32_t>(shmem::ReturnCode::OK)) {
        return IPCReturn(response, false); // isString=false: binary in data
    } else {
        return IPCReturn(response, true);  // isString=true: string in data
    }
}