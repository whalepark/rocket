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

#define TIMESPEC_SUBTRACT(result, end, start) do { \
    if ((end)->tv_nsec < (start)->tv_nsec) { \
        (result)->tv_sec = (end)->tv_sec - (start)->tv_sec - 1; \
        (result)->tv_nsec = (end)->tv_nsec - (start)->tv_nsec + 1000000000; \
    } else { \
        (result)->tv_sec = (end)->tv_sec - (start)->tv_sec; \
        (result)->tv_nsec = (end)->tv_nsec - (start)->tv_nsec; \
    } \
} while(0)

#define TIMESPEC_ADD(result, end, start) do { \
    if ((end)->tv_nsec + (start)->tv_nsec >= 1000000000) { \
        (result)->tv_sec = (end)->tv_sec + (start)->tv_sec + 1; \
        (result)->tv_nsec = (end)->tv_nsec + (start)->tv_nsec - 1000000000; \
    } else { \
        (result)->tv_sec = (end)->tv_sec + (start)->tv_sec; \
        (result)->tv_nsec = (end)->tv_nsec + (start)->tv_nsec; \
    } \
} while(0)

#define MAX_MEM_OP_COUNT 200

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

thread_local static int mem_op_cnt[NUM_DEFINED_MEM_OPS] = {0,};
char const * IPC_TYPE = NULL;
char const * IPC_ROLE = NULL;



static uint32_t mem_op_operand_size_list[MEM_OPS_FOR_OPERAND_SIZES][200];
static uint32_t mem_op_operation_count_list[MEM_OPS_FOR_OPERAND_SIZES] = {0,};


void __attribute__((constructor)) library_init(void)
{
    fprintf(stderr, "GLIBC mem op is override!\n");
    IPC_TYPE = getenv("IPC_TYPE");
    if (IPC_TYPE == NULL) {
        IPC_TYPE = "unknown";
    }
    IPC_ROLE = getenv("IPC_ROLE");
    if (IPC_ROLE == NULL) {
        IPC_ROLE = "unknown";
    }
}

void safe_print(const char* formatted_string, const char const * ipc_type, const char const * ipc_role, const char * func, size_t chunk_size) {
    pthread_mutex_lock(&lock);
    fprintf(stderr, formatted_string, ipc_type, ipc_role, func, chunk_size);
    pthread_mutex_unlock(&lock);
}

void *memset(void *str, int c, size_t n) {
    static void* (*real_memset)(void *, int, size_t) = NULL;
    if (!real_memset)
        real_memset = dlsym(RTLD_NEXT, "memset");

    void *p = real_memset(str, c, n);
    mem_op_cnt[OP_MEMSET]++;
    if (n > 1024) {
        // safe_print("[results/size/%s/%s/%s] size=%d\n", IPC_TYPE, IPC_ROLE, __func__, n);
        mem_op_operand_size_list[OP_MEMSET][mem_op_operation_count_list[OP_MEMSET]] = n;
        mem_op_operation_count_list[OP_MEMSET]++;
    }
    return p;
}

void *memcpy(void *dest, const void *src, size_t n) {
    static void* (*real_memcpy)(void *, const void *, size_t) = NULL;
    if (!real_memcpy)
        real_memcpy = dlsym(RTLD_NEXT, "memcpy");

    void *p = real_memcpy(dest, src, n);
    mem_op_cnt[OP_MEMCPY]++;
    
    if (n > 1024) {
        // safe_print("[results/size/%s/%s/%s] size=%d\n", IPC_TYPE, IPC_ROLE, __func__, n);
        mem_op_operand_size_list[OP_MEMSET][mem_op_operation_count_list[OP_MEMSET]] = n;
        mem_op_operation_count_list[OP_MEMSET]++;
    }
    return p;
}

void *memmove(void *dest, const void *src, size_t n) {
    static void* (*real_memmove)(void *, const void *, size_t) = NULL;
    if (!real_memmove)
        real_memmove = dlsym(RTLD_NEXT, "memmove");

    void *p = real_memmove(dest, src, n);

    mem_op_cnt[OP_MEMMOVE]++;
    
    if (n > 1024) {
        // safe_print("[results/size/%s/%s/%s] size=%d\n", IPC_TYPE, IPC_ROLE, __func__, n);
        mem_op_operand_size_list[OP_MEMSET][mem_op_operation_count_list[OP_MEMSET]] = n;
        mem_op_operation_count_list[OP_MEMSET]++;
    }
    return p;
}

