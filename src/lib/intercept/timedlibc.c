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

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

thread_local static int mem_op_cnt[NUM_DEFINED_MEM_OPS] = {0,};
struct timespec mem_op_time[NUM_DEFINED_MEM_OPS] = {0,};
size_t mem_op_operand_counts[NUM_DEFINED_MEM_OPS] = {0,};

void __attribute__((constructor)) library_init(void)
{
    fprintf(stderr, "GLIBC mem op is override!\n");
}

void safe_print(const char* formatted_string, const char* function_name, long long nanoseconds) {
    pthread_mutex_lock(&lock);
    fprintf(stderr, formatted_string, function_name, nanoseconds);
    pthread_mutex_unlock(&lock);
}

static void* (*real_memset)(void *, int, size_t) = NULL;
void *memset(void *str, int c, size_t n) {
    if (!real_memset)
        real_memset = dlsym(RTLD_NEXT, "memset");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    void *p = real_memset(str, c, n);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld\n", "memset", nsec);
    mem_op_cnt[OP_MEMSET]++;
    TIMESPEC_ADD(&mem_op_time[OP_MEMSET], &mem_op_time[OP_MEMSET], &elapsed);
    return p;
}

static void* (*real_memcpy)(void *, const void *, size_t) = NULL;
void *memcpy(void *dest, const void *src, size_t n) {
    if (!real_memcpy)
        real_memcpy = dlsym(RTLD_NEXT, "memcpy");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    void *p = real_memcpy(dest, src, n);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld,%zu\n", "memcpy", nsec);
    mem_op_cnt[OP_MEMCPY]++;
    TIMESPEC_ADD(&mem_op_time[OP_MEMCPY], &mem_op_time[OP_MEMCPY], &elapsed);
    return p;
}

static void* (*real_memmove)(void *, const void *, size_t) = NULL;
void *memmove(void *dest, const void *src, size_t n) {
    if (!real_memmove)
        real_memmove = dlsym(RTLD_NEXT, "memmove");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    void *p = real_memmove(dest, src, n);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld,%zu\n", "memmove", nsec);
    mem_op_cnt[OP_MEMMOVE]++;
    TIMESPEC_ADD(&mem_op_time[OP_MEMMOVE], &mem_op_time[OP_MEMMOVE], &elapsed);
    return p;
}

static char* (*real_strchr)(const char *, int) = NULL;
char *strchr(const char *str, int c) {
    if (!real_strchr)
        real_strchr = dlsym(RTLD_NEXT, "strchr");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    char *p = real_strchr(str, c);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld\n", "strchr", nsec);
    mem_op_cnt[OP_STRCHR]++;
    TIMESPEC_ADD(&mem_op_time[OP_STRCHR], &mem_op_time[OP_STRCHR], &elapsed);
    return p;
}

static size_t (*real_strlen)(const char *) = NULL;
size_t strlen(const char *str) {
    if (!real_strlen)
        real_strlen = dlsym(RTLD_NEXT, "strlen");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    size_t n = real_strlen(str);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld\n", "strlen", nsec);
    mem_op_cnt[OP_STRLEN]++;
    TIMESPEC_ADD(&mem_op_time[OP_STRLEN], &mem_op_time[OP_STRLEN], &elapsed);
    return n;
}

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

static void* (*real_memchr)(const void *, int, size_t) = NULL;
void *memchr(const void *str, int c, size_t n) {
    if (!real_memchr)
        real_memchr = dlsym(RTLD_NEXT, "memchr");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    void *p = real_memchr(str, c, n);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld\n", "memchr", nsec);
    mem_op_cnt[OP_MEMCHR]++;
    TIMESPEC_ADD(&mem_op_time[OP_MEMCHR], &mem_op_time[OP_MEMCHR], &elapsed);
    return p;
}

static int (*real_memcmp)(const void *, const void *, size_t) = NULL;
int memcmp(const void *str1, const void *str2, size_t n) {
    if (!real_memcmp)
        real_memcmp = dlsym(RTLD_NEXT, "memcmp");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    int c = real_memcmp(str1, str2, n);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld\n", "memcmp", nsec);
    mem_op_cnt[OP_MEMCMP]++;
    TIMESPEC_ADD(&mem_op_time[OP_MEMCMP], &mem_op_time[OP_MEMCMP], &elapsed);
    return c;
}

static int (*real_strcmp)(const char *, const char *) = NULL;
int strcmp(const char *str1, const char *str2) {
    if (!real_strcmp)
        real_strcmp = dlsym(RTLD_NEXT, "strcmp");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    int c = real_strcmp(str1, str2);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld\n", "strcmp", nsec);
    mem_op_cnt[OP_STRCMP]++;
    TIMESPEC_ADD(&mem_op_time[OP_STRCMP], &mem_op_time[OP_STRCMP], &elapsed);
    return c;
}

static char* (*real_strncpy)(char *, const char *, size_t) = NULL;
char *strncpy(char *dest, const char *src, size_t n) {
    if (!real_strncpy)
        real_strncpy = dlsym(RTLD_NEXT, "strncpy");

    struct timespec start, end, elapsed;
    clock_gettime(CLOCK_MONOTONIC, &start);
    char *p = real_strncpy(dest, src, n);
    clock_gettime(CLOCK_MONOTONIC, &end);
    TIMESPEC_SUBTRACT(&elapsed, &end, &start);
    long long nsec = elapsed.tv_sec*1000000000LL + elapsed.tv_nsec;
    // safe_print("%s=%lld\n", "strncpy", nsec);
    mem_op_cnt[OP_STRNCPY]++;
    TIMESPEC_ADD(&mem_op_time[OP_STRNCPY], &mem_op_time[OP_STRNCPY], &elapsed);
    return p;
}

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

void get_memop_summary(int * memop_count_list,
                      struct timespec * cummulative_time_list) {
    for (int i = 0; i < NUM_DEFINED_MEM_OPS; i++) {
        memop_count_list[i] = mem_op_cnt[i];
        cummulative_time_list[i] = mem_op_time[i];
        // operand_size_list[i] = sizes of memcpy operands; <- type: uint32_t *
    }
}


int get_operand_size(uint32_t operation_count_list[MEM_OPS_FOR_OPERAND_SIZES],
                     uint32_t* operand_size_list[MEM_OPS_FOR_OPERAND_SIZES],
                     int reset_operand_sizes) {
    fprintf(stderr, "get_operand_size is not collected in timing mode\n");
    return 0;
}