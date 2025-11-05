# Dockerfile
FROM ubuntu:20.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y \
    python3-pip \
    cmake \
    g++ \
    wget \
    libopencv-dev \
    python3-opencv \
    nlohmann-json3-dev \
    && pip3 install torch torchvision torchaudio transformers onnx onnxruntime \
    && pip3 install --upgrade numpy \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/* /tmp/* /var/tmp/*


RUN mkdir -p /opt/onnxruntime
WORKDIR /workspace

RUN wget https://github.com/microsoft/onnxruntime/releases/download/v1.19.2/onnxruntime-linux-x64-1.19.2.tgz \
    && tar -xzf onnxruntime-linux-x64-1.19.2.tgz -C /opt/onnxruntime \
    && rm onnxruntime-linux-x64-1.19.2.tgz

RUN mkdir -p /opt/build
WORKDIR /root

RUN mkdir -p build

