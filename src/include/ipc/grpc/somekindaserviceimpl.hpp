#include <any>
#include <chrono>
#include <grpcpp/grpcpp.h>
#include "proto/somekindaservice.grpc.pb.h"
#include "ipc/configs.hpp"
#include "ipc/ipc_server.hpp"
#include "misc/streaming.hpp"

class SomeKindaServiceImpl final : public SomeKindaService::Service {
    grpc::Status Echo(grpc::ServerContext* context, const EchoRequest* request, EchoResponse* response) override {
        auto start = std::chrono::steady_clock::now();
        response->set_message(request->message());
        auto end = std::chrono::steady_clock::now();
        int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        fprintf(stderr, "[results/handling_time/echo/grpc] %ld\n", diff);
        return grpc::Status::OK;
    }
    grpc::Status Nop(grpc::ServerContext* context, const NopRequest* request, NopResponse* response) override {
        response->set_message("Hello Ben Kenobi!");
        return grpc::Status::OK;
    }

    grpc::Status Configure(grpc::ServerContext* context, const ConfigureRequest* request, ConfigureResponse* response) override {
        ConfigsForServer configs(request->configurations());
        std::unordered_map<std::string, std::any> configsMap = configs.getConfigs();
        configsMap["messageProgress"] = -1;
        auto& globalConfigs = gRPCServer::getInstance()->configurations;
        globalConfigs[request->key()] = configsMap;

        std::string command;
        try {
            command = std::any_cast<std::string>(configsMap["command"]);
        } catch (const std::bad_any_cast& e) {
            response->set_key(request->key());
            response->set_returncode(1);
            response->set_results("command not found");
            return grpc::Status(grpc::INVALID_ARGUMENT, "Invalid command provided");
        }
        if (command == "streaming") {
            uint32_t connectionId = request->key();
            response->set_key(connectionId);
            response->set_returncode(0);
            std::string clipTitle;
            try {
                clipTitle = std::any_cast<std::string>(configsMap["clipTitle"]);
            } catch (const std::bad_any_cast& e) {
                response->set_key(request->key());
                response->set_returncode(1);
                response->set_results("bad_any_cast: " + std::string(e.what()));
                spdlog::error("bad_any_cast: {}", e.what());
                return grpc::Status(grpc::INVALID_ARGUMENT, "Invalid clipTitle provided");
            }
            std::string stringConfig("command=streaming:clipTitle=" + 
                                    clipTitle +
                                    ":totalNumMessages=" + 
                                    std::to_string(service::Streaming::getTotalNumMessages(clipTitle)) +
                                    ":messageProgress=" + 
                                    std::to_string(-1));
            // spdlog::debug("stringConfig: {}", stringConfig);

            response->set_results(stringConfig);
        } else {
            response->set_key(request->key());
            response->set_returncode(1);
            response->set_results("unknown command:" + \
                                    std::any_cast<std::string>(configsMap["command"]));
            return grpc::Status(grpc::INVALID_ARGUMENT, "Invalid command provided");
        }
        
        return grpc::Status::OK;
    }

