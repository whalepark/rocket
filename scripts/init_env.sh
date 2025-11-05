#!/bin/bash

export DEBIAN_FRONTEND=noninteractive
export LOCAL_INSTALL_DIR=$HOME/.local # this should be added to your $PATH

SCRIPT=$(basename "$0")
SCRIPTDIR=$(dirname "$(realpath "$0")")
ROOTDIR=$(realpath "$SCRIPTDIR/..")

mkdir -p ${HOME}/.local/{bin,lib,include,share}

main () {
    # download_dataset # for vision transformer experiments
    # # # build_redis
    # install_opencv
    # install_prerequisite_packages
    # install_xgboost
    # # # install_abseil
    # # # install_protobuf
    # # # install_grpc
    # # install_utils
    # # install_dto
    # install_latest_papi
    # build_perf
    # # install_vtune
    # # # hello_world_vtune
    # # # configure_vtune_webui
    install_milvus_sdk
}

install_xgboost() {
    # 1. install xgboost
    sudo apt-get update -y
    sudo apt-get install -y \
        build-essential \
        cmake \
        python3-pip \
        python3-dev
    git clone --recursive https://github.com/dmlc/xgboost "${ROOTDIR}/tmp/xgboost"
    cd "${ROOTDIR}/tmp/xgboost"
    mkdir build && cd build
    cmake .. -DUSE_CUDA=OFF -DCMAKE_INSTALL_PREFIX=$HOME/.local
    make -j$(nproc)
    sudo make install
}

build_redis() {
    local store_dir=$(pwd)
    cd "${ROOTDIR}"
    # rm -rf redis
    # git clone https://github.com/whalepark/redis.git
    cd redis
    # git checkout tags/7.4.1 -b misun-memcpy-exp
    git reset --hard
    make clean
    _create_memcpy_wrapper "$(pwd)"
    find src/ -name "*.c" -exec sed -i 's/\bmemcpy\s*(\([^)]*\))/memcpy_wrapper(\1, __FILE__, __LINE__)/g' {} +
    find src/ -name "*.c" -exec sed -i 's/\bmemmove\s*(\([^)]*\))/memmove_wrapper(\1, __FILE__, __LINE__)/g' {} +
    # _substitute_makefile "$(pwd)"
    # make CFLAGS="-include $(pwd)/src/memcpy_wrapper.h" -j $(nproc)
    make -j $(nproc)
    # # ls -alh src/memcpy_wrapper.h
    # # cat src/memcpy_wrapper.h


    # # # git add .
    # # # git commit -m "Describe your changes"
    # # # git push origin misun-memcpy-exp

    # # ./src/redis-server
    # # ./src/redis-cli
    # # PING ---> PONG
    # # make test

    cd "${store_dir}"
}

_substitute_makefile() {
    local redis_dir=$1
    local makefile_path="${redis_dir}/Makefile"
    cat - <<'EOF' > ${makefile_path}
# Top level makefile, the real stuff is at ./src/Makefile and in ./modules/Makefile

SUBDIRS = src
ifeq ($(BUILD_WITH_MODULES), yes)
	SUBDIRS += modules
endif

default: all

.DEFAULT:
	for dir in $(SUBDIRS); do \
		if [ $$dir = "src" ]; then \
			$(MAKE) -C $$dir CFLAGS+=" -include src/memcpy_wrapper.h" $@; \
		else \
			$(MAKE) -C $$dir $@; \
		fi; \
	done

install:
	for dir in $(SUBDIRS); do $(MAKE) -C $$dir $@; done

.PHONY: install
EOF
    
}

