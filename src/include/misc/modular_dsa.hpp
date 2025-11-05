#ifndef DSA_HPP
#define DSA_HPP

#include <cstring>
#include <stdexcept>
#include <chrono>
#include <random>
#include <atomic>

#include <xmmintrin.h>
#include <x86intrin.h>

#include <linux/idxd.h>
#include <accel-config/libaccel_config.h>
#include <sys/mman.h>

#include <semaphore.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>


#include "spdlog/spdlog.h"

#define MAX_WQS 16
#define GENCAP_CC_MEMORY  0x4
#define NUM_DESC MAX_WQS
#define MAX_RETRIES 3


struct WorkQueue {
	struct accfg_wq *acc_wq;
	char wq_path[PATH_MAX];
	uint64_t dsa_gencap;
	int wq_size;
	uint32_t max_transfer_size;
	int wq_fd;
	void *wq_portal;
};

enum {
    DSA_SUCCESS = 0,
    DSA_FAILURE = 1,
};

enum {
    YIELD = 1,
    BUSYPOLL = 2,
    UMWAIT = 3,
    OPTIMAL = 4,
};

// // thread specific variables
// static __thread struct dsa_hw_desc thr_desc;
// static __thread struct dsa_completion_record thr_comp __attribute__((aligned(32)));
// static __thread uint64_t thr_bytes_completed;

#define UMWAIT_STATE 1 // C0.1 state, shallow sleep, compared to umwait_state 0, which is deep sleep (c0.2)


class DSA {
public:
    ~DSA() noexcept {
        if (isInitialized()) {
            cleanUp();
        }
    }

    static DSA & getInstance() {
        static DSA instance;
        return instance;
    }

