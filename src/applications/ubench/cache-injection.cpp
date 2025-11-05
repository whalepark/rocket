#include <iostream>
#include <chrono>
#include <thread>
#include <vector>
#include <cstring>
#include <cmath>
#include <stdexcept>
extern "C" {
    #include <papi.h>
}

#include "spdlog/spdlog.h"
#include "misc/dsa.hpp"

enum class Mode {
    CPU,
    DSA_NoCacheInjection,
    DSA_WithCacheInjection
};

struct Metrics {
    double copyLatencyMean;
    double copyLatencyStd;
    double postOpLatencyMean;
    double postOpLatencyStd;
    double llcMissesMean;
    double llcMissesStd;
    double llcAccessesMean;
    double llcAccessesStd;
    double totInstructionsMean;
    double totInstructionsStd;
    double totCyclesMean;
    double totCyclesStd;
};

//////////////////////////////
// 복사 함수들
//////////////////////////////

// 일반 memcpy를 통한 복사
inline void copy_cpu(const char* src, char* dst, size_t size) {
    memcpy(dst, src, size);
}

// DSA 사용 (캐시 인젝션 없이)
// 실제 DSA 명령어가 있다면 해당 부분을 대체하세요.
inline void copy_dsa_no_cache_injection(const char* src, char* dst, size_t size) {
    DSA & dsa = DSA::getInstance();
    dsa.memcpy(dst, src, size, false);
}

// DSA 사용 (캐시 인젝션 포함)
// 실제 DSA의 캐시 인젝션 기능이 있다면 해당 부분을 대체하세요.
inline void copy_dsa_with_cache_injection(const char* src, char* dst, size_t size) {
    DSA & dsa = DSA::getInstance();
    dsa.memcpy(dst, src, size, true);
}

// 후속 연산 예제: 복사된 버퍼의 모든 바이트 합산
// void post_copy_operation(const char* data, size_t size, volatile long &result) {
//     long sum = 0;
//     for (size_t i = 0; i < size; i++) {
//         sum += data[i];
//     }
//     result = sum;
// }
// void post_copy_operation(const char* data, size_t size, volatile long &result) {
//     const size_t windowSize = 64 * 1024; // 64KB: L1/L2 캐시 크기에 맞춘 윈도우
//     size_t effectiveSize = (size < windowSize) ? size : windowSize;
//     long sum = 0;
//     const int repetitions = 100; // 같은 데이터를 반복해서 읽음
//     for (int rep = 0; rep < repetitions; rep++) {
//         for (size_t i = 0; i < effectiveSize; i++) {
//             sum += data[i];
//         }
//     }
//     result = sum;
// }
// void post_copy_operation(const char* data, size_t size, volatile long &result) {
//     long sum = 0;
//     const int reps = 10;
//     // 작업 집합 크기를 LLC에 맞춰 256KB 정도로 설정 (시스템에 따라 조정 가능)
//     size_t workingSetSize = std::min(size, static_cast<size_t>(30 * 1024 * 1024));
//     // 각 반복마다 다른 오프셋에서 작업 집합을 읽어 캐시 재사용 효과를 유도
//     for (int rep = 0; rep < reps; rep++) {
//         // 반복마다 시작 오프셋을 변경 (예: 4KB씩 이동)
//         size_t offset = (rep * 4096) % (size - workingSetSize + 1);
//         for (size_t i = 0; i < workingSetSize; i++) {
//             sum += data[offset + i];
//         }
//     }
//     result = sum;
// }

// void post_copy_operation(const char* data, size_t size, volatile long &result) {
//     long sum = 0;
//     // LLC가 60MB인 시스템에서, working set은 그 1/3인 20MB 정도로 설정
//     const size_t workingSetSize = std::min(size, static_cast<size_t>(1 * 1024 * 1024));
//     const size_t stride = 64; // 캐시라인 크기(64바이트)

//     // 무작위 접근을 위한 인덱스 벡터 생성 (스트라이드 단위)
//     std::vector<size_t> indices;
//     for (size_t i = 0; i < workingSetSize; i += stride) {
//         indices.push_back(i);
//     }
//     // 인덱스를 섞어 순차적 접근에 의한 프리패칭 효과를 줄임
//     std::random_shuffle(indices.begin(), indices.end());