_create_memcpy_wrapper() {
    local redis_dir=$1
    local wrapper_path="${redis_dir}/src/memcpy_wrapper.h"
    cat - <<'EOF' > ${wrapper_path}
#ifndef MEMCPY_WRAPPER_H
#define MEMCPY_WRAPPER_H

#include <string.h>
#include <stdio.h>
#include <sys/time.h>

#define timersub(a, b, result)						      \
  do {									      \
    (result)->tv_sec = (a)->tv_sec - (b)->tv_sec;			      \
    (result)->tv_usec = (a)->tv_usec - (b)->tv_usec;			      \
    if ((result)->tv_usec < 0) {					      \
      --(result)->tv_sec;						      \
      (result)->tv_usec += 1000000;					      \
    }									      \
  } while (0)

void* memcpy_wrapper(void* dest, const void* src, size_t n, const char* file, int line) {
    struct timeval start, end, diff;

    gettimeofday(&start, NULL);
    void* result = memcpy(dest, src, n);
    gettimeofday(&end, NULL);
    timersub(&end, &start, &diff);
    double latency = diff.tv_sec + diff.tv_usec / 1e9;
    if (result != NULL) {
        fprintf(stderr, "memcpy called from %s:%d, size: %zu bytes, latency: %f seconds\n", file, line, n, latency);
    } else {
        fprintf(stderr, "memcpy failed at %s:%d, size: %zu bytes\n", file, line, n);
    }

    return result;
}

void* memmove_wrapper(void* dest, const void* src, size_t n, const char* file, int line) {
    struct timeval start, end, diff;

    gettimeofday(&start, NULL);
    void* result = memmove(dest, src, n);
    gettimeofday(&end, NULL);

    timersub(&end, &start, &diff);
    double latency = diff.tv_sec + diff.tv_usec / 1e9;
    if (result != NULL) {
        fprintf(stderr, "memmove called from %s:%d, size: %zu bytes, latency: %f seconds\n", file, line, n, latency);
    } else {
        fprintf(stderr, "memmove failed at %s:%d, size: %zu bytes\n", file, line, n);
    }

    return result;
}

// void* memcpy_s_wrapper(void* dest, rsize_t dest_size, const void* src, rsize_t count, const char* file, int line) {
//     struct timeval start, end, diff;

//     gettimeofday(&start, NULL);
//     void* result = memcpy_s(dest, dest_size, src, count);
//     gettimeofday(&end, NULL);

//     timersub(&end, &start, &diff);
//     double latency = diff.tv_sec + diff.tv_usec / 1e9;
//     if (result != NULL) {
//         fprintf(stderr, "memcpy_s called from %s:%d, size: %zu bytes, latency: %f seconds\n", file, line, count, latency);
//     } else {
//         fprintf(stderr, "memcpy_s failed at %s:%d, size: %zu bytes\n", file, line, count);
//     }
    
//     return result;
// }
// #define memcpy(dest, src, size) memcpy_wrapper(dest, src, size, __FILE__, __LINE__)
// #define memmove(dest, src, size) memmove_wrapper(dest, src, size, __FILE__, __LINE__)
#endif
EOF
}

