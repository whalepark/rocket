#include <cstdlib>
#include <chrono>
#include <cstring>
#include <iostream>
#include <unistd.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <vector>
#include <cmath>
// #include <papi.h>
#include <cstdio>
#include <pthread.h>
#include <atomic>

#define DATA_SIZE (1024*1024)  // 100 MB
#define ITERATION 100
#define PAGESIZE 4096

enum {
    MEMCPY = 0,
    MEMCPY_AFTER_MARK_DIRTY_EACH_PAGE = 1,
    MEMCPY_AFTER_MLOCKALL = 2,
    MEMCPY_TO_THE_SAME_ADDRESS = 3,
    MEMCPY_PLUS_MLOCK = 4,
    // Here
    MEMCPY_WITH_MATMUL_WITHOUT_PINNING = 5,
    MEMCPY_WITH_MATMUL_WITH_PINNING = 6,
    MEMCPY_WITH_MATMUL_PLUS_PINNING = 7,
    // MATMUL_PAPI = 6,
    // Under THP, it doesn't need to be implemented
    MEMCPY_HUGEPAGE = 101,
    MEMCPY_HUGEPAGE_AFTER_MARK_DIRTY_EACH_PAGE = 102,
    MEMCPY_HUGEPAGE_AFTER_MLOCKALL = 103,
}; // update to exp_wrapper.sh too

const char * const exp_name[] = {
    "memcpy",
    "memcpy_after_mark_dirty_each_page",
    "memcpy_after_mlockall",
    "memcpy_to_the_same_address",
    "memcpy_plus_mlock",
    "memcpy_with_matmul_without_pinning",
    "memcpy_with_matmul_with_pinning",
    "memcpy_with_matmul_plus_pinning",
    // "memcpy_hugepage",
    // "memcpy_hugepage_after_mark_dirty_each_page",
    // "memcpy_hugepage_after_mlockall",
};

void get_page_faults(int& major, int& minor);
long long int get_mean(std::vector<int>& times);
long long int get_stdev(std::vector<int>& times);
void mat_mul(int size);
void print_cache_info();

void memcpy_experiment(char * src,
                       char * dest,
                       int pagesize,
                       int numPages,
                       std::vector<int>& time);
void memcpy_after_mark_dirty_each_page_experiment(char * src,
                                                  char * dest,
                                                  int pagesize,
                                                  int numPages,
                                                  std::vector<int>& time);
void memcpy_after_mlockall_experiment(char * src,
                                      char * dest,
                                      int pagesize,
                                      int numPages,
                                      std::vector<int>& time);

void memcpy_to_the_same_address_experiment(char * src,
                                           char * dest,
                                           int pagesize,
                                           int numPages,
                                           std::vector<int>& time);

void memcpy_plus_mlock_experiment(char * src,
                                  char * dest,
                                  int pagesize,
                                  int numPages,
                                  std::vector<int>& time);

void memcpy_with_matmul_without_pinning_experiment(char * src,
                                                   char * dest,
                                                   int pagesize,
                                                   int numPages,
                                                   std::vector<int>& time);

void memcpy_with_matmul_with_pinning_experiment(char * src,
                                                char * dest,
                                                int pagesize,
                                                int numPages,
                                                std::vector<int>& time);

void memcpy_with_matmul_plus_pinning_experiment(char * src,
                                                char * dest,
                                                int pagesize,
                                                int numPages,
                                                std::vector<int>& time);

void run_matmul(void* arg);
void print_results(int exp_num, std::vector<int>& times, int numPages);

// int EventSet = PAPI_NULL;
std::atomic<int> matmul_count(0);
std::atomic<bool> cancel_flag(false);
int whole_duration;