    grpc::Status RequestFrame(grpc::ServerContext* context, const RequestFrameRequest* request, RequestFrameResponse* response) override {
        // Todo
        response->set_key(request->key());
    
        auto& configs = gRPCServer::getInstance()->configurations;
        int32_t requestedFrameId = request->frameid();
        int32_t prevFrameId = request->prevframeid();
        std::string clipTitle = request->cliptitle();
    
        try {
            // spdlog::debug("requestedFrameId: {}", requestedFrameId);
            // spdlog::debug("clipTitle: {}", clipTitle);
            // spdlog::debug("prevFrameId: {}", prevFrameId);
            // spdlog::debug("configs[request->key()][clipTitle]: {}", std::any_cast<std::string>(configs[request->key()]["clipTitle"]));
            // spdlog::debug("configs[request->key()][messageProgress]: {}", std::any_cast<int>(configs[request->key()]["messageProgress"]));
    
            assert(clipTitle == std::any_cast<std::string>(configs[request->key()]["clipTitle"]));
            assert(prevFrameId == std::any_cast<int32_t>(configs[request->key()]["messageProgress"]));
        } catch (const std::bad_any_cast& e) {
            spdlog::error("Bad any_cast: {}", e.what());
            // Handle the error appropriately, e.g., set default values or return an error status
            return grpc::Status(grpc::StatusCode::INTERNAL, "Bad any_cast: " + std::string(e.what()));
        }
    
        configs[request->key()]["messageProgress"] = requestedFrameId;
        // spdlog::debug("messageProgress: {}", std::any_cast<int32_t>(configs[request->key()]["messageProgress"]));
    
        auto start = std::chrono::steady_clock::now();
        cv::Mat cvFrame = service::Streaming::getFrame(clipTitle, requestedFrameId);
        // std::vector<uint8_t> frame(cvFrame.data, cvFrame.data + cvFrame.total() * cvFrame.channels());
        std::vector<uint8_t> frame;
        cv::imencode(".jpg", cvFrame, frame);
        spdlog::debug("frame.size(): {}", frame.size());
    
        response->set_frame(frame.data(), frame.size());
        response->set_returncode(0);
        response->set_results("OK");
        response->set_cliptitle(request->cliptitle());
        auto end = std::chrono::steady_clock::now();
        int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        fprintf(stderr, "[results/handling_time/request_frame/grpc] %ld\n", diff);
        return grpc::Status::OK;
    }
    grpc::Status RequestFrameGaussian(grpc::ServerContext* context, const RequestFrameRequest* request, RequestFrameResponse* response) override {
        spdlog::debug("RequestFrameGaussian");
        response->set_key(request->key());

        auto& configs = gRPCServer::getInstance()->configurations;
        int32_t requestedFrameId = request->frameid();
        int32_t prevFrameId = request->prevframeid();
        std::string clipTitle = request->cliptitle();

        // spdlog::debug("requestedFrameId: {}", requestedFrameId);
        // spdlog::debug("clipTitle: {}", clipTitle);
        // spdlog::debug("prevFrameId: {}", prevFrameId);
        // spdlog::debug("configs[request->key()][clipTitle]: {}", std::any_cast<std::string>(configs[request->key()]["clipTitle"]));
        // spdlog::debug("configs[request->key()][messageProgress]: {}", std::any_cast<int>(configs[request->key()]["messageProgress"]));

        assert(clipTitle == std::any_cast<std::string>(configs[request->key()]["clipTitle"]));
        assert(prevFrameId == std::any_cast<int32_t>(configs[request->key()]["messageProgress"]));

        configs[request->key()]["messageProgress"] = requestedFrameId;
        // spdlog::debug("messageProgress: {}", std::any_cast<int32_t>(configs[request->key()]["messageProgress"]));

        auto start = std::chrono::steady_clock::now();
        cv::Mat cvFrame = service::Streaming::getFrame(clipTitle, requestedFrameId);
        cv::Mat gaussianFrame = service::ImageKernel::gaussianBlur(cvFrame);
        std::vector<uint8_t> frame;
        cv::imencode(".jpg", gaussianFrame, frame);
        // cv::Mat grayScaleFrame = service::ImageKernel::grayScale(gaussianFrame);
        // std::vector<uint8_t> frame(grayScaleFrame.data, grayScaleFrame.data + grayScaleFrame.total() * grayScaleFrame.channels());

        spdlog::debug("gaussianFrame.total(): {}", gaussianFrame.total());
        // spdlog::debug("grayScaleFrame.total(): {}", grayScaleFrame.total());
        spdlog::debug("frame.size(): {}", frame.size());

        response->set_frame(frame.data(), frame.size());
        response->set_returncode(0);
        response->set_results("OK");
        response->set_cliptitle(request->cliptitle());
        auto end = std::chrono::steady_clock::now();
        int64_t diff = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        fprintf(stderr, "[results/handling_time/request_frame_gaussian/grpc] %ld\n", diff);
        return grpc::Status::OK;
    }

};