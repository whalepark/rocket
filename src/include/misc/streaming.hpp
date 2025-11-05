#ifndef STREAMING_HPP
#define STREAMING_HPP

#include <filesystem>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <numeric>
#include <memory>
#include <sys/resource.h>
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/videoio.hpp>
#include <opencv2/opencv.hpp>
#include "spdlog/spdlog.h"
#include "misc/constants.h"

class Serialization {
public:
    // static cv::Mat deserializeFrame(const std::vector<uint8_t>& payload) {
    //     cv::Mat frame;
    //     frame = cv::imdecode(payload, cv::IMREAD_COLOR);
    //     return frame;
    // }

    static cv::Mat deserializeFrame(void * payload, size_t size) {
        cv::Mat frame(1, size, CV_8UC1, payload);
        frame = cv::imdecode(frame, cv::IMREAD_COLOR);
        return frame;
    }

    static std::vector<uint8_t> serializeFrame(const cv::Mat& frame) {
        std::vector<uint8_t> payload;
        cv::imencode(".jpg", frame, payload);
        return payload;
    }
};

namespace service {

class Streaming {
public:
    static int getTotalNumMessages(const std::string& clipTitle) {
        auto clips = std::filesystem::directory_iterator(VIDEO_CLIP_DIR);
        for (const auto& clip : clips) {
            if (clip.path().filename() == clipTitle) {
                cv::VideoCapture cap(clip.path().string());
                if (!cap.isOpened()) {
                    spdlog::error("Error: Unable to open file {}", clip.path().string());
                    return -1;
                }

                int totalFrames = cap.get(cv::CAP_PROP_FRAME_COUNT);
                spdlog::info("Total Frames: {}", totalFrames);
                return totalFrames;
            }

        }
        spdlog::error("Clip not found");
        spdlog::debug("Clip Title: {}", clipTitle);
        spdlog::debug("Clip Path: {}", std::string(VIDEO_CLIP_DIR) + "/" + clipTitle);
        return -1;
    }

    static int 
    getTotalNumMessages(cv::VideoCapture* cap) {
        if (!cap->isOpened()) {
            spdlog::error("Error: this cap is not opened");
            return -1;
        }

        int totalFrames = cap->get(cv::CAP_PROP_FRAME_COUNT);
        spdlog::info("Total Frames: {}", totalFrames);
        return totalFrames;
    }

    static std::shared_ptr<cv::VideoCapture>
    getVideoCapture(const std::string& clipTitle) {
        auto cap = std::make_shared<cv::VideoCapture>(std::string(VIDEO_CLIP_DIR) + "/" + clipTitle);
        if (!cap->isOpened()) {
            spdlog::error("Error: Unable to open file {}", \
                          std::string(VIDEO_CLIP_DIR) + "/" + clipTitle);
            return nullptr;
        }
        // cap->set(cv::CAP_PROP_N_THREADS, numThreads); // *****
        cap->set(cv::CAP_PROP_POS_FRAMES, 0);
        return cap;
    }

    static cv::Mat getFrame(const std::string& clipTitle, int frameId) {
        cv::VideoCapture cap(std::string(VIDEO_CLIP_DIR) + "/" + clipTitle);
        if (!cap.isOpened()) {
            spdlog::error("Error: Unable to open file {}", \
                          std::string(VIDEO_CLIP_DIR) + "/" + clipTitle);
            return cv::Mat();
            // return std::vector<uint8_t>();
        }

        cap.set(cv::CAP_PROP_POS_FRAMES, frameId);
        cv::Mat frame;
        cap.read(frame);
        return frame;
    }

    // *****
    static void printUsageDiff(const struct rusage& startUsage, const struct rusage& endUsage) {
        long userTimeSec = endUsage.ru_utime.tv_sec - startUsage.ru_utime.tv_sec;
        long userTimeUsec = endUsage.ru_utime.tv_usec - startUsage.ru_utime.tv_usec;
        long sysTimeSec = endUsage.ru_stime.tv_sec - startUsage.ru_stime.tv_sec;
        long sysTimeUsec = endUsage.ru_stime.tv_usec - startUsage.ru_stime.tv_usec;

        // Handle carry for microseconds if negative
        if (userTimeUsec < 0) {
            userTimeUsec += 1000000;
            userTimeSec -= 1;
        }
        if (sysTimeUsec < 0) {
            sysTimeUsec += 1000000;
            sysTimeSec -= 1;
        }

        long userTimeMs = userTimeSec * 1000 + userTimeUsec / 1000; // Convert to milliseconds
        long sysTimeMs = sysTimeSec * 1000 + sysTimeUsec / 1000; // Convert to milliseconds

        printf("user_time=%ld ms\n", userTimeMs);
        printf("system_time=%ld ms\n", sysTimeMs);
        printf("minor_page_faults=%ld\n", endUsage.ru_minflt - startUsage.ru_minflt);
        printf("major_page_faults=%ld\n", endUsage.ru_majflt - startUsage.ru_majflt);
        printf("max_rss=%ld kB\n", endUsage.ru_maxrss);
    }

    static cv::Mat getFrame(cv::VideoCapture* cap, int frameId) {
        struct rusage usageStart, usageEnd;
        if (!cap->isOpened()) {
            spdlog::error("Error: this cap is not opened");
            return cv::Mat();
        }
        cap->set(cv::CAP_PROP_POS_FRAMES, frameId);

        cv::Mat frame;
        cap->read(frame);
        return frame;
    }