int main(int argc, char** argv) {
    long pagesize = PAGESIZE;

    int command = atoi(argv[1]); // ./command {1,2,3,4,...} [NUMPAGES]
    int ret = 0;
    char *src, *dest;
    std::vector<int> times;

    int numPages = 100; // default = 400k copy
    if (argc == 3) {
        numPages = atoi(argv[2]);
    }

    ret = posix_memalign((void**)&src, pagesize, pagesize * numPages * ITERATION);
    if (ret) {
        perror("posix_memalign");
        return 1;
    }
    ret = posix_memalign((void**)&dest, pagesize, pagesize * numPages * ITERATION);
    if (ret) {
        perror("posix_memalign");
        return 1;
    }

    switch (command) {
    case MEMCPY:
        fprintf(stderr, "case 0: doing nothing\n");
        memcpy_experiment(src, dest, pagesize, numPages, times);
        break;
    case MEMCPY_AFTER_MARK_DIRTY_EACH_PAGE:
        fprintf(stderr, "case 1: prevent pagefaults by marking\n");
        memcpy_after_mark_dirty_each_page_experiment(src,
                                                     dest,
                                                     pagesize,
                                                     numPages,
                                                     times);
        break;
    case MEMCPY_AFTER_MLOCKALL:
        fprintf(stderr, "case 2: page pinning\n");
        memcpy_after_mlockall_experiment(src,
                                         dest,
                                         pagesize,
                                         numPages,
                                         times);
        break;
    case MEMCPY_TO_THE_SAME_ADDRESS:
        fprintf(stderr, "case 3: to the same address\n");
        memcpy_to_the_same_address_experiment(src,
                                              dest,
                                              pagesize,
                                              numPages,
                                              times);
        break;
    case MEMCPY_PLUS_MLOCK:
        fprintf(stderr, "case 4: measure mlock\n");
        memcpy_plus_mlock_experiment(src,
                                     dest,
                                     pagesize,
                                     numPages,
                                     times);
        break;
    case MEMCPY_WITH_MATMUL_WITHOUT_PINNING:
        fprintf(stderr, "case 5: matmul without pinning\n");
        memcpy_with_matmul_without_pinning_experiment(src,
                                                      dest,
                                                      pagesize,
                                                      numPages,
                                                      times);
        break;
    case MEMCPY_WITH_MATMUL_WITH_PINNING:
        fprintf(stderr, "case 6: matmul with pinning\n");
        memcpy_with_matmul_with_pinning_experiment(src,
                                                   dest,
                                                   pagesize,
                                                   numPages,
                                                   times);
        break;
    case MEMCPY_WITH_MATMUL_PLUS_PINNING:
        fprintf(stderr, "case 7: matmul with pinning\n");
        memcpy_with_matmul_plus_pinning_experiment(src,
                                                   dest,
                                                   pagesize,
                                                   numPages,
                                                   times);
        break;
    // case MATMUL_PAPI:
    //     fprintf(stderr, "case 6: matmul with papi\n");
    //     break;
    default:
        fprintf(stderr, "default\n");
        break;
    }

    free(src);
    free(dest);
    print_results(command, times, numPages);
    fprintf(stderr, "mean_time=%lld, stdev=%lld", get_mean(times), get_stdev(times));
    if (cancel_flag) {
        fprintf(stderr, ", matmul_count_per_sec=%f\n", matmul_count.load()/double(whole_duration) * 1000000);
    } else {
        fprintf(stderr, "\n");
    }
    return 0;
}

void memcpy_experiment(char * src,
                       char * dest,
                       int pagesize,
                       int numPages,
                       std::vector<int>& time) {
    for (int i = 0; i<ITERATION; i++) {
        char * localSrc = src + i * pagesize * numPages;
        char * localDest = dest + i * pagesize * numPages;
        
        auto start = std::chrono::high_resolution_clock::now();
        memcpy(localSrc, localDest, pagesize * numPages);
        auto end =  std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        time.push_back(elapsed);
    }
}

void memcpy_after_mark_dirty_each_page_experiment(char * src,
                                                  char * dest,
                                                  int pagesize,
                                                  int numPages,
                                                  std::vector<int>& time) {
    for (int i = 0; i<ITERATION; i++) {
        char * localSrc = src + i * pagesize * numPages;
        char * localDest = dest + i * pagesize * numPages;
        for (int i=0; i<numPages; i++) {
            localSrc[i * pagesize] = 1;
            localDest[i * pagesize] = 1;
        }
        auto start = std::chrono::high_resolution_clock::now();
        memcpy(localSrc, localDest, pagesize * numPages);
        auto end =  std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        time.push_back(elapsed);
    }
}

