#ifndef ASYNC_COPY_HPP
#define ASYNC_COPY_HPP

#include "misc/dsa.hpp"

namespace shmem {
    
class AsyncCopy {
public:
    AsyncCopy(WorkQueue * wq, uint64_t srcAddr, uint64_t dstAddr, uint32_t xferSize, volatile uint8_t * completeStatus) : wq(wq), completeStatus(completeStatus) {
        copyDescriptor.src_addr = srcAddr;
        copyDescriptor.dst_addr = dstAddr;
        copyDescriptor.xfer_size = xferSize;
    }

    struct WorkQueue * wq;
    struct dsa_hw_desc copyDescriptor;
    volatile uint8_t * completeStatus;
}; // class AsyncCopy

}  // namespace shmem
#endif  // ASYNC_COPY_HPP