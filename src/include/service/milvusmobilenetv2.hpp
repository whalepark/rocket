#ifndef MILVUSMOBILENETV2_HPP
#define MILVUSMOBILENETV2_HPP

#include <string>
#include <vector>
#include <memory>
#include <chrono>
#include <onnxruntime_cxx_api.h>
#include "spdlog/spdlog.h"
#include "misc/constants.h"
#include "misc/streaming.hpp"

#include "milvus/MilvusClient.h"
#include "milvus/types/CollectionSchema.h"

namespace service {

class MilvusMobileNetV2 {
public:
    MilvusMobileNetV2(const std::string& modelName) {
        if (modelName == "mobilenet_v2_embeddings.onnx") {
            this->modelName = modelName;
            env = std::make_shared<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "MilvusMobileNetV2");

            // sessionOptions = Ort::SessionOptions();
            // modelPath = std::string(RESOURCES_DIR) + "/" + modelName;
            // session = Ort::Session(env, modelPath.c_str(), sessionOptions);
            sessionOptions = std::make_shared<Ort::SessionOptions>();
            modelPath = std::string(RESOURCES_DIR) + "/" + modelName;
            session = std::make_shared<Ort::Session>(*env, modelPath.c_str(), *sessionOptions);

            spdlog::info("Model loaded: {}", modelName);
            // memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            memoryInfo = std::make_shared<Ort::MemoryInfo>(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault));

            client = milvus::MilvusClient::Create();

            milvus::ConnectParam connect_param{"localhost", 19530};
            auto status = client->Connect(connect_param);
            CheckStatus("Failed to connect milvus server:", status);
            spdlog::info("Connect to milvus server.");

            status = client->LoadCollection(collection_name);
            CheckStatus("Failed to load collection:", status);
            spdlog::info("Loaded table : {}\n", collection_name);

        } else {
            spdlog::error("Unknown model: {}", modelName);
        }
    }

    ~MilvusMobileNetV2() {
        spdlog::info("Destroying MilvusMobileNetV2");
        session.reset();
    }

