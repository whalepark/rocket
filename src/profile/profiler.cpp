#include <chrono>
#include <vector>
#include <string>
#include <numeric>
#include <sys/resource.h> // getrusage
#include "profile/profiler.hpp"
#include "profile/mem_op.h"

std::shared_ptr<std::vector<profile::Counters>> profile::Profiler::counters = std::make_shared<std::vector<profile::Counters>>();

profile::Profiler::Profiler(std::string ipcType, std::string role) : ipcType(ipcType), role(role) {
}

profile::Profiler::~Profiler() noexcept {

}

void profile::Profiler::init(std::vector<Counters>& counters) {
    if (profile::Profiler::counters->size() == 0) {
        profile::Profiler::counters->clear();
        profile::Profiler::counters->insert(profile::Profiler::counters->end(),
                                            counters.begin(),
                                            counters.end());
    }

    for (auto counter : counters) {
        switch (counter) {
            case Counters::TIME:
                spdlog::info("TIME is measured in this mode.");
                timeCollect = true;
                messageCount = 0;
                break;
            case Counters::MEMOP:
                spdlog::info("MemOp is measured in this mode.");
                memOpCollect = true;
                break;
            case Counters::PAGEFAULT:
                spdlog::info("PageFault is measured in this mode.");
                pageFaultCollect = true;
                break;
            case Counters::OPERANDSIZE:
                spdlog::info("OperandSize is measured in this mode.");
                operandCollect = true;
                // fprintf(stderr, "operandSizes=%x\n", &operandSizes);
                // for (int opNum = 0; opNum < MEM_OPS_FOR_OPERAND_SIZES; ++opNum) {
                //     auto tmpvector = std::vector<uint32_t>(100);
                //     operandSizes.push_back(tmpvector);
                // }
                break;
            default:
                fprintf(stderr, "Unknown counter: %d\n", static_cast<int>(counter));
                break;
        }
    }

    if (memOpCollect && operandCollect) {
        fprintf(stderr, "Cannot collect both memop and operandsize\n");
        return;
    }
    spdlog::info("Profiler initialized");
    status = Status::INITIALIZED;
}

void profile::Profiler::values() {
    if (status != Status::INITIALIZED) {
        spdlog::error("Profiler not initialized: current_status={}\n", static_cast<int>(status));
        return;
    }

    if (timeCollect) {
        spdlog::warn("TIME is not measured in this mode.");
        spdlog::warn("timeCollect = false");
        timeCollect = false;
    }
    if (memOpCollect) {
        get_memop_summary(opCountsArray[0], 
                          endOpTimes);
        for (int opNum = 0; opNum < NUM_DEFINED_MEM_OPS; ++opNum) {
            opTimesArray[0][opNum] = TIMESPEC_TO_MICROSECONDS(endOpTimes[opNum]);
        }
        messageCount = 1;
    }
    if (pageFaultCollect) {
        messageCount = 1;
        getPageFaults_(&numMinPageFaults,
                       &numMajPageFaults);
    }
    if (operandCollect) {
        // Only for memcpy, memmove, memset
        messageCount = 1;
        get_operand_size(tmpOperationCounts,
                         tmpOperandSizes,
                         1);
        updateOperandSizes_();
    }
    status = Status::MEASURED;
}

void profile::Profiler::record() {
    if (status != Status::INITIALIZED && status != Status::PAUSED) {
        spdlog::error("Profiler not initialized\n");
        return;
    }
    if (operandCollect) {
        // Only for memcpy, memmove, memset
        get_operand_size(0,
                         0,
                         1);
    }
    if (pageFaultCollect) {
        getPageFaults_(&startMinPageFaults,
                       &startMajPageFaults);
    }
    if (memOpCollect) {
        get_memop_summary(startOpCounts, startOpTimes);
        // fprintf(stderr, "[results/memop/record] on\n");
        // Todo: remove
    }
    if (timeCollect) {
        start = std::chrono::high_resolution_clock::now();
    }
    status = Status::RECORDING;
}

