#!/bin/bash
set -e

# --- 전역 변수 설정 ---
DOCKER_IMAGE_NAME="openvino-amx-env:latest"
WORKSPACE_DIR="$(pwd)/openvino_workspace"
ROOTDIR="$(dirname "$(realpath "$0")")/../.."

# 1. Docker 환경 구성
function build_docker_image() {
  echo "### Step 1: Building Docker image... ###"
  if [[ "$(docker images -q ${DOCKER_IMAGE_NAME} 2> /dev/null)" != "" ]]; then
    echo "Docker image already exists. Skipping build."
    return
  fi

cat > Dockerfile <<'EOF'
FROM openvino/ubuntu22_dev:2024.2.0
USER root
RUN apt-get update && \
    apt-get install -y --no-install-recommends \
    build-essential cmake git wget && \
    rm -rf /var/lib/apt/lists/*
RUN pip install --no-cache-dir torch==2.1.2 torchvision==0.16.2 nncf==2.10.0 tqdm
WORKDIR /workspace
EOF
  # ✅ --network=host 추가
  docker build --network=host -t ${DOCKER_IMAGE_NAME} .
  rm Dockerfile
  echo "### Docker image build complete. ###"
}

# 2. 모델 준비 및 양자화 (ONNX 없이 직접 변환)
function prepare_model() {
  echo -e "\n### Step 2: Preparing and quantizing model... ###"
cat > "${WORKSPACE_DIR}/quantize.py" <<'EOF'
import torch
import torchvision
import openvino as ov
from openvino.runtime import PartialShape, Type
import nncf
from pathlib import Path

# 1. Torchvision에서 직접 FP32 모델 로드
print("--> Loading FP32 model from torchvision...")
# model_fp32 = torchvision.models.resnet50(weights=torchvision.models.ResNet50_Weights.DEFAULT).eval()
model_fp32 = torchvision.models.mobilenet_v2(weights=torchvision.models.MobileNet_V2_Weights.DEFAULT).eval()
dummy_input = torch.randn(200, 3, 224, 224)

# 2. PyTorch 모델을 OpenVINO IR 형식으로 직접 변환
print("--> Converting PyTorch model directly to OpenVINO IR...")
input_shape = [200, 3, 224, 224]
# input_info = [("x", ov.TypeAndShape(ov.Type.f32, ov.PartialShape([200, 3, 224, 224])))]
ov_model_fp32 = ov.convert_model(
    model_fp32,
    example_input=dummy_input,
    input=[("x", PartialShape([200, 3, 224, 224]), Type.f32)]
)

# 3. NNCF를 사용한 INT8 양자화
print("--> Quantizing model to INT8...")
calibration_data = [(torch.randn(200, 3, 224, 224), 0) for _ in range(20)] # nchw
calibration_dataset = nncf.Dataset(calibration_data, lambda item: item[0])
quantized_model = nncf.quantize(
    model=ov_model_fp32,
    calibration_dataset=calibration_dataset,
    preset=nncf.QuantizationPreset.PERFORMANCE,
    target_device=nncf.TargetDevice.CPU,
)

# 4. 양자화된 모델 저장
int8_model_path = Path("mobilenetv2_int8.xml")
ov.save_model(quantized_model, int8_model_path)
print(f"--> INT8 model saved to: {int8_model_path}")
EOF

  # ✅ --network=host 추가
  docker run --network=host --rm \
    -v "${WORKSPACE_DIR}:/workspace" \
    -w /workspace \
    ${DOCKER_IMAGE_NAME} \
    python3 quantize.py

  # 모델 파일 생성 검증 단계
  if [ ! -f "${WORKSPACE_DIR}/mobilenetv2_int8.xml" ] || [ ! -f "${WORKSPACE_DIR}/mobilenetv2_int8.bin" ]; then
    echo "❌ Error: Model quantization failed. The necessary .xml and .bin files were not created."
    exit 1
  fi
  cp "${WORKSPACE_DIR}/mobilenetv2_int8.xml" "${ROOTDIR}/resources/models/"
  cp "${WORKSPACE_DIR}/mobilenetv2_int8.bin" "${ROOTDIR}/resources/models/"

  echo "✅ Model files (.xml, .bin) created successfully."
}

# 3. C++ 추론 실행
function run_cpp_inference() {
  echo -e "\n### Step 3: Compiling and running C++ inference... ###"
cat > "${WORKSPACE_DIR}/main.cpp" <<'EOF'
#include <iostream>
#include <vector>
#include <openvino/openvino.hpp>

int main() {
    try {
        ov::Core core;
        std::cout << "--> Loading model: ../mobilenetv2_int8.xml" << std::endl;
        auto model = core.read_model("../mobilenetv2_int8.xml");
        std::cout << "--> Compiling model for CPU..." << std::endl;
        auto compiled_model = core.compile_model(model, "CPU");
        ov::InferRequest infer_request = compiled_model.create_infer_request();
        ov::Tensor input_tensor = infer_request.get_input_tensor();  // 이미 내부 구조에 맞게 생성됨
        std::vector<float> dummy_data(input_tensor.get_size());
        std::memcpy(input_tensor.data<float>(), dummy_data.data(), dummy_data.size() * sizeof(float));
        std::fill(dummy_data.begin(), dummy_data.end(), 0.5f);
        std::memcpy(input_tensor.data<float>(), dummy_data.data(), dummy_data.size() * sizeof(float));
        std::cout << "--> Performing inference..." << std::endl;
        infer_request.infer();
        std::cout << "\n✅ OpenVINO C++ inference completed successfully!" << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Exception: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
EOF

cat > "${WORKSPACE_DIR}/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.10)
project(openvino_amx_test)
set(CMAKE_CXX_STANDARD 11)
find_package(OpenVINO 2024.2 REQUIRED)
add_executable(run_inference main.cpp)
target_link_libraries(run_inference PRIVATE openvino::runtime)
EOF

  # ✅ --network=host 추가
  docker run --network=host --rm \
    -v "${WORKSPACE_DIR}:/workspace" \
    -w /workspace/build \
    -e ONEDNN_VERBOSE=2 \
    ${DOCKER_IMAGE_NAME} \
    bash -c "cmake .. && make && ./run_inference"
}

# --- 메인 실행 로직 ---
function main() {
  mkdir -p ${WORKSPACE_DIR}
  # build_docker_image
  prepare_model
  run_cpp_inference
  echo -e "\n🎉 All steps completed successfully!"
}

main