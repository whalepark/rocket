#!/bin/bash

SCRIPTDIR=$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )
ROOTDIR=$(realpath ${SCRIPTDIR}/../..)

function main() {
    COMMAND=$1
    case $COMMAND in
        run|run-vit|vit)
            # run this after init_env.sh >> download_dataset
            docker run -it --rm \
                --network=host \
                -v ${SCRIPTDIR}:/root \
                -v ${ROOTDIR}/resources/dataset:/root/dataset \
                -v ${ROOTDIR}/resources/vit_large_patch16_384.onnx:/root/models/vit_large_patch16_384.onnx \
                -v ${ROOTDIR}/resources/imagenet_labels.json:/root/models/imagenet_labels.json \
                get_vit:misun python3 inference-vit.py
            ;;
        run-mobilenetv2|mobilenetv2|mob)
            # run this after init_env.sh >> download_dataset
            docker run -it --rm \
                --network=host \
                -v ${SCRIPTDIR}:/root \
                -v ${ROOTDIR}/resources/dataset:/root/dataset \
                -v ${ROOTDIR}/resources/mobilenet_v2.onnx:/root/models/mobilenet_v2.onnx \
                -v ${ROOTDIR}/resources/imagenet_labels.json:/root/models/imagenet_labels.json \
                get_vit:misun python3 inference-mobilenetv2.py
            ;;
        coco|dataset)
            dataset
            ;;
        *)
            echo "Usage: $0 {build|run|dataset}"
            exit 1
            ;;
    esac
}

function dataset() {
    if [[ ! -d "dataset" ]]; then
        echo "Downloading COCO 2017 validation dataset..."
        mkdir -p dataset
        cd dataset
        wget http://images.cocodataset.org/zips/val2017.zip
        unzip val2017.zip
        rm val2017.zip
        cd ..
    else
        echo "COCO 2017 validation dataset already downloaded."
    fi
}

main "$@"