//     // 무작위 접근하여 합산 (첫 번째 접근이면 캐시 미스, injection된 경우 hit가 발생할 것)
//     for (auto idx : indices) {
//         sum += data[idx];
//     }
//     result = sum;
// }
//////// imple 3
// void post_copy_operation(const char* data, size_t size, volatile long &result) {
//     // LLC 60MB에서 1/3 크기인 20MB working set 사용
//     size_t workingSetSize = std::min(size, static_cast<size_t>(20 * 1024 * 1024));
//     // 메모리 접근 stride (예: 128바이트 단위)
//     const size_t stride = 128;
//     // working set을 반복 재사용할 횟수 (모든 모드에서 동일)
//     const int iterations = 10;

//     double acc = 0.0;
//     for (int iter = 0; iter < iterations; iter++) {
//         for (size_t i = 0; i < workingSetSize; i += stride) {
//             // 간단한 산술 연산: 각 요소에 대해 간단한 가중치 곱셈 및 상수 더하기
//             // (data[i]는 'a'로 초기화되어 있으므로, (data[i]-'a')는 0)
//             // 실제 효과를 위해서는 data의 초기값을 다양하게 채워야 할 수 있음
//             acc += (data[i] - 'a' + 1) * (i % 256) + 0.1;
//         }
//     }
//     result = static_cast<long>(acc);
// }
//////// imple 4
void post_copy_operation(const char* data, size_t size, volatile long &result) {
    // LLC 60MB에서 1/3 크기인 20MB working set 사용
    size_t workingSetSize = std::min(size, static_cast<size_t>(60 * 1024 * 1024));
    // size_t workingSetSize = std::min(size, static_cast<size_t>(256 * 1024));
    // 메모리 접근 stride (예: 128바이트 단위)
    // const size_t stride = 128;
    // Define a random stride between a minimum and maximum value
    const size_t minStride = 256;  // Minimum stride is one cache line
    const size_t maxStride = 8192; // Maximum stride
    // Generate a random stride value for this iteration
    std::srand(1989); // Seed for reproducibility
    const size_t stride = minStride + (std::rand() % (maxStride - minStride + 1));
    // working set을 반복 재사용할 횟수 (모든 모드에서 동일)
    const int iterations = 10;

    // for (size_t i = 0; i < workingSetSize; i += stride) {
    //     __builtin_prefetch(&data[i], 0, 3);
    // }

    double acc = 0.0;
    for (int iter = 0; iter < iterations; iter++) {
        for (size_t i = 0; i < workingSetSize; i += stride) {
            // 간단한 산술 연산: 각 요소에 대해 간단한 가중치 곱셈 및 상수 더하기
            // (data[i]는 'a'로 초기화되어 있으므로, (data[i]-'a')는 0)
            // 실제 효과를 위해서는 data의 초기값을 다양하게 채워야 할 수 있음
            acc += (data[i] - 'a' + 1) * (i % 256) + 0.1;
        }
    }
    result = static_cast<long>(acc);
}


//////////////////////////////
// 헬퍼 함수: 평균과 표준편차 계산
//////////////////////////////
void compute_mean_std(const std::vector<double>& values, double &mean, double &stddev) {
    double sum = 0.0;
    for (auto v : values) sum += v;
    mean = sum / values.size();

    double variance = 0.0;
    for (auto v : values) variance += (v - mean) * (v - mean);
    variance /= values.size();
    stddev = std::sqrt(variance);
}