void memcpy_after_mlockall_experiment(char * src,
                                      char * dest,
                                      int pagesize,
                                      int numPages,
                                      std::vector<int>& time) {
    mlockall(MCL_CURRENT | MCL_FUTURE);
    for (int i = 0; i<ITERATION; i++) {
        char * localSrc = src + i * pagesize * numPages;
        char * localDest = dest + i * pagesize * numPages;
        // mlock(localSrc, pagesize * numPages);
        // mlock(localDest, pagesize * numPages);
        auto start = std::chrono::high_resolution_clock::now();
        memcpy(localSrc, localDest, pagesize * numPages);
        auto end =  std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        time.push_back(elapsed);
    }
}

void memcpy_to_the_same_address_experiment(char * src,
                                           char * dest,
                                           int pagesize,
                                           int numPages,
                                           std::vector<int>& time) {
    for (int i = 0; i<ITERATION; i++) {
        char * localSrc = src;
        char * localDest = dest;
        auto start = std::chrono::high_resolution_clock::now();
        memcpy(localSrc, localDest, pagesize * numPages);
        auto end =  std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        time.push_back(elapsed);
    }
}

void memcpy_plus_mlock_experiment(char * src,
                                  char * dest,
                                  int pagesize,
                                  int numPages,
                                  std::vector<int>& time) {
    for (int i = 0; i<ITERATION; i++) {
        char * localSrc = src + i * pagesize * numPages;
        char * localDest = dest + i * pagesize * numPages;
        auto start = std::chrono::high_resolution_clock::now();
        mlock(localSrc, pagesize * numPages);
        mlock(localDest, pagesize * numPages);
        memcpy(localSrc, localDest, pagesize * numPages);
        auto end =  std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        time.push_back(elapsed);
        munlock(localSrc, pagesize * numPages);
        munlock(localDest, pagesize * numPages);
    }
}

void memcpy_with_matmul_without_pinning_experiment(char * src,
                                                   char * dest,
                                                   int pagesize,
                                                   int numPages,
                                                   std::vector<int>& time) {
    pthread_t thread;
    auto start_of_benchmark = std::chrono::high_resolution_clock::now();
    if (pthread_create(&thread, NULL, (void* (*)(void*))run_matmul, NULL) != 0) {
        perror("pthread_create");
        exit(EXIT_FAILURE);
    }
    for (int i = 0; i<ITERATION; i++) {
        char * localSrc = src + i * pagesize * numPages;
        char * localDest = dest + i * pagesize * numPages;

        auto start = std::chrono::high_resolution_clock::now();
        memcpy(localSrc, localDest, pagesize * numPages);
        auto end =  std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        time.push_back(elapsed);
    }
    cancel_flag = true;
    auto end_of_benchmark = std::chrono::high_resolution_clock::now();
    whole_duration = std::chrono::duration_cast<std::chrono::microseconds>(end_of_benchmark - start_of_benchmark).count();
    if (pthread_join(thread, NULL) != 0) {
        perror("pthread_join");
        exit(EXIT_FAILURE);
    }
}

