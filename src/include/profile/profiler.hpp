#ifndef PROFILER_HPP
#define PROFILER_HPP

#include <vector>
#include <ctime>
#include <chrono>
#include <cstdint>
#include <string>
#include <memory>
#include "spdlog/spdlog.h"
#include "profile/mem_op.h"

namespace profile {

enum class Counters {
    NOP = 0,
    TIME,
    MEMOP,
    PAGEFAULT,
    OPERANDSIZE,
    // Todo: Add more counters
    CACHE_MISSES,
    TLB_MISSES,
    TLB_SHOOTDOWNS,
    MAX_RSS,
};

enum class Status {
    NA = -1,
    INITIALIZED = 1,
    RECORDING,
    PAUSED,
    STOPPED,
    FINISHED,
    MEASURED
};

class Profiler {
public:    
    Profiler(std::string ipcType, std::string role);
    ~Profiler() noexcept;

    Profiler(const Profiler& other);
    Profiler(Profiler&& other) = delete;

    Profiler& operator=(const Profiler& other) = delete;
    Profiler& operator=(Profiler&& other) = delete;

    static const int MAX_MSG_COUNT = 200;
    static std::shared_ptr<std::vector<Counters>> counters;
    static std::shared_ptr<std::vector<Counters>> getCounters();

    void init(std::vector<Counters>& counters);
    void record();
    void pause();
    void reset();
    void stop();
    void finish();
    void print();
    void values();

    void debug() {
        spdlog::info("IPCType: {}", ipcType);
        spdlog::info("Status: {}", static_cast<int>(status));
        spdlog::info("Counters: ");
        for (auto counter : *Profiler::counters) {
            spdlog::info("    {}", static_cast<int>(counter));
        }
        spdlog::info("TIME: {}", timeCollect);
        spdlog::info("MessageCount: {}", messageCount);
        for (auto timeMicrosecValue : timeMicrosecValues) {
            spdlog::info("    {}", timeMicrosecValue);
        }
        spdlog::info("MEMOP: {}", memOpCollect);
        for (int i = 0; i < messageCount; ++i) {
            for (int j = 0; j < NUM_DEFINED_MEM_OPS; ++j) {
                spdlog::info("    Count: {}, Times: {}", opCountsArray[i][j], opTimesArray[i][j]);
            }
        }
        spdlog::info("startOpCounts: ");
        for (int i = 0; i < NUM_DEFINED_MEM_OPS; ++i) {
            spdlog::info("    {}", startOpCounts[i]);
        }
        // spdlog::info("startOpTimes: ");
        // for (int i = 0; i < NUM_DEFINED_MEM_OPS; ++i) {
        //     spdlog::info("    {}", startOpTimes[i]);
        // }
    }

private:
    std::string ipcType, role;
    Status status = Status::NA;

    // TIME
    bool timeCollect = false;
    uint32_t messageCount = 0;
    std::chrono::high_resolution_clock::time_point start, end;
    std::vector<long int> timeMicrosecValues;

    // MEMOP
    bool memOpCollect = false;
    int startOpCounts[NUM_DEFINED_MEM_OPS] = {0,};
    struct timespec startOpTimes[NUM_DEFINED_MEM_OPS] = {0,};
    int endOpCounts[NUM_DEFINED_MEM_OPS] = {0,};
    struct timespec endOpTimes[NUM_DEFINED_MEM_OPS] = {0,};
    int opCountsArray[Profiler::MAX_MSG_COUNT][NUM_DEFINED_MEM_OPS] = {0,};
    long int opTimesArray[Profiler::MAX_MSG_COUNT][NUM_DEFINED_MEM_OPS] = {0,};

    bool operandCollect = false;
    uint32_t operationCounts[MEM_OPS_FOR_OPERAND_SIZES] = {0,};
    // uint32_t* operandSizes[MEM_OPS_FOR_OPERAND_SIZES] = {0,};
    std::vector<std::vector<uint32_t>> operandSizes = {
        std::vector<uint32_t>(),
        std::vector<uint32_t>(),
        std::vector<uint32_t>(),
        std::vector<uint32_t>()
    };
    bool resetOperandCounter = true;
    uint32_t tmpOperationCounts[MEM_OPS_FOR_OPERAND_SIZES] = {0,};
    uint32_t* tmpOperandSizes[MEM_OPS_FOR_OPERAND_SIZES] = {0,};

    // EVENTS, COUNTERS
    bool pageFaultCollect = false;
    uint32_t startMinPageFaults = 0;
    uint32_t startMajPageFaults = 0;
    uint32_t endMinPageFaults = 0;
    uint32_t endMajPageFaults = 0;
    uint32_t numMinPageFaults = 0;
    uint32_t numMajPageFaults = 0;

    int updateOperandSizes_();
    int getPageFaults_(uint32_t* numMinPageFaults, uint32_t* numMajPageFaults);
};

Counters stringToCounter(const char* counter);
void toLower(std::string& str);

} // namespace profile

#endif // PROFILER_HPP