    int run(float *inputTensorValues,
             size_t inputSize,
             int64_t *inputShape,
             size_t inputShapeSize,
             float *outputTensorValues,
             int64_t *outputShape) {
        
        spdlog::info("Running MilvusMobileNetV2"); 
        spdlog::debug("Running MilvusMobileNetV2, which is reading at {} and will write at {}",static_cast<const void*>(inputTensorValues), static_cast<const void*>(outputTensorValues));
        std::chrono::high_resolution_clock::time_point start, mid, end, DBlookupdone, actualWorkEnd;
        start = std::chrono::high_resolution_clock::now();

        if (inputSize != inputShape[0] * inputShape[1] * inputShape[2] * inputShape[3]) {
            spdlog::error("Input size does not match the shape: ({}, {}, {}, {}), {}", inputShape[0], inputShape[1], inputShape[2], inputShape[3], inputSize);
            return -1;
        }

        // Ort::Value inputTensor = Ort::Value::CreateTensor<float>(*memoryInfo, inputTensorValues, inputSize, inputShape, inputShapeSize);

        // static const char* inputNames[] = {"input"};
        // static const char* outputNames[] = {"output"};

        // auto outputTensors = session->Run(Ort::RunOptions{nullptr}, inputNames, &inputTensor, 1, outputNames, 1);

        // auto outputShapeVector = outputTensors[0].GetTensorTypeAndShapeInfo().GetShape();
        // outputShape[0] = outputShapeVector[0];
        // outputShape[1] = outputShapeVector[1];

        // auto* rawOutput = outputTensors[0].GetTensorMutableData<float>();
        

        // int64_t outputBatchSize = outputShapeVector[0];
        // int64_t embeddingDim = outputShapeVector[1];
        
        // // std::cout << "Batch size is " << outputBatchSize << std::endl;
        // // std::cout << "Embedding Dim is " << embeddingDim << std::endl;

        // spdlog::info("Batch size is {} ", outputBatchSize);
        // spdlog::info("Embedding Dim is {} ", embeddingDim);

        // mid = std::chrono::high_resolution_clock::now();
        
        // std::vector<std::vector<float>> embedding(outputBatchSize, std::vector<float>(embeddingDim));

        // // Traverse and print the embeddings
        // for (int64_t i = 0; i < outputBatchSize; ++i) {
        //     // std::cout << "Embedding for item " << i << ": [";
        //     for (int64_t j = 0; j < embeddingDim; ++j) {
        //         embedding[i][j] = rawOutput[i * embeddingDim + j];
        //         // std::cout << rawOutput[i * embeddingDim + j];
        //         // if (j < embeddingDim - 1) std::cout << ", ";
        //     }
        //     // std::cout << "]" << std::endl;
        // }

        int64_t batchSize = inputShape[0];
        int64_t embeddingDim = inputShape[3]; // shape is [batch, 1, 1, embeddingDim]
    
        std::vector<std::vector<float>> embedding(batchSize, std::vector<float>(embeddingDim));
    
        for (int64_t i = 0; i < batchSize; ++i) {
            for (int64_t j = 0; j < embeddingDim; ++j) {
                embedding[i][j] = inputTensorValues[i * embeddingDim + j];
            }
        }

        int64_t outputBatchSize = batchSize;

        int similarImagesPerImage = 3;
        int imgSize = 224*224*3;
        
        //size_t outputSize = outputBatchSize * 256 * 4 ; //256 is max file length. Same as outputSize = outputBatchSize * (256/sizeof(float)) * 4 * sizeof(float); 
        
        size_t rawOutputSize = outputBatchSize * similarImagesPerImage * imgSize * sizeof(float);
        auto* rawOutput =  new float[rawOutputSize/sizeof(float)]; 
        
        milvus::SearchArguments arguments{};

        arguments.SetCollectionName(collection_name);
        arguments.SetTopK(similarImagesPerImage);
        arguments.AddOutputField(field_file_name);
        auto status = arguments.SetMetricType(milvus::MetricType::IP);
        CheckStatus("Failed to set Metric Type to IP:", status);
        
        for(int elem = 0; elem <outputBatchSize; elem++) {
            // Once we get the embeddings, we search the closest vector embedding from the database.
            status = arguments.AddTargetVector("vector", embedding[elem]);
            CheckStatus("Failed to add Target Vector:", status);
        }

        status = arguments.SetGuaranteeTimestamp(milvus::GuaranteeEventuallyTs()); //Faster but no consistency guarantee
        CheckStatus("Failed to set GuaranteeTimestamp:", status);

        milvus::SearchResults search_results{};
        status = client->Search(arguments, search_results);
        CheckStatus("Failed to search:", status);
        // spdlog::info("Successfully searched for elem {} out of {}", elem, outputBatchSize);
        
        DBlookupdone = std::chrono::high_resolution_clock::now();

        spdlog::info("Number of returned results element: {}", search_results.Results().size());

        for (int elem=0; elem<search_results.Results().size(); elem++) {
            auto& result = search_results.Results()[elem];
            auto& ids = result.Ids().IntIDArray();
            // std::cout<<"Size of ids is"<<ids.size()<<std::endl;
            auto& distances = result.Scores();
            // std::cout<<"Size of distances is"<<ids.size()<<std::endl;
            if (ids.size() != distances.size()) {
                spdlog::error("Illegal result!\n");
                continue;
            }

            // std::cout<<"Before extracting filename field"<<std::endl;
            auto filename_field = result.OutputField(field_file_name);

            milvus::VarCharFieldDataPtr filename_field_ptr = std::static_pointer_cast<milvus::VarCharFieldData>(filename_field);
            auto& filename_data = filename_field_ptr->Data();
            // std::cout<<"Size of filename data is "<<filename_data.size()<<std::endl;

            for (size_t i = 0; i < ids.size(); ++i) {
                spdlog::info("ID: {} \tDistance: {} \tFilename: {} \n", ids[i], distances[i], filename_data[i]);
                std::vector<float> inputImage = preprocess_image(filename_data[i]);
                std::copy(inputImage.begin(), inputImage.end(), rawOutput + (elem * similarImagesPerImage *  imgSize) + (i*imgSize));

                // std::memcpy(reinterpret_cast<char*>(rawOutput + (elem * 256 * 4 / sizeof(float)) + i*256/sizeof(float) ),filename_data[i].c_str(), filename_data[i].size() + 1 );
                // std::memcpy(reinterpret_cast<char*>(rawOutput + (elem * 256 * 4 / sizeof(float)) + i*256/sizeof(float) ),filename_data[i].c_str(), filename_data[i].size() + 1 );
                //We need to divide by sizeof float because of how addition in pointer arithmetic works.
            }
            spdlog::info("\n");
        }
        actualWorkEnd = std::chrono::high_resolution_clock::now();

        //Change output size before returning
        outputShape[0] = outputBatchSize;
        outputShape[1] = rawOutputSize/sizeof(float);
        spdlog::debug("Requesting to send {} bytes from server", rawOutputSize);

        spdlog::debug("Server is sending outputBatchSize {} and rawOutputSize/sizeofFloat {} at address ", outputBatchSize, rawOutputSize/sizeof(float), static_cast<const void*>(outputTensorValues));

        // spdlog::debug("at raw ptr address {:p}",outputTensorValues);
        memcpy(outputTensorValues, rawOutput, rawOutputSize);
        delete[] rawOutput;
        
        end = std::chrono::high_resolution_clock::now();
        fprintf(stderr, "[result/milvus_mobilenetv2/e2e] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
        fprintf(stderr, "[result/milvus_mobilenetv2/inference] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(start - start).count());
        fprintf(stderr, "[result/milvus_mobilenetv2/DBlookup] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(DBlookupdone - start).count());
        fprintf(stderr, "[result/milvus_mobilenetv2/copy] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - DBlookupdone).count());
        fprintf(stderr, "[result/milvus_mobilenetv2/actualWorkDone] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(actualWorkEnd - start).count());
        return 0;
    }
private:
    std::string modelName;
    std::shared_ptr<milvus::MilvusClient> client;
    std::string modelPath;
    std::shared_ptr<Ort::MemoryInfo> memoryInfo;
    std::shared_ptr<Ort::Env> env;
    std::shared_ptr<Ort::Session> session;
    std::shared_ptr<Ort::SessionOptions> sessionOptions;
    const std::string collection_name = "MobileNetV2Database"; //Prepopulated Database of vector embeddings
    const std::string field_file_name = "filename";

    void CheckStatus(std::string&& prefix, const milvus::Status& status) {
        if (!status.IsOk()) {
            spdlog::error("{} {}\n", prefix, status.Message());
            exit(1);
        }
    }


    std::vector<float> preprocess_image(const std::string& image_path) {
        cv::Mat img = cv::imread(image_path);
        cv::resize(img, img, cv::Size(224, 224));
        cv::cvtColor(img, img, cv::COLOR_BGR2RGB);

        img.convertTo(img, CV_32F, 1.0 / 255.0);

        std::vector<float> mean = {0.485, 0.456, 0.406};
        std::vector<float> std = {0.229, 0.224, 0.225};

        std::vector<float> img_data(img.total() * img.channels());
        int index = 0;
        for (int c = 0; c < 3; ++c) {
            for (int h = 0; h < img.rows; ++h) {
                for (int w = 0; w < img.cols; ++w) {
                    img_data[index] = (img.at<cv::Vec3f>(h, w)[c] - mean[c]) / std[c];  
                    ++index;
                }
            }
        }

        return img_data;
    }

};


}   // namespace service

#endif // MILVUSMOBILENETV2_HPP