//////////////////////////////
// 워커 함수: NUM_ITERATIONS번 반복하여 측정
//////////////////////////////
void worker(Mode mode, size_t bufferSize, Metrics &metrics) {
    const int NUM_ITERATIONS = 10;
    // 각 반복마다 측정한 값을 저장할 벡터들
    std::vector<double> copyLatencies, opLatencies, llcMissesVec, llcAccessesVec, totInstructionsVec, totCyclesVec;
    volatile long postResult = 0; // 후속 연산 결과 (최종 합산 값; 측정용)

    // 반복 측정
    for (int iter = 0; iter < NUM_ITERATIONS; iter++) {
        // 버퍼 준비 (매 반복마다 새로 할당)
        std::vector<char> src(bufferSize, 'a');
        std::vector<char> dst(bufferSize, 0);

        // dst 버퍼에 대한 순차 접근 힌트 제공
        madvise(dst.data(), bufferSize, MADV_SEQUENTIAL);

        // PAPI 이벤트: LLC 미스, LLC 접근, 총 명령어, 총 사이클
        int eventSet = PAPI_NULL;
        if (PAPI_create_eventset(&eventSet) != PAPI_OK) {
            spdlog::error("PAPI create event set error!");
            throw std::runtime_error("PAPI create event set error!");
        }
        
        int events[4] = { PAPI_L3_TCM, PAPI_L3_TCA, PAPI_TOT_INS, PAPI_TOT_CYC };
        for (int i = 0; i < 4; i++) {
            if (PAPI_add_event(eventSet, events[i]) != PAPI_OK) {
                spdlog::error("PAPI add event error for event: {}", events[i]);
                throw std::runtime_error("PAPI add event error!");
            }
        }
        
        // 복사 작업 측정
        auto copy_start = std::chrono::high_resolution_clock::now();
        switch (mode) {
            case Mode::CPU:
                copy_cpu(src.data(), dst.data(), bufferSize);
                break;
            case Mode::DSA_NoCacheInjection:
                copy_dsa_no_cache_injection(src.data(), dst.data(), bufferSize);
                break;
            case Mode::DSA_WithCacheInjection:
                copy_dsa_with_cache_injection(src.data(), dst.data(), bufferSize);
                break;
        }
        auto copy_end = std::chrono::high_resolution_clock::now();
        long long copyLatency = std::chrono::duration_cast<std::chrono::microseconds>(copy_end - copy_start).count();
        copyLatencies.push_back(static_cast<double>(copyLatency));
        
        if (PAPI_start(eventSet) != PAPI_OK) {
            spdlog::error("PAPI start error!");
            throw std::runtime_error("PAPI start error!");
        }
        // 후속 연산 측정
        auto op_start = std::chrono::high_resolution_clock::now();
        post_copy_operation(dst.data(), bufferSize, postResult);
        auto op_end = std::chrono::high_resolution_clock::now();
        long long opLatency = std::chrono::duration_cast<std::chrono::microseconds>(op_end - op_start).count();
        opLatencies.push_back(static_cast<double>(opLatency));

        // PAPI 종료 및 측정값 획득
        long long papi_values[4];
        if(PAPI_stop(eventSet, papi_values) != PAPI_OK) {
            spdlog::error("PAPI stop error!");
            throw std::runtime_error("PAPI stop error!");
        }
        if (PAPI_read(eventSet, papi_values) != PAPI_OK) {
            spdlog::error("PAPI read error!");
            throw std::runtime_error("PAPI read error!");
        }
        if (PAPI_cleanup_eventset(eventSet) != PAPI_OK) {
            spdlog::error("PAPI cleanup event set error!");
            throw std::runtime_error("PAPI cleanup event set error!");
        }
        if (PAPI_destroy_eventset(&eventSet) != PAPI_OK) {
            spdlog::error("PAPI destroy event set error!");
            throw std::runtime_error("PAPI destroy event set error!");
        }

        // 측정값 저장
        llcMissesVec.push_back(static_cast<double>(papi_values[0]));
        llcAccessesVec.push_back(static_cast<double>(papi_values[1]));
        totInstructionsVec.push_back(static_cast<double>(papi_values[2]));
        totCyclesVec.push_back(static_cast<double>(papi_values[3]));
    }

    // 평균 및 표준편차 계산 후 metrics 구조체에 저장
    compute_mean_std(copyLatencies, metrics.copyLatencyMean, metrics.copyLatencyStd);
    compute_mean_std(opLatencies, metrics.postOpLatencyMean, metrics.postOpLatencyStd);
    compute_mean_std(llcMissesVec, metrics.llcMissesMean, metrics.llcMissesStd);
    compute_mean_std(llcAccessesVec, metrics.llcAccessesMean, metrics.llcAccessesStd);
    compute_mean_std(totInstructionsVec, metrics.totInstructionsMean, metrics.totInstructionsStd);
    compute_mean_std(totCyclesVec, metrics.totCyclesMean, metrics.totCyclesStd);
}

