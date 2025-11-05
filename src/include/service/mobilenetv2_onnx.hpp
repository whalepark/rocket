#ifndef MOBILENETV2_HPP
#define MOBILENETV2_HPP

#include <string>
#include <vector>
#include <memory>
#include <chrono>
#include <onnxruntime_cxx_api.h>
#include "spdlog/spdlog.h"
#include "misc/constants.h"

namespace service {

class MobileNetV2 {
public:
    MobileNetV2(const std::string& modelName) {
        if (modelName == "mobilenet_v2.onnx") {
            this->modelName = modelName;
            env = std::make_shared<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "MobileNetV2");

            // sessionOptions = Ort::SessionOptions();
            // modelPath = std::string(RESOURCES_DIR) + "/" + modelName;
            // session = Ort::Session(env, modelPath.c_str(), sessionOptions);
            sessionOptions = std::make_shared<Ort::SessionOptions>();
            modelPath = std::string(RESOURCES_DIR) + "/" + modelName;
            session = std::make_shared<Ort::Session>(*env, modelPath.c_str(), *sessionOptions);

            spdlog::info("Model loaded: {}", modelName);
            // memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            memoryInfo = std::make_shared<Ort::MemoryInfo>(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault));
        } else {
            spdlog::error("Unknown model: {}", modelName);
        }
    }

    ~MobileNetV2() {
        spdlog::info("Destroying MobileNetV2");
        session.reset();
    }

    int run(float *inputTensorValues,
             size_t inputSize,
             int64_t *inputShape,
             size_t inputShapeSize,
             float *outputTensorValues,
             int64_t *outputShape) {
        spdlog::info("Running MobileNetV2");
        std::chrono::high_resolution_clock::time_point start, mid, end;
        start = std::chrono::high_resolution_clock::now();

        if (inputSize != inputShape[0] * inputShape[1] * inputShape[2] * inputShape[3]) {
            spdlog::error("Input size does not match the shape: ({}, {}, {}, {}), {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3], inputSize);
            return -1;
        }

        Ort::Value inputTensor = Ort::Value::CreateTensor<float>(*memoryInfo, inputTensorValues, inputSize, inputShape, inputShapeSize);

        static const char* inputNames[] = {"input"};
        static const char* outputNames[] = {"output"};

        auto outputTensors = session->Run(Ort::RunOptions{nullptr}, inputNames, &inputTensor, 1, outputNames, 1);

        auto outputShapeVector = outputTensors[0].GetTensorTypeAndShapeInfo().GetShape();
        outputShape[0] = outputShapeVector[0];
        outputShape[1] = outputShapeVector[1];

        auto* rawOutput = outputTensors[0].GetTensorMutableData<float>();
        size_t outputSize = outputShapeVector[0] * outputShapeVector[1] * sizeof(float);

        mid = std::chrono::high_resolution_clock::now();

        memcpy(outputTensorValues, rawOutput, outputSize);
        
        end = std::chrono::high_resolution_clock::now();
        fprintf(stderr, "[result/mobilenetv2/e2e] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
        fprintf(stderr, "[result/mobilenetv2/inference] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(mid - start).count());
        fprintf(stderr, "[result/mobilenetv2/copy] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - mid).count());
        return 0;
    }
private:
    std::string modelName;
    std::string modelPath;
    std::shared_ptr<Ort::MemoryInfo> memoryInfo;
    std::shared_ptr<Ort::Env> env;
    std::shared_ptr<Ort::Session> session;
    std::shared_ptr<Ort::SessionOptions> sessionOptions;
};

}   // namespace service

#endif // MOBILENETV2_HPP