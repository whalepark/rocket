#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <dlfcn.h>
#include <pthread.h>
#include <threads.h>
#include "profile/mem_op.h"

void get_memop_summary(int * memop_count_list, struct timespec * cummulative_time_list) {
    return;
}


int get_operand_size(uint32_t operation_count_list[MEM_OPS_FOR_OPERAND_SIZES],
                     uint32_t* operand_size_list[MEM_OPS_FOR_OPERAND_SIZES],
                     int reset_operand_sizes) {
    return 0;
}