//////////////////////////////
// 멀티스레드 결과 종합을 위한 헬퍼 함수
//////////////////////////////
Metrics aggregateMetrics(const std::vector<Metrics>& metricsArr) {
    Metrics aggregated{};
    std::vector<double> copyMeans, opMeans, llcMissesMeans, llcAccessesMeans, totInstructionsMeans, totCyclesMeans;
    for (const auto &m : metricsArr) {
        copyMeans.push_back(m.copyLatencyMean);
        opMeans.push_back(m.postOpLatencyMean);
        llcMissesMeans.push_back(m.llcMissesMean);
        llcAccessesMeans.push_back(m.llcAccessesMean);
        totInstructionsMeans.push_back(m.totInstructionsMean);
        totCyclesMeans.push_back(m.totCyclesMean);
    }
    compute_mean_std(copyMeans, aggregated.copyLatencyMean, aggregated.copyLatencyStd);
    compute_mean_std(opMeans, aggregated.postOpLatencyMean, aggregated.postOpLatencyStd);
    compute_mean_std(llcMissesMeans, aggregated.llcMissesMean, aggregated.llcMissesStd);
    compute_mean_std(llcAccessesMeans, aggregated.llcAccessesMean, aggregated.llcAccessesStd);
    compute_mean_std(totInstructionsMeans, aggregated.totInstructionsMean, aggregated.totInstructionsStd);
    compute_mean_std(totCyclesMeans, aggregated.totCyclesMean, aggregated.totCyclesStd);
    return aggregated;
}

