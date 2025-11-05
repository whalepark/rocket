#!/bin/bash

SCRIPTDIR=$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )
ROOTDIR=$(realpath ${SCRIPTDIR}/../..)

function main() {
    COMMAND=$1

    case $COMMAND in
        run|run-xgboost|xgboost)
            docker run -it --rm \
                --network=host \
                -v ${SCRIPTDIR}:/root \
                -v ${ROOTDIR}/resources/dataset:/root/dataset \
                -v ${ROOTDIR}/resources:/root/models \
                xgboost:misun python3 learn_and_synthesize.py
            ls -al ${ROOTDIR}/resources
            ls -al ${ROOTDIR}/resources/dataset
            ;;
        build)
            docker build --network=host -t xgboost:misun .
            ;;
        *)
            echo "Usage: $0 {build|run|run-xgboost|xgboost}"
            exit 1
            ;;
    esac
}

main "$@"