// char *strchr(const char *str, int c) {
//     static char* (*real_strchr)(const char *, int) = NULL;
//     if (!real_strchr)
//         real_strchr = dlsym(RTLD_NEXT, "strchr");

//     char *p = real_strchr(str, c);

//     mem_op_cnt[OP_STRCHR]++;
//     safe_print("[result/size/%s/%s/%s] size=%d\n", IPC_TYPE, IPC_ROLE, __func__, n);
//     return p;
// }

// size_t strlen(const char *str) {
//     static size_t (*real_strlen)(const char *) = NULL;
//     if (!real_strlen)
//         real_strlen = dlsym(RTLD_NEXT, "strlen");

//     size_t n = real_strlen(str);

//     mem_op_cnt[OP_STRLEN]++;
    
//     if (n > 1024)
//         safe_print("[results/size/%s/%s/%s] size=%d\n", IPC_TYPE, IPC_ROLE, __func__, n);
//     return n;
// }

// void *malloc(size_t size) {
//     static void* (*real_malloc)(size_t) = NULL;
//     if (!real_malloc)
//         real_malloc = dlsym(RTLD_NEXT, "malloc");

//     char const * logging_on = getenv("LOGGING_ON");
//     if (logging_on == NULL) {
//         void *p = real_malloc(size);
//         return p;
//     } else {
//         struct timespec start, end, elapsed;
//         clock_gettime(CLOCK_MONOTONIC, &start);
//         void *p = real_malloc(size);
//         clock_gettime(CLOCK_MONOTONIC, &end);
//         TIMESPEC_SUBTRACT(&elapsed, &end, &start);
//         long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
//         // safe_print("%s=%lld\n", "malloc", nsec);
//         TIMESPEC_ADD(&malloc_time, &malloc_time, &elapsed);
//         return p;
//     }
// }

// void *realloc(void *ptr, size_t size) {
//     static void* (*real_realloc)(void *, size_t) = NULL;
//     if (!real_realloc)
//         real_realloc = dlsym(RTLD_NEXT, "realloc");

//     char const * logging_on = getenv("LOGGING_ON");
//     if (logging_on == NULL) {
//         void *p = real_realloc(ptr, size);
//         return p;
//     } else {
//         struct timespec start, end, elapsed;
//         clock_gettime(CLOCK_MONOTONIC, &start);
//         void *p = real_realloc(ptr, size);
//         clock_gettime(CLOCK_MONOTONIC, &end);
//         TIMESPEC_SUBTRACT(&elapsed, &end, &start);
//         long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
//         // safe_print("%s=%lld\n", "realloc", nsec);
//         TIMESPEC_ADD(&realloc_time, &realloc_time, &elapsed);
//         return p;
//     }
// }

// void *memchr(const void *str, int c, size_t n) {
//     static void* (*real_memchr)(const void *, int, size_t) = NULL;
//     if (!real_memchr)
//         real_memchr = dlsym(RTLD_NEXT, "memchr");

//     void *p = real_memchr(str, c, n);

//     mem_op_cnt[OP_MEMCHR]++;
    
//     if (n > 1024)
//         safe_print("[results/size/%s/%s/%s] size=%d\n", IPC_TYPE, IPC_ROLE, __func__, n);
//     return p;
// }

int memcmp(const void *str1, const void *str2, size_t n) {
    static int (*real_memcmp)(const void *, const void *, size_t) = NULL;
    if (!real_memcmp)
        real_memcmp = dlsym(RTLD_NEXT, "memcmp");

    int c = real_memcmp(str1, str2, n);

    mem_op_cnt[OP_MEMCMP]++;
    
    if (n > 1024) {
        // safe_print("[results/size/%s/%s/%s] size=%d\n", IPC_TYPE, IPC_ROLE, __func__, n);
        mem_op_operand_size_list[OP_MEMSET][mem_op_operation_count_list[OP_MEMSET]] = n;
        mem_op_operation_count_list[OP_MEMSET]++;
    }
    return c;
}

