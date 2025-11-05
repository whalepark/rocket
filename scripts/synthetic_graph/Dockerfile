FROM python:3.10-slim

ENV PYTHONUNBUFFERED=1

RUN pip install --upgrade pip && \
    pip install xgboost pandas numpy scikit-learn

WORKDIR /root