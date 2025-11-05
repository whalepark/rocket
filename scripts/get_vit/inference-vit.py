import os
import cv2
import numpy as np
import onnxruntime as ort
import json



def main(): 
    dataset_dir = "/root/dataset/val2017"
    files = sorted([os.path.join(dataset_dir, f) for f in os.listdir(dataset_dir) if f.endswith(('.jpg', '.png'))])
    with open("/root/models/imagenet_labels.json", "r") as f:
        imagenet_labels = json.load(f)

    files_to_process = files[:10]

    ort_session = ort.InferenceSession("/root/models/vit_large_patch16_384.onnx")
    input_data = []

    for file in files_to_process:
        img = cv2.imread(file)

        if img is None:
            print(f"Failed to load image: {file}")
            continue

        # # 이미지 크기 조정 (384x384로 리사이즈)
        # img_resized = cv2.resize(img, input_size)

        # # 이미지 정규화 (0~1 범위로 변환) 및 배치 추가 (1, 3, 384, 384 형태로 변환)
        # img_normalized = img_resized.astype(np.float32) / 255.0
        # img_transposed = np.transpose(img_normalized, (2, 0, 1))  # 채널을 마지막에서 앞으로 이동
        # input_data = np.expand_dims(img_transposed, axis=0)  # 배치 차원 추가
        processed_img = preprocess_image(file)
        input_data.append(processed_img)
        
    input_data = np.array(input_data)
    input_shape = input_data.shape

    input_data = np.concatenate(input_data, axis=0)
    outputs = ort_session.run(None, {'input': input_data})
    
    output_shape = outputs[0].shape
    
    input_name = ort_session.get_inputs()[0].name
    input_shape = ort_session.get_inputs()[0].shape
    print(f"Model expects input shape: {input_shape}, got: {input_data.shape}")
    
    print(outputs[0].shape, len(outputs))
    # cls_token_output = outputs[0][:, 0, :]  # Extract CLS token
    # print(cls_token_output.shape)

    # probabilities = softmax(outputs[0])
    probabilities = softmax(outputs[0])
    print(probabilities.shape)
    predicted_class = np.argmax(probabilities, axis=-1)
    print(predicted_class.shape)
    print(predicted_class)
    # predicted_label = imagenet_labels[str(predicted_class)]
    predicted_label = [imagenet_labels[str(p)] for p in predicted_class]
    # print(predicted_label)
    
    for file, label in zip(files_to_process, predicted_label):
        print(f'File: {file}, Predicted label: {label}')
    
    # print(f'File: {file}, Predicted class: {predicted_class}, Predicted label: {predicted_label}')


def preprocess_image(image_path):
    # 이미지 불러오기 (OpenCV는 BGR 형식으로 읽음)
    img = cv2.imread(image_path)
    img_resized = cv2.resize(img, (384, 384))
    img_rgb = cv2.cvtColor(img_resized, cv2.COLOR_BGR2RGB)

    # 이미지 정규화 (0~1 범위로 변환)
    img_normalized = img_rgb.astype(np.float32) / 255.0

    # 각 채널에 대해 mean과 std로 정규화
    mean = np.array([0.485, 0.456, 0.406])
    std = np.array([0.229, 0.224, 0.225])
    img_normalized = (img_normalized - mean) / std

    # (H, W, C)를 (C, H, W)로 변환
    img_transposed = np.transpose(img_normalized, (2, 0, 1))
    input_data = np.expand_dims(img_transposed, axis=0)
    input_data = input_data.astype(np.float32)


    return input_data

def softmax(x):
    x_max = np.max(x, axis=-1, keepdims=True)
    e_x = np.exp(x - x_max)
    return e_x / e_x.sum(axis=-1, keepdims=True)

if __name__ == '__main__':
    main()