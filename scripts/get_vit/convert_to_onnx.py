import torch
from transformers import ViTForImageClassification

import json
import urllib.request
import sys

dir = '' if len(sys.argv) < 2 else sys.argv[1] + '/'

url = "https://huggingface.co/datasets/huggingface/label-files/resolve/main/imagenet-1k-id2label.json"
headers = {"Authorization": f"Bearer {HUGGINGFACE_TOKEN}"}

req = urllib.request.Request(url, headers=headers)
with urllib.request.urlopen(req) as response:
    imagenet_labels = json.loads(response.read().decode())
    
with open(f"{dir}imagenet_labels.json", "w") as f:
    json.dump(imagenet_labels, f)


print("ImageNet labels saved to imagenet_labels.json")


model = ViTForImageClassification.from_pretrained("google/vit-large-patch16-384")

dummy_input = torch.randn(1, 3, 384, 384)

torch.onnx.export(model,                    # PyTorch 모델
                  dummy_input,              # 모델 입력값 (더미 데이터)
                  f"{dir}vit_large_patch16_384.onnx",  # 저장할 ONNX 파일 이름
                  input_names=["input"],    # ONNX에서의 입력 이름
                  output_names=["output"],  # ONNX에서의 출력 이름
                  dynamic_axes={"input": {0: "batch_size"}, "output": {0: "batch_size"}})  # 배치 크기 동적 처리


from transformers import MobileNetV2ForImageClassification, AutoImageProcessor

model_name = "google/mobilenet_v2_1.0_224"
model = MobileNetV2ForImageClassification.from_pretrained(model_name)
processor = AutoImageProcessor.from_pretrained(model_name)

# ONNX로 변환할 예제 입력
example_input = torch.randn(1, 3, 224, 224)

# ONNX 변환
onnx_model_path = f"{dir}mobilenet_v2.onnx"
torch.onnx.export(
    model,
    example_input,
    onnx_model_path,
    export_params=True,
    opset_version=11,  # ONNX Opset 버전
    input_names=["input"],
    output_names=["output"],
    dynamic_axes={"input": {0: "batch_size"}, "output": {0: "batch_size"}},  # 배치 크기 동적 설정
)

print(f"ONNX 모델 저장 완료: {onnx_model_path}")