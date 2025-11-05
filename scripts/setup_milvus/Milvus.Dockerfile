# Use Rocky Linux 9 base image
FROM rockylinux:9.2

# Metadata
LABEL maintainer="richidubey@gatech.edu"
LABEL description="Docker image for developing Milvus C++ SDK on Rocky Linux 9"

# Set environment variables
ENV DEBIAN_FRONTEND=noninteractive

# Install development tools and dependencies
RUN dnf -y update && \
    dnf -y groupinstall "Development Tools" && \
    dnf -y install \
        git \
        gcc \
        gcc-c++ \
        cmake \
        make \
        wget \
        unzip \
        tar \
        which \
        openssl-devel \
        jq 
RUN dnf -y install \ 
        # doxygen \
        # lcov \
        clang \
        clang-tools-extra \
        python3 \
        python3-pip \
        # curl \
        sudo \
        vim \
    && dnf clean all


RUN dnf install -y epel-release && \
dnf config-manager --set-enabled crb
# RUN wget https://rpmfind.net/linux/centos-stream/9-stream/AppStream/x86_64/os/Packages/protobuf-3.14.0-16.el9.x86_64.rpm
# RUN dnf install -y protobuf-3.14.0-16.el9.x86_64.rpm
# RUN dnf install -y protobuf-compiler
# RUN dnf install -y grpc-devel


RUN wget -O opencv.zip https://github.com/opencv/opencv/archive/4.x.zip && unzip opencv.zip &&\
    mkdir -p build && cd build &&\
    cmake  ../opencv-4.x &&\
    cmake --build . -- -j$(nproc) && \
    make install


RUN git clone --recurse-submodules -b v1.57.0 --depth 1 --shallow-submodules https://github.com/grpc/grpc /workspace/grpc && \
    cd /workspace/grpc 
    ##git submodule update --init --recursive

RUN mkdir -p /workspace/grpc/cmake/build && \
    cd /workspace/grpc/cmake/build && \
    cmake -DgRPC_INSTALL=ON \
    -DgRPC_BUILD_TESTS=OFF \
    # -DCMAKE_INSTALL_PREFIX=$LOCAL_INSTALL_DIR \
    -DBUILD_SHARED_LIBS=ON  ../.. && \
    # -DCMAKE_LIBRARY_PATH=$LOCAL_INSTALL_DIR/lib  ../.. && \
    make -j$(nproc) && \
    sudo make install  && \
    sudo ldconfig 
#     # && \ rm -rf /workspace/grp

ENV PATH="/usr/local/bin:$PATH"

# RUN dnf install -y opencv opencv-devel 

RUN dnf install -y fmt-devel spdlog-devel

WORKDIR /
RUN wget https://github.com/microsoft/onnxruntime/releases/download/v1.20.0/onnxruntime-linux-x64-1.20.0.tgz && \
    mkdir -p ~/.local/include ~/.local/lib && \
    tar -xzf onnxruntime-linux-x64-1.20.0.tgz && \
    cp -r onnxruntime-linux-x64-1.20.0/include/* ~/.local/include/ && \
    cp -r onnxruntime-linux-x64-1.20.0/lib/* ~/.local/lib/ && \
    rm -rf onnxruntime-linux-x64-1.20.0 && \
    rm onnxruntime-linux-x64-1.20.0.tgz

RUN dnf install -y pkgconf-pkg-config
ENV CPLUS_INCLUDE_PATH=/root/.local/include
ENV LIBRARY_PATH=/root/.local/lib
ENV LD_LIBRARY_PATH=/usr/local/lib:/root/.local/lib 

ENV CMAKE_PREFIX_PATH=/usr/local:/root/.local

RUN ln -s /root/.local/lib/libonnxruntime.so /usr/local/lib/libonnxruntime.so && \
    ln -s /root/.local/include/onnxruntime_c_api.h /usr/local/include/onnxruntime_c_api.h

# RUN dnf install -y abseil-cpp-devel


RUN echo "/usr/local/lib" > /etc/ld.so.conf.d/usr-local.conf && \
    echo "/usr/local/lib64" >> /etc/ld.so.conf.d/usr-local.conf
# Run ldconfig AFTER installing gRPC/Protobuf AND configuring paths
RUN sudo ldconfig



COPY ./repo-milvus-sdk-cpp/ /workspace/milvus-sdk-cpp

# Set workdir to source
WORKDIR /workspace/milvus-sdk-cpp

# Create build directory and build project
RUN rm -rf build
RUN mkdir -p build && cd build && cmake -DMILVUS_WITH_GRPC=package -DBUILD_SHARED_LIBS=ON ..
# -DProtobuf_INCLUDE_DIR=/usr/local/include \
# -DProtobuf_LIBRARIES=/usr/local/lib/libprotobuf.so ..




RUN cd build && make -j$(nproc)
# RUN cp ./build/examples/MobileNetV2/mobiletnetv2_sdk ./examples/MobileNetV2/
# WORKDIR /workspace/milvus-sdk-cpp/examples/MobileNetV2/


############
CMD ["/bin/bash"]
#Final copying commands
# docker build -t milvus-sdk .
# docker run --name milvus milvus-sdk
# docker cp milvus:/workspace/milvus-sdk-cpp/build/src/libmilvus_sdk.so ./lib/
# docker cp milvus:/workspace/milvus-sdk-cpp/src/include/milvus ./src/include/
# docker rm milvus-temp


###########################
# Basement

# RUN git clone --recurse-submodules -b v1.49.1 --depth 1 --shallow-submodules https://github.com/grpc/grpc /workspace/grpc 
# #     # git submodule update --init --recursive
# RUN mkdir -p /workspace/grpc/cmake/build && \
#     cd /workspace/grpc/cmake/build && \
#     cmake -DgRPC_INSTALL=ON \
#     -DgRPC_BUILD_TESTS=OFF \
#     -DCMAKE_INSTALL_PREFIX=$LOCAL_INSTALL_DIR \
#     -DBUILD_SHARED_LIBS=ON \
#     -DCMAKE_LIBRARY_PATH=$LOCAL_INSTALL_DIR/lib  ../.. && \
#     make -j$(nproc) && \
#     sudo make install && \
#     rm -rf /workspace/grpc # Clean up

# WORKDIR /tmp
# RUN git clone --depth=1 -b v3.21.6 https://github.com/protocolbuffers/protobuf.git && \
#     cd protobuf && \
#     git submodule update --init --recursive && \
#     mkdir build && cd build && \
#     cmake .. -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local && \
#     make -j$(nproc) && make install && \
#     ldconfig && \
#     cd / && rm -rf /tmp/protobuf