//////////////////////////////
// 메인 함수
//////////////////////////////
int main() {
    // PAPI 초기화
    int papi_ret = PAPI_library_init(PAPI_VER_CURRENT);
    if (papi_ret != PAPI_VER_CURRENT) {
        spdlog::error("PAPI library init error!");
        return -1;
    }

    // 100MB 버퍼 크기
    size_t bufferSize = 80 * 1024 * 1024;

    // 스레드 구성: 적은 스레드 (1개), 많은 스레드 (예: 4개)
    int fewThreads = 1;
    int manyThreads = 4;

    DSA & dsa = DSA::getInstance();
    if (dsa.init()) {
        spdlog::error("DSA init failed");
        return 1;
    } else {
        spdlog::info("DSA init success");
    }

    std::vector<Mode> modes = { Mode::CPU, Mode::DSA_NoCacheInjection, Mode::DSA_WithCacheInjection };

    // for warm up
    std::vector<Metrics> warmupMetrics(1);
    worker(Mode::CPU, bufferSize, warmupMetrics[0]);
    worker(Mode::DSA_NoCacheInjection, bufferSize, warmupMetrics[0]);

    for (auto mode : modes) {
        std::string modeName;
        switch (mode) {
            case Mode::CPU: modeName = "CPU (memcpy)"; break;
            case Mode::DSA_NoCacheInjection: modeName = "DSA w/o Cache Injection"; break;
            case Mode::DSA_WithCacheInjection: modeName = "DSA with Cache Injection"; break;
        }
        std::cout << "=== Benchmark for mode: " << modeName << " ===\n";

        // 두 가지 스레드 조건: 적은 스레드와 많은 스레드
        for (auto threadCount : {fewThreads, manyThreads}) {
            std::cout << "Thread count: " << threadCount << "\n";

            std::vector<std::thread> threads;
            // 각 스레드별 측정 결과를 저장할 Metrics 배열
            std::vector<Metrics> metricsArr(threadCount);

            // 스레드 생성: 각 스레드는 NUM_ITERATIONS 반복 후 평균 및 표준편차 계산
            for (int i = 0; i < threadCount; i++) {
                threads.emplace_back(worker, mode, bufferSize, std::ref(metricsArr[i]));
            }
            for (auto &t : threads) {
                t.join();
            }

            // // 각 스레드별 결과 출력
            // for (int i = 0; i < threadCount; i++) {
            //     double ipc = (metricsArr[i].totCyclesMean != 0) ? metricsArr[i].totInstructionsMean / metricsArr[i].totCyclesMean : 0.0;
            //     double llcMissRate = (metricsArr[i].llcAccessesMean != 0) ? metricsArr[i].llcMissesMean / metricsArr[i].llcAccessesMean : 0.0;
            //     std::cout << "--- Thread " << i+1 << " ---\n";
            //     std::cout << "Copy Latency: Mean = " << metricsArr[i].copyLatencyMean 
            //               << " us, StdDev = " << metricsArr[i].copyLatencyStd << " us\n";
            //     std::cout << "Post-Op Latency: Mean = " << metricsArr[i].postOpLatencyMean 
            //               << " us, StdDev = " << metricsArr[i].postOpLatencyStd << " us\n";
            //     std::cout << "LLC Misses: Mean = " << metricsArr[i].llcMissesMean 
            //               << ", StdDev = " << metricsArr[i].llcMissesStd << "\n";
            //     std::cout << "LLC Accesses: Mean = " << metricsArr[i].llcAccessesMean 
            //               << ", StdDev = " << metricsArr[i].llcAccessesStd << "\n";
            //     std::cout << "LLC Miss Rate: " << llcMissRate * 100 << " %\n";
            //     std::cout << "Total Instructions: Mean = " << metricsArr[i].totInstructionsMean 
            //               << ", StdDev = " << metricsArr[i].totInstructionsStd << "\n";
            //     std::cout << "Total Cycles: Mean = " << metricsArr[i].totCyclesMean 
            //               << ", StdDev = " << metricsArr[i].totCyclesStd << "\n";
            //     std::cout << "IPC (Instructions per Cycle): " 
            //               << ((metricsArr[i].totCyclesMean != 0) ? metricsArr[i].totInstructionsMean / metricsArr[i].totCyclesMean : 0.0)
            //               << "\n";
            //     std::cout << "-----------------------------\n";
            // }

            // 멀티스레드 케이스에서는 모든 스레드 결과를 종합해서 전체 평균과 표준편차 계산
            if(threadCount >= 1) {
                Metrics aggregated = aggregateMetrics(metricsArr);
                double aggIPC = (aggregated.totCyclesMean != 0) ? aggregated.totInstructionsMean / aggregated.totCyclesMean : 0.0;
                double aggLLCMissRate = (aggregated.llcAccessesMean != 0) ? aggregated.llcMissesMean / aggregated.llcAccessesMean : 0.0;
                std::cout << "=== Aggregated Metrics (numThreads=" << threadCount << ") ===\n";
                std::cout << "Copy Latency: Mean = " << aggregated.copyLatencyMean 
                          << " us, StdDev = " << aggregated.copyLatencyStd << " us\n";
                std::cout << "Post-Op Latency: Mean = " << aggregated.postOpLatencyMean 
                          << " us, StdDev = " << aggregated.postOpLatencyStd << " us\n";
                std::cout << "LLC Misses: Mean = " << aggregated.llcMissesMean 
                          << ", StdDev = " << aggregated.llcMissesStd << "\n";
                std::cout << "LLC Accesses: Mean = " << aggregated.llcAccessesMean 
                          << ", StdDev = " << aggregated.llcAccessesStd << "\n";
                std::cout << "LLC Miss Rate: " << aggLLCMissRate * 100 << " %\n";
                std::cout << "Total Instructions: Mean = " << aggregated.totInstructionsMean 
                          << ", StdDev = " << aggregated.totInstructionsStd << "\n";
                std::cout << "Total Cycles: Mean = " << aggregated.totCyclesMean 
                          << ", StdDev = " << aggregated.totCyclesStd << "\n";
                std::cout << "IPC (Instructions per Cycle): " << aggIPC << "\n";
                std::cout << "==========================================\n";
            }
            std::cout << "==========================================\n";
        }
    }

    PAPI_shutdown();
    return 0;
}