    static cv::Mat getFrame(cv::VideoCapture* cap) {
        if (!cap->isOpened()) {
            spdlog::error("Error: this cap is not opened");
            return cv::Mat();
        }
        cv::Mat frame;
        cap->read(frame);
        return frame;
    }

    static cv::Mat getFrameOnMemory(const std::string& clipTitle, int frameId) {
        cv::VideoCapture cap(std::string(RAMFS_DIR) + "/video_clips/" + clipTitle);
        // spdlog::info("Opening file {}", std::string(RAMFS_DIR) + "/video_clips/" + clipTitle);
        if (!cap.isOpened()) {
            spdlog::error("Error: Unable to open file {}", \
                          std::string(RAMFS_DIR) + "/video_clips/" + clipTitle);
            return cv::Mat();
            // return std::vector<uint8_t>();
        }

        cap.set(cv::CAP_PROP_POS_FRAMES, frameId);
        cv::Mat frame;
        cap.read(frame);
        return frame;
    }
    
};  // class Streaming

class ImageKernel {
public:
    static cv::Mat gaussianBlur(const cv::Mat& frame, int kernelSize = 15, int sigma = 0) {
        cv::Mat result;
        cv::GaussianBlur(frame, result, cv::Size(kernelSize, kernelSize), sigma);
        return result;
    }

    static cv::Mat grayScale(const cv::Mat& frame) {
        cv::Mat result;
        cv::cvtColor(frame, result, cv::COLOR_BGR2GRAY);
        return result;
    }
};  // class ImageKernel

class Compute {
public:
    static std::shared_ptr<int[]> generateMatrixInt(const int size) {
        std::shared_ptr<int[]> matrix(new int[size * size], std::default_delete<int[]>());
        for (int i = 0; i < size * size; i++) {
            matrix[i] = std::rand();
            // matrix[i] = 0x1004;
        }
        return matrix;
    }

    static std::shared_ptr<float[]> generateMatrixFloat(const int size) {
        std::shared_ptr<float[]> matrix(new float[size * size], std::default_delete<float[]>());
        for (int i = 0; i < size * size; i++) {
            matrix[i] = static_cast<float>(std::rand());
        }
        return matrix;
    }

    static std::shared_ptr<int[]> generateRandomNumber(const int size) {
        std::shared_ptr<int[]> data(new int[size], std::default_delete<int[]>());
        for (int i = 0; i < size; i++) {
            data[i] = std::rand();
        }
        return data;
    }

    static void generateRandomNumber(const int size, int * data) {
        for (int i = 0; i < size; i++) {
            data[i] = std::rand();
        }
    }

    static std::shared_ptr<int[]> matmulInt(const int * a, const int * b, const unsigned int row) {
        std::shared_ptr<int[]> c(new int[row * row], std::default_delete<int[]>());
        int stride = 4;
        if (row > 1024) {
            stride = row / 1024;
        }

        stride = 16;
        for (unsigned int i = 0; i < row; i+=stride) {
            for (unsigned int j = 0; j < row; j+=stride) {
                c[i * row + j] = 0;
                for (unsigned int k = 0; k < row; k+=stride) {
                    c[i * row + j] += a[i * row + k] * b[k * row + j];
                }
            }
        }
        return c;
    }

    static std::shared_ptr<int[]> addMatrices(int * a, int * b, const unsigned int row) {
        std::shared_ptr<int[]> c(new int[row * row], std::default_delete<int[]>());
        for (unsigned int i = 0; i < row; i++) {
            for (unsigned int j = 0; j < row; j++) {
                c[i * row + j] = a[i * row + j] + b[i * row + j];
            }
        }
        return c;
    }


    static std::vector<std::vector<float>> softmax(const float* input, int batch_size, int num_classes, bool backgroundClass = false) {
        std::vector<std::vector<float>> softmax_values(batch_size);
        int effective_class = num_classes;
        for (int i = 0; i < batch_size; ++i) {

            const float* batch_ptr = input + i * num_classes;
            if (backgroundClass) {
                batch_ptr += 1;
                effective_class -= 1;
            }
            float max_value = *std::max_element(batch_ptr, batch_ptr + effective_class);

            std::vector<float> exp_values;
            float sum_exp = 0.0;
            for (int j = 0; j < effective_class; ++j) {
                exp_values.push_back(std::exp(batch_ptr[j] - max_value));
                sum_exp += exp_values[j];
            }

            for (int j = 0; j < effective_class; j++) {
                softmax_values[i].push_back(exp_values[j] / sum_exp);
            }

            for (int j = 0; j < effective_class; j++) {
                softmax_values[i].push_back(exp_values[j] / sum_exp);
            }
        }
        return softmax_values;
    }

    static std::vector<int> argmax(const std::vector<std::vector<float>>& input, int axis) {
        std::vector<int> argmax_values;

        if (axis == 0) {
            for (size_t i = 0; i < input[0].size(); ++i) {
                std::vector<float> column;
                for (size_t j = 0; j < input.size(); ++j) {
                    column.push_back(input[j][i]);
                }
                auto max_it = std::max_element(column.begin(), column.end());
                int max_index = std::distance(column.begin(), max_it);
                argmax_values.push_back(max_index);
            }
            return argmax_values;
        } else if (axis == 1) {
            for (const auto& row : input) {
                auto max_it = std::max_element(row.begin(), row.end());
                int max_index = std::distance(row.begin(), max_it);
                argmax_values.push_back(max_index);
            }
            return argmax_values;
        } else {
            throw std::invalid_argument("Invalid axis value");
        }
    }

}; // class Compute


}   // namespace service
#endif // STREAMING_HPP
