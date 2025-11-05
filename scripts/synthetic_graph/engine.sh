#!/bin/bash

SCRIPTDIR=$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )
ROOTDIR=$(realpath ${SCRIPTDIR}/../..)

function main() {
    COMMAND=$1

    case $COMMAND in
        run|run-boostgl|boostgl)
            docker run -it --rm \
                --network=host \
                -v ${SCRIPTDIR}:/root \
                -v ${ROOTDIR}/resources/dataset:/root/dataset \
                -v ${ROOTDIR}/resources:/root/models \
                boostgl:misun python3 synthesize.py
            ls -al ${ROOTDIR}/resources
            ls -al ${ROOTDIR}/resources/dataset/graphs
            ;;
        build)
            docker build --network=host -t boostgl:misun .
            ;;
        *)
            echo "Usage: $0 {build|run|run-boostgl|boostgl}"
            exit 1
            ;;
    esac
}

main "$@"