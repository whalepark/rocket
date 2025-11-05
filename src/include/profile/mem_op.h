#ifndef MEM_OP_H
#define MEM_OP_H

#ifdef __cplusplus
extern "C" {
#endif


#include <time.h>
#include <stdio.h>
#include <stdint.h>

enum MemoryOperations {
    OP_MEMSET = 0,
    OP_MEMCPY,
    OP_MEMMOVE,
    OP_MEMCMP,
    OP_MEMCHR,
    OP_STRCHR,
    OP_STRLEN,
    OP_MALLOC,
    OP_REALLOC,
    OP_STRCMP,
    OP_STRNCPY,
    NUM_DEFINED_MEM_OPS
};

const char * const apiName[] = {
    [OP_MEMSET]             = "memset",
    [OP_MEMCPY]             = "memcpy",
    [OP_MEMMOVE]            = "memmove",
    [OP_MEMCMP]             = "memcmp",
    [OP_MEMCHR]             = "memchr",
    [OP_STRCHR]             = "strchr",
    [OP_STRLEN]             = "strlen",
    [OP_MALLOC]             = "malloc",
    [OP_REALLOC]            = "realloc",
    [OP_STRCMP]             = "strcmp",
    [OP_STRNCPY]            = "strncpy"
};

#define MEM_OPS_FOR_OPERAND_SIZES   4
// memset, memcpy, memmove, memcmp

#define TIMESPEC_TO_MICROSECONDS(ts) ((ts).tv_sec * 1000000L + (ts).tv_nsec / 1000L)

void get_memop_summary(int * , struct timespec * );
int get_operand_size(uint32_t operation_count_list[MEM_OPS_FOR_OPERAND_SIZES],
                     uint32_t* operand_size_list[MEM_OPS_FOR_OPERAND_SIZES],
                     int reset_operand_sizes);

// inline void print_memop_stats(const int* counts, const struct timespec* cummulativeTime, const char * caller) {

//     for (int i = 0; i<NUM_DEFINED_MEM_OPS; ++i) {
//         long long tot_microseconds = TIMESPEC_TO_MICROSECONDS(cummulativeTime[i]);
//         double avg_microseconds = tot_microseconds/(double)counts[i];

//         fprintf(stderr, "[results/memop/%s/%s] Count=%d TotalTime=%lld Avg=%.3f\n", apiName[i], caller, counts[i], tot_microseconds, avg_microseconds);
//     }
// }


#ifdef __cplusplus
}
#endif

#endif // MEM_OP_H