    int init() {
        struct accfg_ctx *dsaCtx;
        struct accfg_device *device;
        struct accfg_wq *wq;
        int usedDevids[MAX_WQS];
        int returnCode = 0;
        int i;

        if (initialized) {
            return 0;
        }

        for (i = 0; i < MAX_WQS; i++) {
            wqs[i].acc_wq = nullptr;
        }
        returnCode = accfg_new(&dsaCtx);
        if (returnCode < 0) {
            spdlog::error("Failed to create DSA context");
            return returnCode;
        }
        numWqs = 0;

        accfg_device_foreach(dsaCtx, device) {
            enum accfg_device_state dstate;
            dstate = accfg_device_get_state(device);
            if (dstate != ACCFG_DEVICE_ENABLED)
                continue;

            for (i = 0; i < numWqs; i++)
                if (accfg_device_get_id(device) == usedDevids[i])
                    break;
            if (i != numWqs)
                continue;

            accfg_wq_foreach(device, wq) {
                enum accfg_wq_state wstate;
                enum accfg_wq_mode mode;
                enum accfg_wq_type type;

                /* Get a workqueue that's enabled */
                wstate = accfg_wq_get_state(wq);
                if (wstate != ACCFG_WQ_ENABLED)
                    continue;

                /* The wq type should be user */
                type = accfg_wq_get_type(wq);
                if (type != ACCFG_WQT_USER)
                    continue;

                /* the wq mode should be shared work queue */
                mode = accfg_wq_get_mode(wq);
                if (mode != ACCFG_WQ_SHARED)
                    continue;

                wqs[numWqs].wq_size = accfg_wq_get_size(wq);
                wqs[numWqs].max_transfer_size = accfg_wq_get_max_transfer_size(wq);
                // if (wqs[numWqs].max_transfer_size > 33554432) {
                //     spdlog::warn("Max transfer size is too large({}), setting to 33554432", wqs[numWqs].max_transfer_size);
                //     wqs[numWqs].max_transfer_size = 33554432;
                // }

                wqs[numWqs].acc_wq = wq;
                wqs[numWqs].dsa_gencap = accfg_device_get_gen_cap(device);
                if (!(wqs[numWqs].dsa_gencap & GENCAP_CC_MEMORY))
                    spdlog::warn("Device does not support CC_MEMORY capability");

                usedDevids[numWqs] = accfg_device_get_id(device);

                numWqs++;
                break;
            }
            if (numWqs == MAX_WQS)
                break;
        }

        if (numWqs == 0) {
            spdlog::error("No work queues found");
            returnCode = -EINVAL;
            accfg_unref(dsaCtx);
            return returnCode;
        }

        for (i = 0; i < numWqs; i++) {
            struct accfg_wq *accWq = wqs[i].acc_wq;

            // get dev path
            returnCode = accfg_wq_get_user_dev_path(accWq, wqs[i].wq_path, PATH_MAX);
            if (returnCode) {
                spdlog::error("Failed to get work queue path");
                for (int j = 0; j < i; j++)
                    munmap(wqs[j].wq_portal, 0x1000);
                numWqs = 0;
                accfg_unref(dsaCtx);
                return returnCode;
            }

            // open dsa wq
            wqs[i].wq_fd = open(wqs[i].wq_path, O_RDWR);
            if (wqs[i].wq_fd < 0) {
                spdlog::error("Failed to open work queue file descriptor: {}", strerror(errno));
                for (int j = 0; j < i; j++)
                    munmap(wqs[j].wq_portal, 0x1000);
                numWqs = 0;
                accfg_unref(dsaCtx);
                return -errno;
            }

            // mmap dsa wq portal
            wqs[i].wq_portal = mmap(NULL, 0x1000, PROT_WRITE, MAP_SHARED | MAP_POPULATE, wqs[i].wq_fd, 0);
            close(wqs[i].wq_fd);

            if (wqs[i].wq_portal == MAP_FAILED) {
                spdlog::error("Failed to mmap work queue portal: {}", strerror(errno));
                for (int j = 0; j < i; j++)
                    munmap(wqs[j].wq_portal, 0x1000);
                numWqs = 0;
                accfg_unref(dsaCtx);
                return -errno;
            }
        }

        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dist(0, numWqs - 1);
        nextWq = dist(gen);

        accfg_unref(dsaCtx);
        waitMethod = YIELD;

        auto toLower = [](char *str) {
            for (; *str; ++str) *str = std::tolower(*str);
        };
        char * envDSAWaitMethod = std::getenv("DSA_WAIT_METHOD");
        char * envCacheInjection = std::getenv("DSA_CACHE_INJECTION");

        if (envDSAWaitMethod) toLower(envDSAWaitMethod);
        if (envCacheInjection) toLower(envCacheInjection);

        if (envDSAWaitMethod && std::strcmp(envDSAWaitMethod, "busypoll") == 0) {
            waitMethod = BUSYPOLL;
            spdlog::info("waitMethod: BUSYPOLL");
        } else if (envDSAWaitMethod && std::strcmp(envDSAWaitMethod, "umwait") == 0) {
            waitMethod = UMWAIT;
            spdlog::info("waitMethod: UMWAIT");
        } else if (envDSAWaitMethod && std::strcmp(envDSAWaitMethod, "optimal") == 0) {
            waitMethod = OPTIMAL;
            spdlog::info("waitMethod: OPTIMAL");
        } else {
            spdlog::info("waitMethod: YIELD");
        }

        // if (envCacheInjection != nullptr && std::strcmp(envCacheInjection, "on") != 0) {
        //     spdlog::info("Cache injection disabled");
        //     cacheInjection = false;
        // } else {
        //     spdlog::info("Cache injection enabled");
        //     fprintf(stderr, "Cache injection enabled: %s\n", envCacheInjection);
        // }

        spdlog::info("numWqs: {}", numWqs);

        for (int j = 0; j < NUM_DESC; j++) {
            copyDescriptors[j].opcode = DSA_OPCODE_MEMMOVE;
            copyDescriptors[j].flags = IDXD_OP_FLAG_BOF | IDXD_OP_FLAG_CRAV | IDXD_OP_FLAG_RCR | IDXD_OP_FLAG_CC;
            if (cacheInjection == false) {
                copyDescriptors[j].flags &= ~IDXD_OP_FLAG_CC;
            }
            // copyDescriptors[j].flags = IDXD_OP_FLAG_CC | IDXD_OP_FLAG_CRAV | IDXD_OP_FLAG_RCR;
            // copyDescriptors[j].completion_addr = (uint64_t)&compRecords[j];
        }

        spdlog::info("DSA initialized");
        initialized = true;
        return 0;
    }

