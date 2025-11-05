# This dockerfile is to set up dependencies for (and build) rocket on violet machines. 
# This creates a docker image that we can exec into and run commands natively for rocket.

FROM rockylinux:9.2
ENV DEBIAN_FRONTEND=noninteractive

RUN dnf update -y
RUN dnf install -y epel-release

RUN dnf install -y \
    gcc \
    make \
    cmake \
    git \
    python3 \
    python3-pip \
    rsync \
    autoconf \
    libtool \
    pkg-config \
    openssl-devel \   
    nlohmann-json-devel \ 
    glibc-devel \ 
    numactl-devel \
    sudo \
    time 

RUN dnf install -y ocl-icd  

RUN dnf install -y wget

RUN dnf install -y gcc g++

RUN wget https://github.com/microsoft/onnxruntime/releases/download/v1.20.0/onnxruntime-linux-x64-1.20.0.tgz && \
    mkdir -p ~/.local/include ~/.local/lib && \
    tar -xzf onnxruntime-linux-x64-1.20.0.tgz && \
    cp -r onnxruntime-linux-x64-1.20.0/include/* ~/.local/include/ && \
    cp -r onnxruntime-linux-x64-1.20.0/lib/* ~/.local/lib/ && \
    rm -rf onnxruntime-linux-x64-1.20.0 && \
    rm onnxruntime-linux-x64-1.20.0.tgz
RUN dnf install -y vim unzip

RUN wget -O opencv.zip https://github.com/opencv/opencv/archive/4.x.zip && unzip opencv.zip &&\
    mkdir -p build && cd build &&\
    cmake  ../opencv-4.x &&\
    cmake --build . -- -j$(nproc) && \
    make install

RUN yum groupinstall -y "Development Tools" 
RUN yum install -y autoconf automake libtool pkgconf rpm-build rpmdevtools 
RUN yum install -y asciidoc xmlto libuuid-devel zlib-devel openssl-devel

RUN wget https://rpmfind.net/linux/centos-stream/9-stream/BaseOS/x86_64/os/Packages/accel-config-4.1.6-2.el9.x86_64.rpm
RUN wget https://rpmfind.net/linux/centos-stream/9-stream/BaseOS/x86_64/os/Packages/accel-config-libs-4.1.6-2.el9.x86_64.rpm
RUN wget https://rpmfind.net/linux/centos-stream/9-stream/CRB/x86_64/os/Packages/accel-config-devel-4.1.6-2.el9.x86_64.rpm
RUN dnf install -y accel-config-devel-4.1.6-2.el9.x86_64.rpm  accel-config-libs-4.1.6-2.el9.x86_64.rpm accel-config-4.1.6-2.el9.x86_64.rpm 
RUN dnf install -y perf papi papi-devel.x86_64 bc numactl procps-ng
#CRB is powertools
RUN dnf config-manager --enable crb 
# RUN dnf install -y protobuf-devel 

#Install xg-boost
RUN mkdir -p /xgboost && \
    git clone --recursive https://github.com/dmlc/xgboost /xgboost && \
    cd /xgboost && \
    mkdir build && cd build && \
    cmake .. -DUSE_CUDA=OFF && \
    make -j$(nproc) && \
    sudo make install 

RUN dnf install -y fmt fmt-devel
RUN dnf install -y spdlog-devel 

# RUN wget https://rpmfind.net/linux/centos-stream/9-stream/AppStream/x86_64/os/Packages/protobuf-3.14.0-16.el9.x86_64.rpm
# RUN dnf install -y protobuf-3.14.0-16.el9.x86_64.rpm
# RUN dnf install -y protobuf-compiler protobuf-devel grpc-devel abseil-cpp-devel
# RUN echo "Checking for Protobuf CMake files..." && find /usr -name "ProtobufConfig.cmake" -o -name "protobuf-config.cmake" && echo "Done checking." && sleep 3

RUN git clone --recurse-submodules -b v1.57.0 --depth 1 --shallow-submodules https://github.com/grpc/grpc /workspace/grpc && \
    cd /workspace/grpc 
    ##git submodule update --init --recursive

RUN mkdir -p /workspace/grpc/cmake/build && \
    cd /workspace/grpc/cmake/build && \
    cmake -DgRPC_INSTALL=ON \
    -DgRPC_BUILD_TESTS=OFF \
    -DCMAKE_INSTALL_PREFIX=$LOCAL_INSTALL_DIR \
    -DBUILD_SHARED_LIBS=ON \
    -DCMAKE_LIBRARY_PATH=$LOCAL_INSTALL_DIR/lib  ../.. && \
    make -j$(nproc) && \
    sudo make install && ldconfig
    # && \ rm -rf /workspace/grpc # Clean up

#Copy user-perf, xgboost lib  and update cache
RUN mkdir -p /home/misun/.local/bin/
RUN cp /usr/bin/perf /home/misun/.local/bin/
RUN cp /xgboost/lib/libxgboost.so /usr/lib
RUN sudo ldconfig

ENV CMAKE_PREFIX_PATH="/usr/local;/usr"
 
# Set the path so protoc can be located
ENV PATH="/usr/local/bin:$PATH" 

# RUN rm -rf "/tmp/milvus-sdk-cpp"
# RUN git clone -b 2.3 https://github.com/milvus-io/milvus-sdk-cpp.git "/tmp/milvus-sdk-cpp"
# RUN cd "/tmp/milvus-sdk-cpp" &&\
#     mkdir build && cd build && cmake -DMILVUS_WITH_GRPC=package .. &&\
#     make -j$(nproc)

# RUN cp -R "/tmp/milvus-sdk-cpp/src/include/milvus" "~/.local/include"
# RUN cp /tmp/milvus-sdk-cpp/build/src/libmilvus_sdk.a ~/.local/lib/

RUN dnf install -y boost boost-devel
# RUN dnf install -y boost-graph-devel

RUN ldconfig
#All postpocket things now 
RUN mkdir -p /home/misun/postpocket
# RUN dnf install -y boost-devel
WORKDIR /home/misun/postpocket
COPY ./ /home/misun/postpocket

RUN protoc -I=/home/misun/postpocket/src/proto -I/usr/include --cpp_out=/home/misun/postpocket/src/include/proto /home/misun/postpocket/src/proto/somekindaservice.proto 
WORKDIR /home/misun/postpocket/src/build
RUN rm -rf *  # Clean build directory

# RUN echo "export OpenCV_DIR=/build" >> /root/.bashrc && source /root/.bashrc && 
RUN cmake .. && make
# RUN cmake --debug-find .. && make

WORKDIR /home/misun/postpocket

RUN chmod +x ./tmp.sh

ENTRYPOINT ["/bin/bash"]