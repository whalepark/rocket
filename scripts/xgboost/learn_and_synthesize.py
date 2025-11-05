import os
import xgboost as xgb
import pandas as pd
import numpy as np
from sklearn.datasets import load_breast_cancer
from sklearn.model_selection import train_test_split

def train_and_export_model():
    """
    Breast Cancer 데이터를 이용해 XGBoost 모델을 학습하고,
    모델을 'xgboost.model' 파일로 저장한 후, 학습 데이터의 DataFrame과
    feature 이름 목록을 반환.
    """
    # 1. 데이터 로드 및 train/test 분할
    data = load_breast_cancer()
    X, y = data.data, data.target
    feature_names = data.feature_names  # 30개의 특성 이름
    X_train, X_test, y_train, y_test = train_test_split(
        X, y, test_size=0.2, random_state=42
    )
    
    # 2. XGBoost용 DMatrix 생성 (feature_names 포함)
    # feature_names가 numpy 배열일 경우 list로 변환
    if isinstance(feature_names, np.ndarray):
        feature_names = feature_names.tolist()

    dtrain = xgb.DMatrix(X_train, label=y_train, feature_names=feature_names)
    dtest = xgb.DMatrix(X_test, label=y_test, feature_names=feature_names)

    
    # 3. XGBoost 파라미터 설정 (이진 분류)
    params = {
        'max_depth': 3,
        'eta': 0.1,
        'objective': 'binary:logistic',
        'eval_metric': 'logloss'
    }
    num_rounds = 50
    bst = xgb.train(params, dtrain, num_rounds, evals=[(dtest, 'test')])
    
    # 4. 학습된 모델을 export (C++에서 XGBoost C API로 로드 가능)
    bst.save_model('models/xgboost-breastcancer.model')
    
    # 학습 데이터(DataFrame)를 반환 (합성 데이터 생성 시 각 특성의 범위 계산에 사용)
    df_train = pd.DataFrame(X_train, columns=feature_names)
    return feature_names, df_train

def generate_synthetic_file(filename, feature_names, df_train, num_rows):
    """
    학습 데이터의 각 특성의 [min, max] 범위를 이용해,
    num_rows 만큼의 합성 데이터를 생성한 후 CSV로 저장합니다.
    target 컬럼은 추론 테스트용으로 랜덤(0 또는 1)으로 채웁니다.
    """
    # 학습 데이터로부터 각 특성의 최소/최대값 계산
    min_vals = df_train.min()
    max_vals = df_train.max()
    
    data_dict = {}
    for col in feature_names:
        # 각 특성별로 균등 분포를 따르는 난수 생성
        data_dict[col] = np.random.uniform(min_vals[col], max_vals[col], num_rows)
    
    synthetic_df = pd.DataFrame(data_dict)
    synthetic_df['target'] = np.random.randint(0, 2, size=num_rows)
    
    os.makedirs('dataset/xgboost', exist_ok=True)
    synthetic_df.to_csv(f'dataset/xgboost/{filename}', index=False)
    # Check file size and raise exception if larger than 120MB
    file_path = f'dataset/xgboost/{filename}'
    file_size_mb = os.path.getsize(file_path) / (1024 * 1024)
    if file_size_mb > 120:
        os.remove(file_path)  # Delete the oversized file
        raise Exception(f"Generated file {filename} is too large: {file_size_mb:.2f}MB (max: 120MB)")
    print(f"합성 데이터 CSV 저장 완료: {filename} (행: {num_rows})")

def main():
    # 1. 모델 학습 및 export (xgboost.model 생성)
    feature_names, df_train = train_and_export_model()
    
    # 2. 20개의 합성 CSV 파일을 생성 (각 파일 약 100MB, 대략 500,000행 정도)
    num_files = 30
    num_rows = 200000  # 행 수 (데이터 형식에 따라 약 100MB 정도), less than 120MB for sure.
    
    for i in range(1, num_files + 1):
        filename = f"synthetic_data_{i}.csv"
        generate_synthetic_file(filename, feature_names, df_train, num_rows)

if __name__ == "__main__":
    main()