    // void initCompRecords(struct dsa_completion_record *compRecords, 
    //                      bool cacheInjection) {
    //     for (int j = 0; j < NUM_DESC; j++) {
    //         copyDescriptors[j].opcode = DSA_OPCODE_MEMMOVE;
    //         copyDescriptors[j].flags = IDXD_OP_FLAG_BOF | IDXD_OP_FLAG_CRAV | IDXD_OP_FLAG_RCR | IDXD_OP_FLAG_CC;
    //         if (cacheInjection == false) {
    //             copyDescriptors[j].flags &= ~IDXD_OP_FLAG_CC;
    //         }
    //         // copyDescriptors[j].flags = IDXD_OP_FLAG_CC | IDXD_OP_FLAG_CRAV | IDXD_OP_FLAG_RCR;
    //         copyDescriptors[j].completion_addr = (uint64_t)&compRecords[j];
    //     }
    // }

    void *memcpy(void *dest, const void *src, size_t n) {
        if (!initialized) {
            spdlog::error("DSA not initialized");
            throw std::runtime_error("DSA not initialized");
        }
        struct WorkQueue & wq = getWorkQueue();
        struct dsa_hw_desc & copyDescriptor = getCopyDescriptor();
        struct dsa_completion_record & comp = *reinterpret_cast<dsa_completion_record *>(copyDescriptor.completion_addr);

        int loopCount = n / wq.max_transfer_size + 1;
        int n_left = n % wq.max_transfer_size;
        // spdlog::info("n={}, loopCount={}, n_left={}", n, loopCount, n_left);
        for (int i = 0; i < loopCount; i++) {
            copyDescriptor.src_addr = (uint64_t)src + i * wq.max_transfer_size;
            copyDescriptor.dst_addr = (uint64_t)dest + i * wq.max_transfer_size;
            copyDescriptor.xfer_size = wq.max_transfer_size;
            if (i == loopCount - 1) {
                copyDescriptor.xfer_size = n_left;
            }
            comp.status = 0;

            // spdlog::debug(">> [pre] src_data={:x}, dst_data={:x}", \
            //               static_cast<const int*>(src)[0], static_cast<const int*>(dest)[0]);
            // spdlog::debug(">> flags = {:X}", static_cast<uint32_t>(copyDescriptor.flags));

            int result = submit(wq, copyDescriptor);
            if (result == DSA_SUCCESS) {
                // int result = wait(wq, copyDescriptor, \
                //                   &comp.status, n_left);
                int result = DSA::wait(&comp.status, n_left);
                if (result != DSA_SUCCESS || comp.status != 1) {
                    spdlog::warn("Failed to copy data, falling back to std::memcpy");
                    std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                                reinterpret_cast<void*>(copyDescriptor.src_addr), \
                                copyDescriptor.xfer_size);
                    spdlog::info("result: {}, comp.status=0x{:X}", result, static_cast<uint8_t>(comp.status)); // status should be 1 (refer to 5.8.1 Operation Status Codes)
                    spdlog::info("src_addr=0x{:x}, dst_addr=0x{:x}, xfer_size={}", \
                                static_cast<uint64_t>(copyDescriptor.src_addr), static_cast<uint64_t>(copyDescriptor.dst_addr), static_cast<uint32_t>(copyDescriptor.xfer_size));
                    spdlog::info("src_addr_param={:x}, dst_addr_param={:x}", \
                                reinterpret_cast<uint64_t>(src), reinterpret_cast<uint64_t>(dest));
                    spdlog::info(">> [post] src_data={:x}, dst_data={:x}", \
                                static_cast<const int*>(src)[0], static_cast<const int*>(dest)[0]);
                }
            } else {
                spdlog::warn("Failed to submit command");
                // std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                //             reinterpret_cast<void*>(copyDescriptor.src_addr), \
                //             copyDescriptor.xfer_size);
            }
        }
        return dest;
    }

    int memcpyAsync(void *dest, const void *src, size_t n, struct WorkQueue ** wqPtr, struct dsa_hw_desc *desc, volatile uint8_t ** completeStatus) {
        if (!initialized) {
            spdlog::error("DSA not initialized");
            throw std::runtime_error("DSA not initialized");
        }
        struct WorkQueue & wq = getWorkQueue();
        struct dsa_hw_desc & copyDescriptor = getCopyDescriptor();
        struct dsa_completion_record & comp = *reinterpret_cast<dsa_completion_record *>(copyDescriptor.completion_addr);

        int loopCount = n / wq.max_transfer_size + 1;
        int n_left = n % wq.max_transfer_size;
        for (int i = 0; i < loopCount; i++) {
            copyDescriptor.src_addr = (uint64_t)src + i * wq.max_transfer_size;
            copyDescriptor.dst_addr = (uint64_t)dest + i * wq.max_transfer_size;
            copyDescriptor.xfer_size = wq.max_transfer_size;
            if (i == loopCount - 1) {
                copyDescriptor.xfer_size = n_left;
            }
            comp.status = 0;

            int result = submit(wq, copyDescriptor);
            if (result == DSA_SUCCESS) {
                *wqPtr = &wq;
                desc->src_addr = copyDescriptor.src_addr;
                desc->dst_addr = copyDescriptor.dst_addr;
                desc->xfer_size = copyDescriptor.xfer_size;
                *completeStatus = &comp.status;
                return DSA_SUCCESS;
            } else {
                spdlog::warn("Failed to submit command");
                // std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                //             reinterpret_cast<void*>(copyDescriptor.src_addr), \
                //             copyDescriptor.xfer_size);
            }
        }
        return -1;
    }

    void *memcpy(void *dest, const void *src, size_t n, bool cache_inject) {
        if (!initialized) {
            spdlog::error("DSA not initialized");
            throw std::runtime_error("DSA not initialized");
        }
        struct WorkQueue & wq = getWorkQueue();
        struct dsa_hw_desc & copyDescriptor = getCopyDescriptor();
        struct dsa_completion_record & comp = *reinterpret_cast<dsa_completion_record *>(copyDescriptor.completion_addr);

        int loopCount = n / wq.max_transfer_size + 1;
        int n_left = n % wq.max_transfer_size;
        // spdlog::info(">> misun max_xfer={} n={}, loopCount={}, n_left={}", wq.max_transfer_size, n, loopCount, n_left);
        for (int i = 0; i < loopCount; i++) {
            copyDescriptor.src_addr = (uint64_t)src + i * wq.max_transfer_size;
            copyDescriptor.dst_addr = (uint64_t)dest + i * wq.max_transfer_size;
            copyDescriptor.xfer_size = wq.max_transfer_size;
            if (i == loopCount - 1) {
                copyDescriptor.xfer_size = n_left;
            }
            if (cache_inject == false) {
                copyDescriptor.flags &= ~IDXD_OP_FLAG_CC;
            } else {
                copyDescriptor.flags |= IDXD_OP_FLAG_CC;
            }
            comp.status = 0;

            // spdlog::debug(">> [pre] src_data={:x}, dst_data={:x}", \
            //               static_cast<const int*>(src)[0], static_cast<const int*>(dest)[0]);
            // spdlog::debug(">> flags = {:X}", static_cast<uint32_t>(copyDescriptor.flags));

            int result = submit(wq, copyDescriptor);
            if (result == DSA_SUCCESS) {
                // int result = wait(wq, copyDescriptor, \
                //                   &comp.status, n_left);
                int result = DSA::wait(&comp.status, n_left);
                if (result != DSA_SUCCESS || comp.status != 1) {
                    spdlog::warn("Failed to copy data, falling back to std::memcpy");
                    std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                                reinterpret_cast<void*>(copyDescriptor.src_addr), \
                                copyDescriptor.xfer_size);
                    spdlog::info("result: {}, comp.status=0x{:X}", result, static_cast<uint8_t>(comp.status)); // status should be 1 (refer to 5.8.1 Operation Status Codes)
                    spdlog::info("src_addr=0x{:x}, dst_addr=0x{:x}, xfer_size={}", \
                                static_cast<uint64_t>(copyDescriptor.src_addr), static_cast<uint64_t>(copyDescriptor.dst_addr), static_cast<uint32_t>(copyDescriptor.xfer_size));
                    spdlog::info("src_addr_param={:x}, dst_addr_param={:x}", \
                                reinterpret_cast<uint64_t>(src), reinterpret_cast<uint64_t>(dest));
                    spdlog::info(">> [post] src_data={:x}, dst_data={:x}", \
                                static_cast<const int*>(src)[0], static_cast<const int*>(dest)[0]);
                }
            } else {
                spdlog::warn("Failed to submit command");
                // std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                //             reinterpret_cast<void*>(copyDescriptor.src_addr), \
                //             copyDescriptor.xfer_size);
            }
        }
        return dest;
    }

    void *memcpyAsync(void *dest, const void *src, const size_t n, 
                      dsa_completion_record* comp, bool cache_inject) {
        if (!initialized) {
            spdlog::error("DSA not initialized");
            throw std::runtime_error("DSA not initialized");
        }
        struct WorkQueue & wq = getWorkQueue();
        struct dsa_hw_desc & copyDescriptor = getCopyDescriptor();
        // struct dsa_completion_record & comp = *reinterpret_cast<dsa_completion_record *>(copyDescriptor.completion_addr);
        copyDescriptor.completion_addr = (uint64_t)comp;

        int loopCount = n / wq.max_transfer_size + 1;
        int n_left = n % wq.max_transfer_size;
        // spdlog::info(">> misun max_xfer={} n={}, loopCount={}, n_left={}", wq.max_transfer_size, n, loopCount, n_left);
        for (int i = 0; i < loopCount; i++) {
            copyDescriptor.src_addr = (uint64_t)src + i * wq.max_transfer_size;
            copyDescriptor.dst_addr = (uint64_t)dest + i * wq.max_transfer_size;
            copyDescriptor.xfer_size = wq.max_transfer_size;
            if (i == loopCount - 1) {
                copyDescriptor.xfer_size = n_left;
            }
            if (cache_inject == false) {
                copyDescriptor.flags &= ~IDXD_OP_FLAG_CC;
            } else {
                copyDescriptor.flags |= IDXD_OP_FLAG_CC;
            }
            comp->status = 0;

            // spdlog::debug(">> [pre] src_data={:x}, dst_data={:x}", \
            //               static_cast<const int*>(src)[0], static_cast<const int*>(dest)[0]);
            // spdlog::debug(">> flags = {:X}", static_cast<uint32_t>(copyDescriptor.flags));

            int result = submit(wq, copyDescriptor);
            if (result == DSA_SUCCESS) {
                // int result = wait(wq, copyDescriptor, \
                //                   &comp.status, n_left);
                // if (result != DSA_SUCCESS || comp.status != 1) {
                //     spdlog::warn("Failed to copy data, falling back to std::memcpy");
                //     std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                //                 reinterpret_cast<void*>(copyDescriptor.src_addr), \
                //                 copyDescriptor.xfer_size);
                //     spdlog::info("result: {}, comp.status=0x{:X}", result, static_cast<uint8_t>(comp.status)); // status should be 1 (refer to 5.8.1 Operation Status Codes)
                //     spdlog::info("src_addr=0x{:x}, dst_addr=0x{:x}, xfer_size={}", \
                //                 static_cast<uint64_t>(copyDescriptor.src_addr), static_cast<uint64_t>(copyDescriptor.dst_addr), static_cast<uint32_t>(copyDescriptor.xfer_size));
                //     spdlog::info("src_addr_param={:x}, dst_addr_param={:x}", \
                //                 reinterpret_cast<uint64_t>(src), reinterpret_cast<uint64_t>(dest));
                //     spdlog::info(">> [post] src_data={:x}, dst_data={:x}", \
                //                 static_cast<const int*>(src)[0], static_cast<const int*>(dest)[0]);
                // }
            } else {
                spdlog::warn("Failed to submit command");
                // std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                //             reinterpret_cast<void*>(copyDescriptor.src_addr), \
                //             copyDescriptor.xfer_size);
            }
        }
        return dest;
    }

    // volatile uint8_t
    void *memcpy(void *dest, const void *src, const size_t n, 
                      dsa_completion_record* compRec, bool cache_inject) {
        if (!initialized) {
            spdlog::error("DSA not initialized");
            throw std::runtime_error("DSA not initialized");
        }
        struct WorkQueue & wq = getWorkQueue();
        struct dsa_hw_desc & copyDescriptor = getCopyDescriptor();

        // struct dsa_completion_record & comp = *reinterpret_cast<dsa_completion_record *>(copyDescriptor.completion_addr);

        struct dsa_completion_record & comp = *compRec;
        copyDescriptor.completion_addr = (uint64_t)compRec;
        // copyDescriptor.completion_addr = (uint64_t)comp;

        int loopCount = n / wq.max_transfer_size + 1;
        int n_left = n % wq.max_transfer_size;
        // spdlog::info(">> misun max_xfer={} n={}, loopCount={}, n_left={}", wq.max_transfer_size, n, loopCount, n_left);
        for (int i = 0; i < loopCount; i++) {
            copyDescriptor.src_addr = (uint64_t)src + i * wq.max_transfer_size;
            copyDescriptor.dst_addr = (uint64_t)dest + i * wq.max_transfer_size;
            copyDescriptor.xfer_size = wq.max_transfer_size;
            if (i == loopCount - 1) {
                copyDescriptor.xfer_size = n_left;
            }
            if (cache_inject == false) {
                copyDescriptor.flags &= ~IDXD_OP_FLAG_CC;
            } else {
                copyDescriptor.flags |= IDXD_OP_FLAG_CC;
            }
            comp.status = 0;

            // spdlog::debug(">> [pre] src_data={:x}, dst_data={:x}", \
            //               static_cast<const int*>(src)[0], static_cast<const int*>(dest)[0]);
            // spdlog::debug(">> flags = {:X}", static_cast<uint32_t>(copyDescriptor.flags));

            int result = submit(wq, copyDescriptor);
            if (result == DSA_SUCCESS) {
                // int result = wait(wq, copyDescriptor, \
                //                   &comp.status, n_left);
                // if (result != DSA_SUCCESS || comp.status != 1) {
                //     spdlog::warn("Failed to copy data, falling back to std::memcpy");
                //     std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                //                 reinterpret_cast<void*>(copyDescriptor.src_addr), \
                //                 copyDescriptor.xfer_size);
                //     spdlog::info("result: {}, comp.status=0x{:X}", result, static_cast<uint8_t>(comp.status)); // status should be 1 (refer to 5.8.1 Operation Status Codes)
                //     spdlog::info("src_addr=0x{:x}, dst_addr=0x{:x}, xfer_size={}", \
                //                 static_cast<uint64_t>(copyDescriptor.src_addr), static_cast<uint64_t>(copyDescriptor.dst_addr), static_cast<uint32_t>(copyDescriptor.xfer_size));
                //     spdlog::info("src_addr_param={:x}, dst_addr_param={:x}", \
                //                 reinterpret_cast<uint64_t>(src), reinterpret_cast<uint64_t>(dest));
                //     spdlog::info(">> [post] src_data={:x}, dst_data={:x}", \
                //                 static_cast<const int*>(src)[0], static_cast<const int*>(dest)[0]);
                // }
            } else {
                spdlog::warn("Failed to submit command");
                // std::memcpy(reinterpret_cast<void*>(copyDescriptor.dst_addr), \
                //             reinterpret_cast<void*>(copyDescriptor.src_addr), \
                //             copyDescriptor.xfer_size);
            }
        }
        return dest;
        // return &comp.status;
    }


    static inline int wait(volatile uint8_t *comp, int n_left, int custom_delay = 0) {

        // unsigned int delay = (n_left / 50000) > 1000 ? n_left / 50000 : 1000;
        // e.g. n_left = 12,000,000
        // delay = 12,000,000 / 10000 = 1200
        // spdlog::info(">> misun n_left={}, delay={}", n_left, delay);

        // e.g. n_left = 1,000,000
        // delay = 1,000,000 / 10000 = 100
        if (waitMethod == UMWAIT) {
            while (*comp == 0) {
                umwait(comp);
            }
        } else if (waitMethod == YIELD) {
            unsigned int delay = (custom_delay) ? custom_delay : 200 * 1000;
            constexpr int delay_min = 5000;
            int debug = 0;
            while (*comp == 0) {
                usleep(delay);
                debug++;
                // spdlog::info(">> misun wait.. (0) delay={} ({})", delay, debug);
                if (debug % 2 == 0) {
                    delay = (delay > delay_min) ? delay / 2 : delay_min;
                }
                delay = (delay > delay_min) ? delay / 2 : delay_min;
                // if (n_left < 2000000) {
                //     // usleep(1); // 100us
                //     // sched_yield();
                //     spdlog::info(">> misun wait.. (1) delay={} ({})", 0, debug);
                // } else {
                //     spdlog::info(">> misun wait.. (2) delay={} ({})", delay, debug);
                //     usleep(delay);
                //     if (delay > 100) {
                //         delay /= 4;
                //         if (delay < 100) {
                //             delay = 100;
                //         }
                //     }
                // }
            }
        } else if (waitMethod == OPTIMAL) {
            if (n_left < 30 * 1024 * 1024) {
                static uint64_t intitialPlateau = 1060 * 0.95;
                usleep(intitialPlateau);
            } else {
                uint64_t delay = 73.61 + 33.38 * (n_left / 1024 / 1024) * 0.95;
                usleep(delay);
            }
            while (*comp == 0) {
                umwait(comp);
            }
        }

        if (__builtin_expect(*comp == DSA_COMP_SUCCESS, 1)) {
            return DSA_SUCCESS;
        } else {
            return DSA_FAILURE;
        }
    }

    inline bool isInitialized() {
        return initialized;
    }

    void cleanUp() {
        if (isInitialized()) {
            fprintf(stderr, "Cleaning up DSA\n");
            for (int i = 0; i < numWqs; i++) {
                munmap(wqs[i].wq_portal, 0x1000);
            }
            initialized = false;
        }
    }

    uint64_t getGenCap(int wqIdx = 0) {
        return wqs[wqIdx].dsa_gencap;
    }
    
