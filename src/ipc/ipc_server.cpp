#include <iostream>
#include <memory>
#include <string>
#include <cstdio>
#include <csignal>
#include <sys/mman.h>
#include <papi.h>

#include "ipc/ipc_server.hpp"
#include "proto/somekindaservice.pb.h"
#include "proto/somekindaservice.grpc.pb.h"
#include "ipc/grpc/somekindaserviceimpl.hpp"
#include "spdlog/spdlog.h"

std::unique_ptr<IPCServerBase> create_server_object(const std::string& IPCType, bool memoryPinned) {
    if (IPCType == "grpc") {
        return std::make_unique<gRPCServer>(memoryPinned);
    } else if (IPCType == "shmem") {
        return std::make_unique<ShmemIPCServer>(memoryPinned);
    } else {
        throw std::runtime_error("Unknown IPC type");
    }
}

const std::string gRPCServer::defaultAddress = "0.0.0.0:50051";
const key_t ShmemIPCServer::defaultKey = 0x0131;

gRPCServer * gRPCServer::instance = nullptr;
ShmemIPCServer * ShmemIPCServer::instance = nullptr;

int IPCServerBase::eventSet = PAPI_NULL;
std::vector<int> IPCServerBase::papiEvents;
std::vector<long long> IPCServerBase::papiCounters;

gRPCServer::gRPCServer(bool memoryPinned) : serverAddress(defaultAddress) {
    grpc::ServerBuilder builder;
    service = new SomeKindaServiceImpl();
    builder.SetMaxSendMessageSize(shmem::Constants::MAX_SIZE_OF_DATA+512);
    builder.SetMaxReceiveMessageSize(shmem::Constants::MAX_SIZE_OF_DATA+512);
    builder.AddListeningPort(serverAddress, grpc::InsecureServerCredentials());
    builder.SetDefaultCompressionAlgorithm(GRPC_COMPRESS_NONE);
    builder.RegisterService(service);
    server = builder.BuildAndStart();
    std::signal(SIGTERM, gRPCServer::sigtermHandler);
    this->memoryPinned = memoryPinned;
    if (memoryPinned) {
        spdlog::info("Memory pinned");
        mlockall(MCL_FUTURE);
    }
    gRPCServer::instance = this;

    // startPapi();
}

gRPCServer::~gRPCServer() noexcept {
    server->Shutdown();
    server->Wait();
    delete service;
}

void gRPCServer::start() {
    fprintf(stderr, "Server listening on %s\n", serverAddress.c_str());
    server->Wait();
}

void gRPCServer::config(const std::string& command) {
    if (command == "vit") {
        // configurations["command"] = command;
        spdlog::warn("Not Implemented: Configuring for VIT");
    } else {
        spdlog::error("Unknown command: {}", command);
    }
}

ShmemIPCServer::ShmemIPCServer(bool memoryPinned) : key(defaultKey) {
    int numThreads = 4;
    server = std::make_unique<shmem::Server>(key, memoryPinned, numThreads);
    std::signal(SIGTERM, ShmemIPCServer::sigtermHandler);
    std::signal(SIGINT, ShmemIPCServer::sigtermHandler);
    this->memoryPinned = memoryPinned;
    ShmemIPCServer::instance = this;

    // startPapi();
}

ShmemIPCServer::~ShmemIPCServer() noexcept {

}

void ShmemIPCServer::config(const std::string& command) {
    if (command == "vit") {
        if (server->config(command)) {
            spdlog::error("Failed to configure for VIT");
        }
    } else if (command == "mobilenetv2") {
        if (server->config(command)) {
            spdlog::error("Failed to configure for MobileNetV2");
        }
    } else if (command == "xgboost") {
        if (server->config(command)) {
            spdlog::error("Failed to configure for XGBoost");
        }
    } else if (command == "boostgl") {
        if (server->config(command)) {
            spdlog::error("Failed to configure for BoostGL");
        }
    } else if (command == "milvus_mobilenetv2") {
        if (server->config(command)) {
            spdlog::error("Failed to configure for Milvus_mobilenetv2");
        }
    } else if (command == "mobilenetv2-int8") {
        if (server->config(command)) {
            spdlog::error("Failed to configure for MobileNetV2 Int8");
        }
    } else if (command == "param-sens") {
        if (server->config(command)) {
            spdlog::error("Failed to configure for Param Sensitivity");
        }         
    } else {
        spdlog::error("Unknown command: {}", command);
    }
}

void ShmemIPCServer::start() {
    fprintf(stderr, "Server listening on %d\n", key);
    server->Wait();
}

void ShmemIPCServer::sigtermHandler(int signum) {
    spdlog::info("SIGTERM received\n");
    if (instance->server) {
        // if (PAPI_stop(eventSet, papiCounters.data()) != PAPI_OK) {
        //     spdlog::error("PAPI stop error!");
        //     // return 1;
        // }
        // if (PAPI_cleanup_eventset(eventSet) != PAPI_OK) {
        //     spdlog::error("PAPI cleanup event set error!");
        //     // return 1;
        // }
        // stopPapi();
        // fprintf(stderr, "[results/L3_TCA/client/shmem] %lld\n", papiCounters[0]);
        // fprintf(stderr, "[results/L3_TCM/client/shmem] %lld\n", papiCounters[1]);
        // fprintf(stderr, "[results/shmem/server/up_time(msec)] %lld\n", instance->server->getUpTime());
        // fprintf(stderr, "[results/shmem/server/numrequests] %d\n", instance->server->getNumRequests());

        fprintf(stderr, "[results/server/uptime] %ld\n", instance->server->getEffectiveUpTime());
        fprintf(stderr, "[results/server/request_count] %d\n", instance->server->getRequestCount());
        fprintf(stderr, "[results/server/image_count] %d\n", instance->server->getImageCount());
        instance->server.reset();
    }
    std::exit(signum);
    // raise(SIGINT);
    // exit(0);
}