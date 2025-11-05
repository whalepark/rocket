#ifndef IPC_SERVER_HPP
#define IPC_SERVER_HPP

#include <memory>
#include <string>
#include <cstdio>
#include <csignal>
#include <unordered_map>
#include <any>
#include <grpcpp/grpcpp.h>
#include <papi.h>
// #include "ipc/grpc/somekindaserviceimpl.hpp"
#include "ipc/shmem_server.hpp"
#include "spdlog/spdlog.h"
#include "profile/mem_op.h"
#include "profile/profiler.hpp"

class SomeKindaServiceImpl;

class IPCServerBase {
public:
    IPCServerBase() = default;
    virtual ~IPCServerBase() noexcept = default;

    virtual void start() = 0;
    virtual void config(const std::string& command) = 0;
    std::unordered_map<int32_t, std::unordered_map<std::string, std::any>> configurations;
    
    static int eventSet;
    static std::vector<int> papiEvents;
    static std::vector<long long> papiCounters;
    
    static int startPapi() {
        // eventSet = PAPI_NULL;
        papiEvents.assign({ PAPI_L3_TCA, PAPI_L3_TCM });
        papiCounters.assign({0, 0});

        if (PAPI_library_init(PAPI_VER_CURRENT) != PAPI_VER_CURRENT) {
            spdlog::error("PAPI library init error!");
            return 1;
        }

        if (PAPI_create_eventset(&eventSet) != PAPI_OK) {
            spdlog::error("PAPI create event set error!");
            return 1;
        }
        for (int i = 0; i < papiEvents.size(); i++) {
            if (PAPI_add_event(eventSet, papiEvents[i]) != PAPI_OK) {
                spdlog::error("PAPI add event error! i={}, papi_event={:x}", i, papiEvents[i]);
                return 1;
            }
        }
        if (PAPI_start(eventSet) != PAPI_OK) {
            spdlog::error("PAPI start error!");
            return 1;
        }
        return 0;
    }

    static int stopPapi() {
        if (PAPI_stop(eventSet, papiCounters.data()) != PAPI_OK) {
            spdlog::error("PAPI stop error!");
            return 1;
        }
        if (PAPI_cleanup_eventset(eventSet) != PAPI_OK) {
            spdlog::error("PAPI cleanup event set error!");
            return 1;
        }
        return 0;
    }
};

class gRPCServer final : public IPCServerBase {
public:
    static const std::string defaultAddress;
    static gRPCServer * instance;

    gRPCServer(bool memoryPinned = false);
    ~gRPCServer() noexcept override;

    gRPCServer(const gRPCServer& other) = delete;
    gRPCServer(gRPCServer&& other) = delete;
    
    gRPCServer& operator=(const gRPCServer& other) = delete;
    gRPCServer& operator=(gRPCServer&& other) = delete;

    // Todo: move this to cpp
    // Todo: add this to shmemserver too
    // hand this over to threadpool too

    void start() override;
    void config(const std::string& command) override;
    static void sigtermHandler(int signum) {
        if (instance->server) {
            profile::Profiler profiler("grpc", "server");
            std::vector<profile::Counters>& counters = *profile::Profiler::getCounters();

            profiler.init(counters);
            profiler.values();
            profiler.print();
            
            // // instance->server->Shutdown();
            // // instance->server.reset();
            // if (PAPI_stop(eventSet, papiCounters.data()) != PAPI_OK) {
            //     spdlog::error("PAPI stop error!");
            //     // return 1;
            // }
            // if (PAPI_cleanup_eventset(eventSet) != PAPI_OK) {
            //     spdlog::error("PAPI cleanup event set error!");
            //     // return 1;
            // }
            stopPapi();
            fprintf(stderr, "[results/L3_TCA/client/grpc] %lld\n", papiCounters[0]);
            fprintf(stderr, "[results/L3_TCM/client/grpc] %lld\n", papiCounters[1]);
        }
        std::exit(signum);
    }

    static gRPCServer* getInstance() {
        if (instance == nullptr) {
            instance = new gRPCServer();
        }
        return instance;
    }

private:
    std::string serverAddress;
    std::unique_ptr<grpc::Server> server;
    SomeKindaServiceImpl* service;
    bool memoryPinned;
};

class ShmemIPCServer final : public IPCServerBase {
public:
    static const key_t defaultKey;
    static ShmemIPCServer * instance;

    ShmemIPCServer(bool memoryPinned = false);
    ~ShmemIPCServer() noexcept override;

    ShmemIPCServer(const ShmemIPCServer& other) = delete;
    ShmemIPCServer(ShmemIPCServer&& other) = delete;

    ShmemIPCServer& operator=(const ShmemIPCServer& other) = delete;
    ShmemIPCServer& operator=(ShmemIPCServer&& other) = delete;

    void start() override;
    void config(const std::string& command) override;
    static void sigtermHandler(int signum);

    static ShmemIPCServer* getInstance() {
        if (instance == nullptr) {
            instance = new ShmemIPCServer();
        }
        return instance;
    }

private:
    key_t key;
    std::unique_ptr<shmem::Server> server;
    bool memoryPinned;
};

std::unique_ptr<IPCServerBase> create_server_object(const std::string& IPCType, bool memoryPinned = false);

#endif // IPC_SERVER_HPP