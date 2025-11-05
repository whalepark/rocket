#ifndef XGBOOST_HPP
#define XGBOOST_HPP

#include <string>
#include <vector>
#include <memory>
#include <chrono>
#include "spdlog/spdlog.h"
#include "misc/constants.h"
#include <xgboost/c_api.h>

namespace service {

struct DataRow {
    // std::vector<float> features; // 30 features
    float features[30];
    int target;                  // target value: 0 or 1
};    

class XGBoost {
public:
    XGBoost() {
        // if (modelName == "mobilenet_v2.onnx") {
        //     this->modelName = modelName;
        //     env = std::make_shared<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "XGBoost");

        //     // sessionOptions = Ort::SessionOptions();
        //     // modelPath = std::string(RESOURCES_DIR) + "/" + modelName;
        //     // session = Ort::Session(env, modelPath.c_str(), sessionOptions);
        //     sessionOptions = std::make_shared<Ort::SessionOptions>();
        //     modelPath = std::string(RESOURCES_DIR) + "/" + modelName;
        //     session = std::make_shared<Ort::Session>(*env, modelPath.c_str(), *sessionOptions);

        //     spdlog::info("Model loaded: {}", modelName);
        //     // memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        //     memoryInfo = std::make_shared<Ort::MemoryInfo>(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault));
        // } else {
        //     spdlog::error("Unknown model: {}", modelName);
        // }
        modelName = "xgboost-breastcancer.model";
        modelPath = std::string(RESOURCES_DIR) + "/" + modelName;

        int status;
        status = XGBoosterCreate(nullptr, 0, &booster);
        if (status != 0) {
            spdlog::error("Error creating booster");
            return;
        }

        status = XGBoosterLoadModel(booster, modelPath.c_str());
        if (status != 0) {
            spdlog::error("Error loading model");
            XGBoosterFree(booster);
            return;
        }

    }

    ~XGBoost() {
        spdlog::info("Destroying XGBoost");
        XGBoosterFree(booster);
    }

    int run(size_t numRows, size_t numCols, float *input, float *output) {
        spdlog::info("Running XGBoost");
        std::chrono::high_resolution_clock::time_point start, mid, end;
        DataRow *data = reinterpret_cast<DataRow *>(input);
        start = std::chrono::high_resolution_clock::now();
        mid = std::chrono::high_resolution_clock::now();
        // std::vector<float> predictions;
        // float *predictions = output;

    
        // 전체 데이터를 한 번에 DMatrix로 생성 (numRows x 30)
        DMatrixHandle dmatrix;
        int status = XGDMatrixCreateFromMat(input, numRows, 30, -1, &dmatrix);
        if (status != 0) {
            spdlog::error("Error creating DMatrix for all rows");
            return status;
        }
        
        const float* out_result;
        bst_ulong out_len;
        status = XGBoosterPredict(booster, dmatrix, 0, 0, 0, &out_len, &out_result);
        if (status != 0) {
            spdlog::error("Error during batch prediction");
            XGDMatrixFree(dmatrix);
            return status;
        }
        
        // 예측 결과 복사 (각 행에 해당하는 예측값)
        for (size_t i = 0; i < numRows; i++) {
            output[i] = out_result[i];
        }
        XGDMatrixFree(dmatrix);
        
        end = std::chrono::high_resolution_clock::now();

        fprintf(stderr, "[result/xgboost/e2e] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
        fprintf(stderr, "[result/xgboost/inference] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(mid - start).count());
        fprintf(stderr, "[result/xgboost/copy] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - mid).count());
        return 0;
    }
private:
    std::string modelName;
    std::string modelPath;

    BoosterHandle booster;

};

}   // namespace service

#endif // XGBOOST_HPP