void profile::Profiler::pause() {
    if (status != Status::RECORDING) {
        spdlog::error("Profiler not recording\n");
        return;
    }

    if (timeCollect) {
        end = std::chrono::high_resolution_clock::now();
        timeMicrosecValues.push_back(std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
    }
    if (memOpCollect) {
        get_memop_summary(endOpCounts, endOpTimes);
        for (int i = 0; i < NUM_DEFINED_MEM_OPS; ++i) {
            opCountsArray[messageCount][i] = endOpCounts[i] - startOpCounts[i];
            opTimesArray[messageCount][i] = TIMESPEC_TO_MICROSECONDS(endOpTimes[i]) - TIMESPEC_TO_MICROSECONDS(startOpTimes[i]);
            // opCounts.push_back(std::vector<int>(std::begin(opCountArray), std::end(opCountArray)));
            // opTimes.push_back(std::vector<long int>(std::begin(opTimesArray), std::end(opTimesArray)));

            startOpCounts[i] = endOpCounts[i] = 0;
            endOpTimes[i].tv_sec = startOpTimes[i].tv_sec = 0;
            endOpTimes[i].tv_nsec = startOpTimes[i].tv_nsec = 0;
        }
        // fprintf(stderr, "[results/memop/record] off\n");
        // Todo: remove
    }
    if (pageFaultCollect) {
        getPageFaults_(&endMinPageFaults,
                       &endMajPageFaults);
        numMinPageFaults = endMinPageFaults - startMinPageFaults;
        numMajPageFaults = endMajPageFaults - startMajPageFaults;
    }
    if (operandCollect) {
        // Only for memcpy, memmove, memset
        get_operand_size(tmpOperationCounts,
                         tmpOperandSizes,
                         0);
        updateOperandSizes_();
    }

    if (timeCollect || memOpCollect || pageFaultCollect || operandCollect) {
        messageCount++;
    }
    status = Status::PAUSED;
}

void profile::Profiler::reset() {
    timeCollect = memOpCollect = pageFaultCollect = operandCollect = false;
    messageCount = 0;
    timeMicrosecValues.clear();
    for (int i = 0; i < NUM_DEFINED_MEM_OPS; ++i) {
        startOpCounts[i] = endOpCounts[i] = 0;
        startOpTimes[i].tv_sec = endOpTimes[i].tv_sec = 0;
        startOpTimes[i].tv_nsec = endOpTimes[i].tv_nsec = 0;
    }
    numMinPageFaults = numMajPageFaults = 0;
    for (int opNum = 0; opNum < operandSizes.size(); ++opNum) {
        operandSizes[opNum].clear();
        operationCounts[opNum] = 0;
    }
    status = Status::NA;
}

void profile::Profiler::stop() {

}

void profile::Profiler::finish() {
    if (status != Status::PAUSED) {
        spdlog::error("Profiler not paused\n");
        return;
    }

    status = Status::FINISHED;
}

void profile::Profiler::print() {
    if (status != Status::FINISHED && status != Status::MEASURED) {
        spdlog::error("Profiler not finished or measured\n");
        return;
    }

    for (int c = 0; c<messageCount; c++) {
        if (timeCollect) {
            long int duration = timeMicrosecValues[c];
            fprintf(stderr, "[results/time/%s/%s] Duration=%ld\n", ipcType.c_str(), role.c_str(), duration);
        }
        if (memOpCollect) {
            for (int opNum = 0; opNum < NUM_DEFINED_MEM_OPS; ++opNum) {
                int count = opCountsArray[c][opNum];
                long int totMicrosec = opTimesArray[c][opNum];
                if (count) {
                    fprintf(stderr, "[results/memop/%s/%s/%s] Count=%d TotalTime=%ld Avg=%.3f\n", ipcType.c_str(), role.c_str(), apiName[opNum], count, totMicrosec, totMicrosec/(double)count);
                }
            }
        }
        if (pageFaultCollect) {
            fprintf(stderr, "[results/pagefault/%s/%s] Minor=%u Major=%u\n", ipcType.c_str(), role.c_str(), numMinPageFaults, numMajPageFaults);
        }
        if (operandCollect) {
            // Only for memcpy, memmove, memset
            for (int opNum = 0; opNum < MEM_OPS_FOR_OPERAND_SIZES; ++opNum) {
                int count = operationCounts[opNum];
                for (int c = 0; c < count; ++c) {
                    if (c == 0)
                        fprintf(stderr, "[results/operandsize/%s/%s/%s] Size=(", ipcType.c_str(), role.c_str(), apiName[opNum]);
                    else if (c == count - 1)
                        fprintf(stderr, "%d)\n", operandSizes[opNum][c]);
                    else
                        fprintf(stderr, "%d,", operandSizes[opNum][c]);
                }
            }
        }
    }
    if (timeCollect) {
        long int sum = std::accumulate(timeMicrosecValues.begin(), timeMicrosecValues.end(), 0L);
        fprintf(stderr, "[results/time/%s/%s] Sum=%ld Avg=%.3f\n", ipcType.c_str(), role.c_str(), sum, sum/(double)messageCount);
    }

}

int profile::Profiler::getPageFaults_(uint32_t * num_minpf, uint32_t* num_majpf) {
    // FILE *fp = fopen("/proc/self/stat", "r");
    // if (!fp) {
    //     fprintf(stderr, "Failed to open stat file\n");
    //     return EXIT_FAILURE;
    // }
    // if (fscanf(fp, "%*d %*s %*c %*d %*d %*d %*d %*d %*u %*lu %*lu %u %u", num_minpf, num_majpf) != 2) {
    //     fprintf(stderr, "Failed to read stat file\n");
    //     fclose(fp);
    //     return EXIT_FAILURE;
    // }
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) == -1) {
        // handle error
    }
    *num_minpf = usage.ru_minflt;
    *num_majpf = usage.ru_majflt;
    // spdlog::debug("Minor page faults: {}, Major page faults: {}", *num_minpf, *num_majpf);
    return 0;
}

int profile::Profiler::updateOperandSizes_() {
    for (int opNum = 0; opNum < MEM_OPS_FOR_OPERAND_SIZES; ++opNum) {
        int count = tmpOperationCounts[opNum];
        for (int c = 0; c < count; ++c) {
            operandSizes[opNum].push_back(tmpOperandSizes[opNum][c]);
            operationCounts[opNum]++;
        }
        free(tmpOperandSizes[opNum]);
    }
    return 0;
}

profile::Counters profile::stringToCounter(const char* counter) {
    std::string counterStr(counter);
    toLower(counterStr);
    if (counterStr == "time") {
        return Counters::TIME;
    } else if (counterStr == "memop") {
        return Counters::MEMOP;
    } else if (counterStr == "pagefault") {
        return Counters::PAGEFAULT;
    } else if (counterStr == "operandsize") {
        return Counters::OPERANDSIZE;
    } else {
        return Counters::NOP;
    }
}

void profile::toLower(std::string& str) {
    std::transform(str.begin(), str.end(), str.begin(),
        [](unsigned char c){ return std::tolower(c); }
    );
}

std::shared_ptr<std::vector<profile::Counters>> profile::Profiler::getCounters() {
    return profile::Profiler::counters;
}