void memcpy_with_matmul_with_pinning_experiment(char * src,
                                                char * dest,
                                                int pagesize,
                                                int numPages,
                                                std::vector<int>& time) {
    pthread_t thread;
    if (pthread_create(&thread, NULL, (void* (*)(void*))run_matmul, NULL) != 0) {
        perror("pthread_create");
        exit(EXIT_FAILURE);
    }
    auto start_of_benchmark = std::chrono::high_resolution_clock::now();
    for (int i = 0; i<ITERATION; i++) {
        char * localSrc = src + i * pagesize * numPages;
        char * localDest = dest + i * pagesize * numPages;

        mlock(localSrc, pagesize * numPages);
        mlock(localDest, pagesize * numPages);
        auto start = std::chrono::high_resolution_clock::now();
        memcpy(localSrc, localDest, pagesize * numPages);
        auto end =  std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        time.push_back(elapsed);
        munlock(localSrc, pagesize * numPages);
        munlock(localDest, pagesize * numPages);
    }
    cancel_flag = true;
    auto end_of_benchmark = std::chrono::high_resolution_clock::now();
    whole_duration = std::chrono::duration_cast<std::chrono::microseconds>(end_of_benchmark - start_of_benchmark).count();
    if (pthread_join(thread, NULL) != 0) {
        perror("pthread_join");
        exit(EXIT_FAILURE);
    }
}

void memcpy_with_matmul_plus_pinning_experiment(char * src,
                                                char * dest,
                                                int pagesize,
                                                int numPages,
                                                std::vector<int>& time) {
    pthread_t thread;
    if (pthread_create(&thread, NULL, (void* (*)(void*))run_matmul, NULL) != 0) {
        perror("pthread_create");
        exit(EXIT_FAILURE);
    }
    auto start_of_benchmark = std::chrono::high_resolution_clock::now();
    for (int i = 0; i<ITERATION; i++) {
        char * localSrc = src + i * pagesize * numPages;
        char * localDest = dest + i * pagesize * numPages;

        auto start = std::chrono::high_resolution_clock::now();
        mlock(localSrc, pagesize * numPages);
        mlock(localDest, pagesize * numPages);
        memcpy(localSrc, localDest, pagesize * numPages);
        auto end =  std::chrono::high_resolution_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        time.push_back(elapsed);
        munlock(localSrc, pagesize * numPages);
        munlock(localDest, pagesize * numPages);
    }
    cancel_flag = true;
    auto end_of_benchmark = std::chrono::high_resolution_clock::now();
    whole_duration = std::chrono::duration_cast<std::chrono::microseconds>(end_of_benchmark - start_of_benchmark).count();
    if (pthread_join(thread, NULL) != 0) {
        perror("pthread_join");
        exit(EXIT_FAILURE);
    }
}

void print_results(int exp_num, std::vector<int>& times, int numPages) {
    long long int mean = get_mean(times);
    long long int stdev = get_stdev(times);
    fprintf(stderr, "numPages=%d, mean=%lld, stdev=%lld\n", numPages, mean, stdev);

    int majpf, minpf;
    get_page_faults(majpf, minpf);
    fprintf(stderr, "[results/ubench/pagefaults/%s] numPages=%d, majpf=%d, minpf=%d, ", \
        exp_name[exp_num],
        numPages,
        majpf,
        minpf);
    if (cancel_flag) { // matmul
        fprintf(stderr, "matmul_count=%d, duration_in_usec=%d, ", matmul_count.load(), whole_duration);
    }
    fprintf(stderr, "memcpy_latency=(");
    for (int i=0; i<times.size(); i++) {
        fprintf(stderr, "%d", times[i]);
        if (i != times.size() - 1) {
            fprintf(stderr, ",");
        } else {
            fprintf(stderr, ")\n");
        }
    }
}

void run_matmul(void* arg) {
    while (!cancel_flag) {
        mat_mul(100);
        matmul_count++;
    }
}