// char *strncpy(char *dest, const char *src, size_t n) {
//     static char* (*real_strncpy)(char *, const char *, size_t) = NULL;
//     if (!real_strncpy)
//         real_strncpy = dlsym(RTLD_NEXT, "strncpy");

//     char *p = real_strncpy(dest, src, n);

//     mem_op_cnt[OP_STRNCPY]++;
    
//     if (n > 1024)
//         safe_print("[results/size/%s/%s/%s] size=%d\n", IPC_TYPE, IPC_ROLE, __func__, n);
//     return p;
// }

// int msgsnd(int msqid, const void *msgp, size_t msgsz, int msgflg) {
//     static int (*real_msgsnd)(int, const void *, size_t, int) = NULL;
//     if (!real_msgsnd)
//         real_msgsnd = dlsym(RTLD_NEXT, "msgsnd");

//     char const * logging_on = getenv("LOGGING_ON");
//     if (logging_on == NULL) {
//         int n = real_msgsnd(msqid, msgp, msgsz, msgflg);
//         return n;
//     } else {
//         struct timespec start, end, elapsed;
//         clock_gettime(CLOCK_MONOTONIC, &start);
//         int n = real_msgsnd(msqid, msgp, msgsz, msgflg);
//         clock_gettime(CLOCK_MONOTONIC, &end);
//         TIMESPEC_SUBTRACT(&elapsed, &end, &start);
//         long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
//         // safe_print("%s=%lld\n", "msgsnd", nsec);
//         TIMESPEC_ADD(&msgsnd_time, &msgsnd_time, &elapsed);
//         return n;
//     }
// }

// ssize_t msgrcv(int msqid, void *msgp, size_t msgsz, long msgtyp, int msgflg) {
//     static ssize_t (*real_msgrcv)(int, void *, size_t, long, int) = NULL;
//     if (!real_msgrcv)
//         real_msgrcv = dlsym(RTLD_NEXT, "msgrcv");

//     char const * logging_on = getenv("LOGGING_ON");
//     if (logging_on == NULL) {
//         ssize_t n = real_msgrcv(msqid, msgp, msgsz, msgtyp, msgflg);
//         return n;
//     } else {
//         struct timespec start, end, elapsed;
//         clock_gettime(CLOCK_MONOTONIC, &start);
//         ssize_t n = real_msgrcv(msqid, msgp, msgsz, msgtyp, msgflg);
//         clock_gettime(CLOCK_MONOTONIC, &end);
//         TIMESPEC_SUBTRACT(&elapsed, &end, &start);
//         long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
//         // safe_print("%s=%lld\n", "msgrcv", nsec);
//         TIMESPEC_ADD(&msgrcv_time, &msgrcv_time, &elapsed);
//         return n;
//     }
// }


void get_memop_summary(int * memop_count_list, struct timespec * cummulative_time_list) {
    for (int i = 0; i < MEM_OPS_FOR_OPERAND_SIZES; i++) {
        memop_count_list[i] = mem_op_cnt[i];
    }
}

int get_operand_size(uint32_t operation_count_list[MEM_OPS_FOR_OPERAND_SIZES],
                     uint32_t* operand_size_list[MEM_OPS_FOR_OPERAND_SIZES],
                     int reset_operand_sizes) {
    for (int op = 0; op < MEM_OPS_FOR_OPERAND_SIZES; op++) {
        if (reset_operand_sizes) {
            mem_op_operation_count_list[op] = 0;
        }
        if (operation_count_list) {
            int max_count = operation_count_list[op] = mem_op_operation_count_list[op];

            if (operation_count_list[op] > MAX_MEM_OP_COUNT) {
                max_count = MAX_MEM_OP_COUNT;
            }
            operand_size_list[op] = malloc(max_count * sizeof(uint32_t));
            for (int c = 0; c < max_count; c++) {
                operand_size_list[op][c] = mem_op_operand_size_list[op][c];
            }
        }
    }
    return 0;
}