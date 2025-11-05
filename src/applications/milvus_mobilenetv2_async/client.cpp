#include <iostream>
#include <memory>
#include <string>
#include <algorithm>
#include <cstdio>
#include <chrono>
#include <vector>
#include <random>
#include <ctime>
#include <cstdlib>
#include <sstream>
#include <unordered_map>
#include <any>
#include <future>
#include <time.h>
#include <unistd.h>

#include <nlohmann/json.hpp>
#include "spdlog/spdlog.h"
#include "ipc/ipc_client.hpp"
#include "profile/profiler.hpp"
#include "ipc/configs.hpp"
#include <onnxruntime_cxx_api.h>

#include "misc/constants.h"
#include "misc/utils.hpp"
#include "misc/streaming.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

std::vector<float> preprocess_image(const std::string& image_path);
void save_normalized_image(const std::vector<float>& img_data, const std::string& save_path);

int main(int argc, char* argv[]) {
    std::string IPCType(argv[1]);
    int totalNumMessages;
    if (argc >= 3) {
        totalNumMessages = std::stoi(argv[2]);
    } else {
        totalNumMessages = 10; // Default value
    }

    size_t sizes[] = {shmem::Constants::MAX_SIZE_OF_DATA, shmem::Constants::MAX_SIZE_OF_DATA};
    size_t numSizes = sizeof(sizes) / sizeof(sizes[0]);

    bool memoryPinned = true;
    auto client = create_client_object(IPCType, memoryPinned, numSizes, sizes); // IPCType, memoryPinned, size of each buffer, number of buffers

    std::string datasetPath = std::string(RESOURCES_DIR) + "/dataset/val2017";
    int batchSize = 200;
    int inputSize = 224; //Input size is good and valid for MobileNetV2 model
    const int img_size = 224 * 224 * 3;

    std::vector<std::string> imageFiles;
    size_t prev = 0;
    while (imageFiles.size() < batchSize * totalNumMessages) {
        for (const auto& entry : fs::directory_iterator(datasetPath)) {
            if (entry.path().extension() == ".jpg" || entry.path().extension() == ".png") {
                imageFiles.push_back(entry.path().string());
                if (imageFiles.size() >= batchSize * totalNumMessages) break;  // n개의 파일만 읽기
            }
        }
        if (imageFiles.size() == prev) throw std::runtime_error("No matching images found in directory.");
        prev = imageFiles.size();
    }

    spdlog::info("Input tensor size: {}" , batchSize * 3 * inputSize * inputSize * sizeof(float));

    std::shared_ptr<float[]> inputTensor(new float[batchSize * 3 * inputSize * inputSize + 8]);
    int64_t inputShape[] = {batchSize, 3, inputSize, inputSize};  

    std::vector<int> jobIds;
    std::future<IPCReturn> futureReply;
    IPCReturn prevReply;

    //Prep ONNX runtime variables
    std::shared_ptr<Ort::Session> session;
    std::shared_ptr<Ort::Env> env;
    std::string modelPath;
    std::shared_ptr<Ort::SessionOptions> sessionOptions;

    env = std::make_shared<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "MilvusMobileNetV2");
    sessionOptions = std::make_shared<Ort::SessionOptions>();
    modelPath = std::string(RESOURCES_DIR) +  "/" +  "mobilenet_v2_embeddings.onnx";
    session = std::make_shared<Ort::Session>(*env, modelPath.c_str(), *sessionOptions);

    static const char* inputNames[] = {"input"};
    static const char* outputNames[] = {"output"};
    std::shared_ptr<Ort::MemoryInfo> memoryInfo;
    memoryInfo = std::make_shared<Ort::MemoryInfo>(Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault));

    std::shared_ptr<float[]> inputEmbeddingTensor;
    
    //Start the requests
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < totalNumMessages; i++) {
        auto preProcessStart = std::chrono::high_resolution_clock::now();
        int64_t* inputTensorPtr = reinterpret_cast<int64_t*>(inputTensor.get());
        inputTensorPtr[0] = inputShape[0];
        inputTensorPtr[1] = inputShape[1];
        inputTensorPtr[2] = inputShape[2];
        inputTensorPtr[3] = inputShape[3];

        size_t startIdx = i * batchSize;
        size_t endIdx = std::min(startIdx + batchSize, imageFiles.size());

        for (size_t j = startIdx; j < endIdx; ++j) {
            const std::string& imageFile = imageFiles[j];
            // spdlog::info("Processing image: {}", imageFile);
            std::vector<float> inputImage = preprocess_image(imageFile);
            std::copy(inputImage.begin(), inputImage.end(), inputTensor.get() + 8 + (j - startIdx) * inputImage.size());
        }
        
        //Get vector embeddings for this batch of images
        float *inputTensorValues = inputTensor.get();

        Ort::Value ortInputTensor = Ort::Value::CreateTensor<float>(*memoryInfo, inputTensorValues, (batchSize * img_size) , inputShape, 4);
        auto outputTensors = session->Run(Ort::RunOptions{nullptr}, inputNames, &ortInputTensor, 1, outputNames, 1);

        auto outputShapeVector = outputTensors[0].GetTensorTypeAndShapeInfo().GetShape();

        int64_t outputBatchSize = outputShapeVector[0];
        int64_t embeddingDim = outputShapeVector[1];
        
        spdlog::info("Batch size is {}", outputBatchSize);
        spdlog::info("Embedding Dim is {}", embeddingDim);
        
        auto* rawOutput = outputTensors[0].GetTensorMutableData<float>();
        // Traverse and log the embeddings

        inputEmbeddingTensor.reset(new float[outputBatchSize * embeddingDim + 8]);
        int64_t inputEmbeddingShape[] = {outputBatchSize, 1, 1, embeddingDim};  

        std::vector<std::vector<float>> embedding(outputBatchSize, std::vector<float>(embeddingDim));

        int64_t* inputEmbeddingTensorPtr = reinterpret_cast<int64_t*>(inputEmbeddingTensor.get());
        inputEmbeddingTensorPtr[0] = inputEmbeddingShape[0];
        inputEmbeddingTensorPtr[1] = inputEmbeddingShape[1];
        inputEmbeddingTensorPtr[2] = inputEmbeddingShape[2];
        inputEmbeddingTensorPtr[3] = inputEmbeddingShape[3];

        float* inputEmbDataPtr = inputEmbeddingTensor.get() + 8;

        for (int64_t i = 0; i < outputBatchSize; ++i) {
            for (int64_t j = 0; j < embeddingDim; ++j) {
                inputEmbDataPtr[i*embeddingDim + j] = rawOutput[i * embeddingDim + j];
            }
        }
        auto preProcessEnd = std::chrono::high_resolution_clock::now();

        if (i > 0) {
            prevReply = futureReply.get();
        }

        auto ipcStart = std::chrono::high_resolution_clock::now();
        futureReply = std::async(std::launch::async, 
                                &IPCClientBase::requestMilvusMobileNetV2, 
                                client.get(),
                                inputEmbeddingTensor);
        auto ipcEnd = std::chrono::high_resolution_clock::now();

        if (i == 0) {
            continue;
        } else {
            if (prevReply.returnCode != 0) {
                spdlog::error("Error code returned from requestMilvusMobileNetV2");
                break;
            }
        }
        int64_t *outputShape = reinterpret_cast<int64_t *>(prevReply.data[0]);
        float *output = reinterpret_cast<float *>(outputShape + 2);
        int64_t finalOutputBatchSize = outputShape[0];

        auto postProcessStart = std::chrono::high_resolution_clock::now();

        std::string save_path;
        int similarImagesPerImage = 3;

        for(int elem = 0; elem<finalOutputBatchSize; elem++) {
            std::string full_image_path = imageFiles[i * batchSize + elem];
            std::string orig_filename = fs::path(full_image_path).filename(); //Extract the actual name

            spdlog::info("For image {}, closest {} image files are saved with names:", orig_filename , similarImagesPerImage);
            for(int j=0;j<similarImagesPerImage;j++) {
                save_path = std::string(RESOURCES_DIR) + "/responseImages/" + orig_filename + "_" + std::to_string(j) + ".jpg";
                
                float *img_ptr = output + (elem * similarImagesPerImage * img_size) + (j*img_size);

                std::vector<float> img_data(img_ptr, img_ptr + img_size); 

                save_normalized_image(img_data, save_path);
                spdlog::info("{}\n",save_path);
            }
        }

        auto postProcessEnd = std::chrono::high_resolution_clock::now();

        int64_t ipcDiff = std::chrono::duration_cast<std::chrono::microseconds>(ipcEnd - ipcStart).count();
        int64_t postProcess = std::chrono::duration_cast<std::chrono::microseconds>(postProcessEnd - postProcessStart).count();
        int64_t preProcess = std::chrono::duration_cast<std::chrono::microseconds>(preProcessEnd - preProcessStart).count();
        fprintf(stderr, "[results/preprocess_time/client/%s] %ld\n", IPCType.c_str(), preProcess);
        fprintf(stderr, "[results/handling_time/client/%s] %ld\n", IPCType.c_str(), ipcDiff);
        fprintf(stderr, "[results/postprocess_time/client/%s] %ld\n", IPCType.c_str(), postProcess);
    }

    auto end = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
    fprintf(stderr, "[results/total_time/client/%s] %ld\n", IPCType.c_str(), elapsed);

    fflush(stdout);
    fflush(stderr);
    return 0;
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


void save_normalized_image(const std::vector<float>& img_data, const std::string& save_path) {
    int height = 224, width = 224, channels = 3;
    cv::Mat img(height, width, CV_32FC3);

    int idx = 0;
    for (int c = 0; c < channels; ++c) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                img.at<cv::Vec3f>(y, x)[c] = img_data[idx++];
            }
        }
    }

    // De-normalize
    std::vector<float> mean = {0.485f, 0.456f, 0.406f};
    std::vector<float> std = {0.229f, 0.224f, 0.225f};

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            cv::Vec3f& pixel = img.at<cv::Vec3f>(y, x);
            for (int c = 0; c < 3; ++c) {
                pixel[c] = pixel[c] * std[c] + mean[c]; // de-normalize
            }
        }
    }

    // Clamp and convert
    cv::threshold(img, img, 0.0, 0.0, cv::THRESH_TOZERO);
    cv::threshold(img, img, 1.0, 1.0, cv::THRESH_TRUNC);
    cv::cvtColor(img, img, cv::COLOR_RGB2BGR);
    img *= 255.0f;
    img.convertTo(img, CV_8UC3);
    cv::imwrite(save_path, img);
}
