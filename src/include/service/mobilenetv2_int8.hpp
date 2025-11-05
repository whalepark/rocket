#ifndef MOBILENETV2_INT8_HPP
#define MOBILENETV2_INT8_HPP

#include <string>
#include <vector>
#include <memory>
#include <chrono>
#include <atomic>
#include <openvino/openvino.hpp>
#include "spdlog/spdlog.h"
#include "misc/constants.h"

namespace service {
class MobileNetV2Int8 {
public:
MobileNetV2Int8(const std::string& bin) {
        if (bin == "models/mobilenetv2_int8.bin") {
            std::string xml = "models/mobilenetv2_int8.xml";
            this->modelName = bin;
            auto model = core.read_model(std::string(RESOURCES_DIR) + "/" + xml);
            compiled_model = core.compile_model(model, "CPU");
            // infer_request = compiled_model.create_infer_request();
            for (int i = 0; i < pool_size_; ++i) {
                infer_requests_.push_back(compiled_model.create_infer_request());
            }
        } else {
            spdlog::error("Unknown model: {}", bin);
        }
    }

    ~MobileNetV2Int8() {
        spdlog::info("Destroying MobileNetV2Int8");
    }

    int run(float *inputTensorValues,
             size_t inputSize,
             int64_t *inputShape,
             size_t inputShapeSize,
             float *outputTensorValues,
             int64_t *outputShape) {
        spdlog::info("Running MobileNetV2Int8");
        std::chrono::high_resolution_clock::time_point start, mid, end;
        start = std::chrono::high_resolution_clock::now();

        if (inputSize != inputShape[0] * inputShape[1] * inputShape[2] * inputShape[3]) {
            spdlog::error("Input size does not match the shape: ({}, {}, {}, {}), {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3], inputSize);
            return -1;
        }

        ov::InferRequest& infer_request = getInferRequest();
        auto input_tensor = infer_request.get_input_tensor(0);
        std::memcpy(input_tensor.data(), inputTensorValues, inputSize * sizeof(float));
        infer_request.infer();

        ov::Tensor output_tensor = infer_request.get_output_tensor(0);
        const float* output_data = output_tensor.data<float>();
        size_t output_size = output_tensor.get_size();

        auto output_shape = output_tensor.get_shape();
        outputShape[0] = output_shape[0];  // batch size
        outputShape[1] = output_shape[1];  // number of classes

        mid = std::chrono::high_resolution_clock::now();

        std::memcpy(outputTensorValues, output_data, output_size * sizeof(float));
        
        end = std::chrono::high_resolution_clock::now();
        fprintf(stderr, "[result/mobilenetv2/e2e] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
        fprintf(stderr, "[result/mobilenetv2/inference] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(mid - start).count());
        fprintf(stderr, "[result/mobilenetv2/copy] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - mid).count());
        return 0;
    }
private:
    std::string modelName;
    std::string modelPath;
    ov::Core core;
    ov::CompiledModel compiled_model;
    std::vector<ov::InferRequest> infer_requests_;
    std::atomic<uint64_t> counter_{0};

    static constexpr size_t pool_size_ = 4; // Number of infer requests in the pool

    ov::InferRequest& getInferRequest() {
        // atomic 카운터를 1 증가시키고, 그 값으로 풀 크기를 나눈 나머지를 인덱스로 사용
        uint64_t idx = counter_++ % pool_size_; // Use pool_size_ instead of infer_requests_.size()
        return infer_requests_[idx];
    }

};

}   // namespace service

#endif // MOBILENETV2_INT8_HPP