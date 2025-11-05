import os
import cv2
import numpy as np
import onnxruntime as ort
import json

def main(): 
    # 데이터셋 디렉토리 설정
    dataset_dir = "/root/dataset/val2017"
    files = sorted([os.path.join(dataset_dir, f) for f in os.listdir(dataset_dir) if f.endswith(('.jpg', '.png'))])

    # ImageNet 레이블 로드
    with open("/root/models/imagenet_labels.json", "r") as f:
        imagenet_labels = json.load(f)

    # 처리할 파일 제한
    files_to_process = files[:10]

    # ONNX 모델 로드
    ort_session = ort.InferenceSession("/root/models/mobilenet_v2.onnx")

    input_name = ort_session.get_inputs()[0].name
    input_shape = ort_session.get_inputs()[0].shape
    print(f"Model expects input shape: {input_shape}")

    input_data = []

    # 이미지 전처리
    for file in files_to_process:
        img = preprocess_image(file, input_shape[2], input_shape[3])  # (224x224로 조정)
        input_data.append(img)
        
    # 배치 입력 데이터 생성
    input_data = np.vstack(input_data)

    # 모델 추론
    outputs = ort_session.run(None, {input_name: input_data})
    probabilities = softmax(outputs[0])  # 출력 확률 계산

    # 예측 클래스
    predicted_classes = np.argmax(probabilities, axis=-1)
    predicted_labels = [imagenet_labels[str(cls)] for cls in predicted_classes]

    # 결과 출력
    for file, label in zip(files_to_process, predicted_labels):
        print(f'File: {file}, Predicted label: {label}')

def preprocess_image(image_path, width, height):
    """이미지 전처리: 리사이즈, 정규화, 채널 순서 변환."""
    img = cv2.imread(image_path)
    if img is None:
        raise RuntimeError(f"Failed to load image: {image_path}")

    # 이미지 리사이즈 및 RGB 변환
    img_resized = cv2.resize(img, (width, height))
    img_rgb = cv2.cvtColor(img_resized, cv2.COLOR_BGR2RGB)

    # Normalize to [0, 1]
    img_normalized = img_rgb.astype(np.float32) / 255.0

    # 정규화 (ImageNet mean/std)
    mean = np.array([0.485, 0.456, 0.406])
    std = np.array([0.229, 0.224, 0.225])
    img_normalized = (img_normalized - mean) / std

    # (H, W, C) -> (C, H, W)
    img_transposed = np.transpose(img_normalized, (2, 0, 1))

    # 배치 차원 추가
    return np.expand_dims(img_transposed, axis=0).astype(np.float32)

def softmax(x):
    """Softmax 계산."""
    x_max = np.max(x, axis=-1, keepdims=True)
    e_x = np.exp(x - x_max)
    return e_x / e_x.sum(axis=-1, keepdims=True)

if __name__ == '__main__':
    main()
