// #include <cstdio>
#include <cstdlib>
#include <chrono>
// #include <string>
// #include <string_view>
// #include <stdexcept>
// #include <ctime>
// #include <cstring>
// #include <iostream>
// #include <fstream>

void pre_access(char* ptr, size_t size) {
    for (size_t i = 0; i < size; i++) {
        volatile char tmp = ptr[i];
    }
}

// bool get_page_faults(int& minor_faults, int& major_faults) {
//     std::ifstream stat_file("/proc/self/stat");

//     if (!stat_file.is_open()) {
//         std::cerr << "Failed to open /proc/self/stat" << std::endl;
//         return false;
//     }

//     // Skip the initial fields, read directly to the page fault fields.
//     std::string value;
//     for (int i = 1; i <= 11; ++i) {
//         stat_file >> value;
//         if (i == 9) {
//             minor_faults = std::stoi(value);
//         } else if (i == 11) {
//             major_faults = std::stoi(value);
//         }
//     }

//     return true;
// }

// double measure_copy_time(char* dest, char* src, size_t size, int* minor_cnt, int* major_cnt) {
//     int s_minor, s_major, e_minor, e_major;
//     get_page_faults(s_minor, s_major);
//     clock_t start = clock();
//     memcpy(dest, src, size);
//     clock_t end = clock();
//     get_page_faults(e_minor, e_major);
//     *minor_cnt = e_minor - s_minor;
//     *major_cnt = e_major - s_major;
//     return (double)(end - start) / CLOCKS_PER_SEC;
// }

// double case_min_min(char* dest, char* src, size_t size, int* mpf, int* Mpf) {
//     pre_access(src, size); 
//     pre_access(dest, size); 
//     return measure_copy_time(dest, src, size, mpf, Mpf);
// }

// double case_max_min(char* dest, char* src, size_t size, int* mpf, int* Mpf) {
//     pre_access(src, size); 
//     return measure_copy_time(dest, src, size, mpf, Mpf);
// }

// double case_min_max(char* dest, char* src, size_t size, int* mpf, int* Mpf) {
//     pre_access(dest, size);
//     return measure_copy_time(dest, src, size, mpf, Mpf);
// }

// double case_max_max(char* dest, char* src, size_t size, int* mpf, int* Mpf) {
//     return measure_copy_time(dest, src, size, mpf, Mpf);
// }

// double run_case(double (*case_func)(char*, char*, size_t, int*, int*), size_t size, int* mpf, int* Mpf) {
//     char* src = (char*)malloc(size);
//     char* dest = (char*)malloc(size);

//     if (!src || !dest) {
//         fprintf(stderr, "Memory allocation failed\n");
//         free(src);
//         free(dest);
//         return -1.0;
//     }

//     // Fill src with some data
//     for (size_t i = 0; i < size; i++) {
//         src[i] = i % 256;
//     }

//     double duration = case_func(dest, src, size, mpf, Mpf);

//     free(src);
//     free(dest);

//     return duration;
// }

// void print_pagefaults() {
//     std::ifstream stat_file("/proc/self/stat");

//     if (!stat_file.is_open()) {
//         fprintf(stderr, "Failed to open /proc/self/stat\n");
//         return;
//     }

//     std::string value;
//     for (int i = 1; i <= 11; ++i) {
//         stat_file >> value;
//         if (i == 9) {
//             printf("Minor page faults: %s\n", value.c_str());
//         } else if (i == 11) {
//             printf("Major page faults: %s\n", value.c_str());
//         }
//     }
// }

// int main(int argc, char** argv) {
//     size_t size = 1024 * 1024 * 1024;  // 1GB
//     std::string_view test(argv[1]);
//     int mpf, Mpf;

//     if (test == "min_min") {
//         print_pagefaults();
//         double duration = run_case(case_min_min, size, &mpf, &Mpf);
//         print_pagefaults();
//         printf("Time for case_min_min: %.2f s, mPF=%d, MPF=%d\n", duration, mpf, Mpf);
//     } else if (test == "min_max") {
//         double duration = run_case(case_min_max, size, &mpf, &Mpf);
//         printf("Time for case_min_min: %.2f s, mPF=%d, MPF=%d\n", duration, mpf, Mpf);
//     } else if (test == "max_min") {
//         double duration = run_case(case_max_min, size, &mpf, &Mpf);
//         printf("Time for case_min_min: %.2f s, mPF=%d, MPF=%d\n", duration, mpf, Mpf);
//     } else if (test == "max_max") {
//         double duration = run_case(case_max_max, size, &mpf, &Mpf);
//         printf("Time for case_min_min: %.2f s, mPF=%d, MPF=%d\n", duration, mpf, Mpf);
//     } else {
//         fprintf(stderr, "Invalid test case\n");
//         throw std::runtime_error("Invalid test case");
//     }
//     // print_pagefaults();

//     return 0;
// }

#include <cstring>
#include <iostream>
#include <sys/mman.h>

#define DATA_SIZE (1024*1024)  // 100 MB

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

void perform_copy(char* src, char* dest, bool use_madvise) {
    // if (use_madvise) {
    //     madvise(src, DATA_SIZE, MADV_DONTNEED);
    //     madvise(dest, DATA_SIZE, MADV_DONTNEED);
    // }

    int major_start, minor_start, major_end, minor_end;
    get_page_faults(major_start, minor_start);

    auto start = std::chrono::high_resolution_clock::now();
    std::memcpy(dest, src, DATA_SIZE);
    auto end = std::chrono::high_resolution_clock::now();

    get_page_faults(major_end, minor_end);

    std::cout << "\tPage faults during copy (major, minor): (" << (major_end - major_start) << ", " << (minor_end - minor_start) << ")\n";
    std::cout << "\tTime taken: " << std::chrono::duration_cast<std::chrono::microseconds>(end - start).count() << " us\n";
}

int main(int argc, char** argv) {
    // system("echo 3 > /proc/sys/vm/drop_caches");
    char* src = (char*)std::malloc(DATA_SIZE);
    char* dest = (char*)std::malloc(DATA_SIZE);

    // std::memset(src, 0, DATA_SIZE); // initialize source memory
    if (atoi(argv[1])) {
        pre_access(src, DATA_SIZE);
        pre_access(dest, DATA_SIZE);
        std::cout << "With preaccess: \n";
    } else {
        std::cout << "Without preaccess: \n";
    }
    for (int i = 0; i < atoi(argv[2]); i++) {
        perform_copy(src, dest, false);
    }

    std::free(src);
    std::free(dest);

    // system("echo 3 > /proc/sys/vm/drop_caches");

    // src = (char*)std::malloc(DATA_SIZE);
    // dest = (char*)std::malloc(DATA_SIZE);

    // // std::memset(src, 0, DATA_SIZE); // initialize source memory
    // std::cout << "\nWithout preaccess:\n";
    // perform_copy(src, dest, true);

    // std::free(src);
    // std::free(dest);

    return 0;
}