void print_cache_info() {
    int fd = open("/sys/devices/system/cpu/cpu0/cache/index0/coherency_line_size", O_RDONLY);
    if (fd == -1) {
        perror("open");
        exit(EXIT_FAILURE);
    }

    char buf[256];
    int ret = read(fd, buf, sizeof(buf));
    if (ret == -1) {
        perror("read");
        exit(EXIT_FAILURE);
    }
    buf[ret] = '\0';

    printf("L1 dcache line size: %s", buf);

    ret = close(fd);
    if (ret == -1) {
        perror("close");
        exit(EXIT_FAILURE);
    }
    fd = open("/sys/devices/system/cpu/cpu0/cache/index2/coherency_line_size", O_RDONLY);
    if (fd == -1) {
        perror("open");
        exit(EXIT_FAILURE);
    }

    ret = read(fd, buf, sizeof(buf));
    if (ret == -1) {
        perror("read");
        exit(EXIT_FAILURE);
    }
    buf[ret] = '\0';

    printf("L2 cache line size: %s", buf);

    ret = close(fd);
    if (ret == -1) {
        perror("close");
        exit(EXIT_FAILURE);
    }
    fd = open("/sys/devices/system/cpu/cpu0/cache/index3/coherency_line_size", O_RDONLY);
    if (fd == -1) {
        perror("open");
        exit(EXIT_FAILURE);
    }

    buf[256];
    ret = read(fd, buf, sizeof(buf));
    if (ret == -1) {
        perror("read");
        exit(EXIT_FAILURE);
    }
    buf[ret] = '\0';

    printf("L3 cache line size: %s", buf);

    ret = close(fd);
    if (ret == -1) {
        perror("close");
        exit(EXIT_FAILURE);
    }
}

void mat_mul(int size) {
    int **a, **b, **c;
    a = (int **)malloc(size * sizeof(int *));
    b = (int **)malloc(size * sizeof(int *));
    c = (int **)malloc(size * sizeof(int *));

    for (int i = 0; i < size; i++) {
        a[i] = (int *)malloc(size * sizeof(int));
        b[i] = (int *)malloc(size * sizeof(int));
        c[i] = (int *)malloc(size * sizeof(int));
    }

    for (int i=0; i<size; i++) {
        for (int j=0; j<size; j++) {
            c[i][j] = 0;
            for (int k=0; k<size; k++) {
                c[i][j] += a[i][k] * b[k][j];
            }
        }
    }
    
    for (int i = 0; i < size; i++) {
        free(a[i]);
        free(b[i]);
        free(c[i]);
    }

    free(a);
    free(b);
    free(c);
}

void get_page_faults(int& major, int& minor) {
    FILE* file = fopen("/proc/self/stat", "r");
    if (file == NULL) {
        perror("fopen");
        exit(EXIT_FAILURE);
    }

    // Skipping fields to reach the desired position
    for (int i = 1; i < 10; ++i) {
        fscanf(file, "%*s");
    }

    fscanf(file, "%d", &minor);
    fscanf(file, "%*s");
    fscanf(file, "%d", &major);

    fclose(file);
}

long long int get_mean(std::vector<int>& times) {
    long long int sum = 0;
    for (int i=0; i<times.size(); i++) {
        sum += times[i];
    }
    return sum / times.size();
}

long long int get_stdev(std::vector<int>& times) {
    long long int mean = get_mean(times);
    long long int sum = 0;
    for (int i=0; i<times.size(); i++) {
        sum += (times[i] - mean) * (times[i] - mean);
    }
    return sqrt(sum / times.size());
}


// for papi
//     // Todo: no papi, perf support for 6.2.15.
//     fprintf(stderr, "case 6: matmul with papi\n");
//     if (PAPI_library_init(PAPI_VER_CURRENT) != PAPI_VER_CURRENT) {
//         std::cerr << "PAPI initialization error!" << std::endl;
//         return 1;
//     }
//     if (PAPI_create_eventset(&EventSet) != PAPI_OK) {
//         std::cerr << "Error creating event set!" << std::endl;
//         return 1;
//     }
//     if (PAPI_add_event(EventSet, PAPI_L1_DCM) != PAPI_OK) {
//         std::cerr << "Error adding event!" << std::endl;
//         return 1;
//     }
//     break;

// if (command == 6) {
//     int retval = PAPI_start(EventSet);
//     if (retval != PAPI_OK) {
//         std::cerr << "PAPI_start() failed!" << std::endl;
//         return 1;
//     }
// }

// if (command == 6) {
//     if (PAPI_stop(EventSet, &value) != PAPI_OK) {
//         std::cerr << "Error stopping counters!" << std::endl;
//         return 1;
//     }        }