download_dataset() {
    
    sudo apt-get update -y
    sudo apt-get install -y \
        libopencv-dev \
        nlohmann-json3-dev \
    wget https://github.com/microsoft/onnxruntime/releases/download/v1.19.2/onnxruntime-linux-x64-1.19.2.tgz
    mkdir -p ~/.local/include ~/.local/lib
    tar -xzf onnxruntime-linux-x64-1.19.2.tgz
    cp -r onnxruntime-linux-x64-1.19.2/include/* ~/.local/include/
    cp -r onnxruntime-linux-x64-1.19.2/lib/* ~/.local/lib/
    rm -rf onnxruntime-linux-x64-1.19.2
    rm onnxruntime-linux-x64-1.19.2.tgz

    # mkdir -p ${ROOTDIR}/resources/dataset
    # wget http://images.cocodataset.org/zips/val2017.zip -P ${ROOTDIR}/resources/dataset
    # unzip ${ROOTDIR}/resources/dataset/val2017.zip -d ${ROOTDIR}/resources/dataset
    # rm ${ROOTDIR}/resources/dataset/val2017.zip

    # docker build --no-cache --debug \
    #     --progress=plain \
    #     -f ${SCRIPTDIR}/get_vit/Dockerfile \
    #     -t get_vit:misun ${SCRIPTDIR}/get_vit

    docker run -v ${ROOTDIR}/resources:/resources \
               -v ${SCRIPTDIR}/get_vit:/get_vit \
                --network host \
                get_vit:misun \
                python3 /get_vit/convert_to_onnx.py /resources
}

install_prerequisite_packages () {
    install prerequisites
    sudo apt install -y cmake
    sudo apt install -y build-essential autoconf libtool pkg-config
    sudo apt-get install libboost-all-dev
}

install_protobuf() {
    local proto_version=25.0
    rm -rf ${ROOTDIR}/tmp/protoc-${proto_version}-linux-x86_64.zip ${LOCAL_INSTALL_DIR}/bin/protoc ${LOCAL_INSTALL_DIR}/include/google
    wget -P ${ROOTDIR}/tmp https://github.com/protocolbuffers/protobuf/releases/download/v${proto_version}/protoc-${proto_version}-linux-x86_64.zip
    unzip -d ${ROOTDIR}/tmp/protobuf ${ROOTDIR}/tmp/protoc-${proto_version}-linux-x86_64.zip
    mv ${ROOTDIR}/tmp/protobuf/bin/protoc ${LOCAL_INSTALL_DIR}/bin/protoc
    mv ${ROOTDIR}/tmp/protobuf/include/* ${LOCAL_INSTALL_DIR}/include/
}

install_grpc() {
    mkdir -p $LOCAL_INSTALL_DIR

    # clone gRPC repository and install it
    local cwd=$(pwd)
    rm -rf "${ROOTDIR}/tmp/grpc"
    git clone --recurse-submodules -b v1.57.0 --depth 1 --shallow-submodules https://github.com/grpc/grpc "${ROOTDIR}/tmp/grpc"
    cd "${ROOTDIR}/tmp/grpc"
    rm -rf cmake/build
    mkdir -p cmake/build
    cd cmake/build
    cmake -DgRPC_INSTALL=ON \
        -DgRPC_BUILD_TESTS=OFF \
        -DCMAKE_INSTALL_PREFIX=$LOCAL_INSTALL_DIR \
        -DBUILD_SHARED_LIBS=ON \
        -DCMAKE_LIBRARY_PATH=$LOCAL_INSTALL_DIR/lib \
        ../..
    make clean; make -j 24
    make install
    ### DBUILD_SHARED_LIBS=ON: for *.so 

    # build examples
    cd ${ROOTDIR}/tmp/grpc/examples/cpp/helloworld
    rm -rf cmake/build; mkdir -p cmake/build
    cd cmake/build
    cmake ../..
    make clean
    
    export LD_LIBRARY_PATH=$LOCAL_INSTALL_DIR/lib:$LD_LIBRARY_PATH # abseil installed locally is needed protoc.
    make -j 24
    ./greeter_server &
    local server_pid=$!
    sleep 3
    ./greeter_client
    kill -9 $server_pid
    unset LD_LIBRARY_PATH

    cd $cwd
}

install_abseil () {
    mkdir -p ${ROOTDIR}/tmp
    rm -rf "${ROOTDIR}/tmp/abseil-cpp"
    git clone https://github.com/abseil/abseil-cpp.git "${ROOTDIR}/tmp/abseil-cpp"
    cd "${ROOTDIR}/tmp/abseil-cpp"
    rm -rf cmake/build
    mkdir -p cmake/build
    cd cmake/build

    # for local install
    cmake -DABSL_BUILD_TESTING=ON \
        -DABSL_USE_GOOGLETEST_HEAD=ON \
        -DCMAKE_CXX_STANDARD=14 \
        -DCMAKE_INSTALL_PREFIX=$LOCAL_INSTALL_DIR \
        -DBUILD_SHARED_LIBS=ON \
        ../..
    make clean; make -j 24

    make install
}

install_dto () {
    # 1. DTO
    rm -rf ${ROOTDIR}/resources/DTO ${ROOTDIR}/dependencies/DTO
    git clone https://github.com/intel/DTO "${ROOTDIR}/resources/DTO"
    mkdir -p "${ROOTDIR}/dependencies"
    cp -R "${ROOTDIR}/resources/DTO" "${ROOTDIR}/dependencies/DTO"
    cd "${ROOTDIR}/dependencies/DTO"
    # make libdto
    make libdto && sudo make install
    make dto-test
    make dto-test-wodto
    read -p "For debugging, recompile DTO manually with -g flag. Press any key to continue..."
    unset LD_LIBRARY_PATH
}

install_opencv() {
    sudo apt update -y
    sudo apt upgrade -y
    sudo apt remove libucx0
    sudo apt install libopencv-dev
    sudo apt install libucx0
}

build_perf() {
    # local kernel_version="6.2.15" # SPR2
    local kernel_version="6.5" # SPR4 (no such tags as 6.5.0)
    local kernel_source_dir="${ROOTDIR}/tmp/linux-${kernel_version}"
    local config_file="/boot/config-6.5.0-41-generic"
    local current_dir="$(pwd)"

    # * I referred to this page: https://eastrivervillage.com/Custom-perf-with-custom-kernel/

    # 1. get the kernel source
    {
        rm -rf "${kernel_source_dir}"
        mkdir -p "${kernel_source_dir}"
        git clone git://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git "${kernel_source_dir}"
        cd "${kernel_source_dir}"
        git checkout v${kernel_version}
        git checkout -b my-custom-change
    }

    # 2. to build perf, these libraries are needed
    {
        sudo apt install libelf-dev libdw-dev
        sudo apt update -y
        sudo apt install -y \
            systemtap-sdt-dev \
            libunwind-dev \
            libslang2-dev \
            libperl-dev \
            libcap-dev \
            libbabeltrace-dev \
            libtraceevent-dev \
            libpfm4-dev
    }

    # 3. copy the config of the current version and build perf
    {
        cp "${config_file}" "${kernel_source_dir}/.config"

        current_dir="$(pwd)"
        cd "${kernel_source_dir}"
        # make oldconfig
        make olddefconfig
        make bzImage -j $(cat /proc/cpuinfo | grep processor | wc -l)

        # build perf
        cd tools/perf
        make -j $(cat /proc/cpuinfo | grep processor | wc -l)

        local perf_dir="${kernel_source_dir}/tools/perf/perf"
        echo "perf is built at ${perf_dir}"
        ${perf_dir} --version
        cp ${perf_dir} $HOME/.local/bin
        cd "${current_dir}"
    }
}

install_utils () {
    # 1. speedlogger - header only
    rm -rf "${ROOTDIR}/tmp/spdlog"
    git clone https://github.com/gabime/spdlog.git "${ROOTDIR}/tmp/spdlog"
    cp -R "${ROOTDIR}/tmp/spdlog/include/spdlog" "${ROOTDIR}/src/include/spdlog"
    rm -rf "${ROOTDIR}/tmp/spdlog"
}

install_milvus_sdk () {
    # export TMPDIR=/nethome/rdubey36/tmp #Temp fix cause /tmp is not writable on violet2
    TMPDIR=${ROOTDIR}/tmp
    mkdir -p "$TMPDIR"
    rm -rf "${ROOTDIR}/tmp/milvus-sdk-cpp"
    git clone -b 2.3 https://github.com/milvus-io/milvus-sdk-cpp.git "${ROOTDIR}/tmp/milvus-sdk-cpp"
    cd "${ROOTDIR}/tmp/milvus-sdk-cpp"
    sed -i 's/set(CMAKE_CXX_STANDARD 14)/set(CMAKE_CXX_STANDARD 17)/' ./CMakeLists.txt
    mkdir build && cd build && cmake -DMILVUS_WITH_GRPC=package \
        -DCMAKE_PREFIX_PATH=$HOME/.local \
        -DCMAKE_LIBRARY_PATH=$HOME/.local/lib \
        -DCMAKE_INCLUDE_PATH=$HOME/.local/include \
        -DCMAKE_CXX_STANDARD=17 \
        -DCMAKE_CXX_STANDARD_REQUIRED=ON \
        -DBUILD_SHARED_LIBS=ON ..
    make -j$(nproc)

    # cp -R "${ROOTDIR}/tmp/milvus-sdk-cpp/src/include/milvus" "${ROOTDIR}/src/include"
    mkdir -p ${ROOTDIR}/.local/lib
    cp "${ROOTDIR}/tmp/milvus-sdk-cpp/build/src/libmilvus_sdk.so" "${HOME}/.local/lib/"
    cp -R "${ROOTDIR}/tmp/milvus-sdk-cpp/src/include/milvus" "${HOME}/.local/include/"
    cd -
}

install_vtune() {
    wget https://registrationcenter-download.intel.com/akdlm/IRC_NAS/dfae6f23-6c90-4b9f-80e2-fa2a5037fe36/l_oneapi_vtune_p_2023.2.0.49485.sh
    sh ./l_oneapi_vtune_p_2023.2.0.49485.sh -a --eula accept --action install --silent --intel-sw-improvement-program-consent decline
    rm -f l_oneapi_vtune_p_2023.2.0.49485.sh

    cat <<'EOF'
vtune is installed under $HOME/intel/oneapi/vtune
`source $HOME/intel/oneapi/setvars.sh` will add vtune and everything to your $PATH
sample application is under $HOME/intel/oneapi/vtune/latest/samples/en/C++/matrix/matrix
EOF
}

install_latest_papi() {
    # 1. install papi
    cd ${ROOTDIR}/tmp
    rm -rf ${ROOTDIR}/tmp/papi
    wget https://icl.utk.edu/projects/papi/downloads/papi-7.1.0.tar.gz
    tar -xzf papi-7.1.0.tar.gz
    cd papi-7.1.0/src
    ./configure --prefix=$LOCAL_INSTALL_DIR
    make -j $(nproc)
    make install
    rm -rf ${ROOTDIR}/tmp/papi
}

configure_vtune_webui () {
    sudo apt-get update -y
    sudo apt-get install -y libstdc++6-dbgsym libgcc1-dbg
    sudo apt-get install -y libgcc1-dbg

    cat <<'EOF'
There is nothing really to configure. Just run the following command and open the web browser at 
vtune-backend --web-port=8080 --allow-remote-access --data-directory=$(pwd)/tmp --enable-server-profiling
vtune-backend --web-port=8080 --allow-remote-access --data-directory=$(pwd)/results --enable-server-profiling

Refer to: https://www.intel.com/content/www/us/en/docs/vtune-profiler/user-guide/2023-2/web-server-ui.html
EOF
}

hello_world_vtune () {
    echo 0 | sudo tee /proc/sys/kernel/yama/ptrace_scope
    vtune -collect hotspots -result-dir tmp/matrix -quiet ~/intel/oneapi/vtune/latest/samples/en/C++/matrix/matrix 
}

main "$@"; exit