private:
    int nextWq = 0;
    bool initialized = false;
    // void *wqPortal = nullptr;
    int numWqs = 0;
    struct WorkQueue wqs[MAX_WQS] = {0,};

    std::atomic<int> descIdx = 0;
    struct dsa_hw_desc copyDescriptors[NUM_DESC] = {};
    // alignas(32) struct dsa_completion_record compRecords[NUM_DESC] = {};

    static inline int waitMethod = 0;
    bool cacheInjection = true;

    DSA() {    }
    DSA(const DSA& other) = delete;
    DSA(DSA&& other) = delete;
    DSA& operator=(const DSA& other) = delete;
    DSA& operator=(DSA&& other) = delete;

    inline struct WorkQueue & getWorkQueue() {
        int wqIdx =  nextWq ++ % numWqs;
        return wqs[wqIdx];
    }

    inline struct dsa_hw_desc & getCopyDescriptor() {
        int idx = descIdx ++ % NUM_DESC;
        return copyDescriptors[idx];
    }

    inline int submit(struct WorkQueue & wq, struct dsa_hw_desc & desc) {
        int retry;

        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 5;

        // if (sem_timedwait(wq.sem, &ts) < 0) {
        //     spdlog::error("Failed to acquire semaphore: {}", strerror(errno));
        //     return DSA_FAILURE;
        // }

        __builtin_ia32_sfence();
        for (int r = 0; r < MAX_RETRIES; r++) {
            // spdlog::info("misun wq_portal (reg): 0x{:x}, wq_fd: {}, wq_size: {}, wq_path: {}", \
                        // reinterpret_cast<uint64_t>(wq.wq_portal), wq.wq_fd, wq.wq_size, wq.wq_path);
            retry = enqcmd(&desc, wq.wq_portal);
            if (!retry) {
                // if (sem_post(wq.sem) < 0) {
                //     spdlog::error("Failed to release semaphore: {}", strerror(errno));
                //     return DSA_FAILURE;
                // }
                return DSA_SUCCESS;
            }
        }
        // if (sem_post(wq.sem) < 0) {
        //     spdlog::error("Failed to release semaphore: {}", strerror(errno));
        //     return DSA_FAILURE;
        // }
        return DSA_FAILURE;
    }

    // //  todo: remove wq, desc
    // inline int wait(struct WorkQueue & , struct dsa_hw_desc & , volatile uint8_t *comp, int n_left) {
    //     int ret = 0;
    //     int r;

    //     if (waitMethod == YIELD) {
    //         spdlog::debug("waitMethod: YIELD");
    //         while (*comp == 0) {
    //             // sched_yield();
    //             usleep(n_left / 100);
    //             spdlog::debug("waitMethod: YIELD usleep");
    //         }
    //     } else {
    //         spdlog::debug("waitMethod: BUSYPOLL");
    //         while (*comp == 0)
    //             _mm_pause();
    //             spdlog::debug("waitMethod: BUSYPOLL _mm_pause");
    //     }

    //     if (__builtin_expect(*comp == DSA_COMP_SUCCESS, 1)) {
    //         return DSA_SUCCESS;
    //     } else {
    //         return DSA_FAILURE;
    //     }
    // }

    inline unsigned char enqcmd(struct dsa_hw_desc *desc, volatile void *reg) {
        unsigned char retry;

        asm volatile(".byte 0xf2, 0x0f, 0x38, 0xf8, 0x02\t\n"
                "setz %0\t\n"
                : "=r"(retry) : "a" (reg), "d" (desc));
        return retry;
    }

    static __always_inline void __umonitor(const volatile void *addr) {
        asm volatile(".byte 0xf3, 0x48, 0x0f, 0xae, 0xf0" : : "a"(addr));
    }

    static __always_inline int __umwait(unsigned long timeout, unsigned int state) {
        uint8_t r;
        uint32_t timeout_low = (uint32_t)timeout;
        uint32_t timeout_high = (uint32_t)(timeout >> 32);

        asm volatile(".byte 0xf2, 0x48, 0x0f, 0xae, 0xf1\t\n"
            "setc %0\t\n"
            : "=r"(r)
            : "c"(state), "a"(timeout_low), "d"(timeout_high));
        return r;
    }

    static __always_inline void umwait(const volatile uint8_t *comp) {
        static constexpr unsigned long dto_umwait_delay = 100000;

        __umonitor(comp);

        // Hardware never writes 0 to this field. Software should initialize this field to 0
        // so it can detect when the completion record has been written
        if (*comp == 0) {
            uint64_t delay = __rdtsc() + dto_umwait_delay;

            __umwait(delay, UMWAIT_STATE);
        }
    }
};

#endif // DSA_HPP