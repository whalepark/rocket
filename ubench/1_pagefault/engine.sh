#!/bin/bash

export DEBIAN_FRONTEND=noninteractive

SCRIPT=$(basename "$0")
SCRIPTDIR=$(dirname "$(realpath "$0")")
ROOTDIR=$(realpath "$SCRIPTDIR/../..")

main() {
    if [[ $EUID != "0" ]]; then
        echo "Please run as root: e.g. sudo -E $0 $@"
        exit -1
    elif [[ ! -f ${ROOTDIR}/dependencies/DTO/libdto.so.1.0 ]]; then
        echo "Please build DTO first: e.g. ./init_env.sh (as a normal user)"
        exit -1
    fi

    build

    TEST=$1
    local dto=$([[ $2 == dsa ]] && echo on || echo off)
    local numpages=$3
    local waitmode=${4:-yield}

    configure_dto $dto $waitmode
    echo '>> PARAM ' test=$TEST num_page=$numpages dto=$dto
    echo '>> START'
    run_test $TEST $numpages
    echo '>> END'
}

build() {
    pushd .

    cd ${SCRIPTDIR}
    make clean; make

    popd
}

configure_dto () {
    local dto=$1
    local waitmode=$2
    if [[ $dto == on ]]; then
        export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
        echo
        echo With DTO
        configure_dsa_echo_exp

        export DTO_USESTDC_CALLS=0
        export DTO_COLLECT_STATS=0
        export DTO_WAIT_METHOD=$waitmode
        export DTO_MIN_BYTES=8192
        export DTO_CPU_SIZE_FRACTION=0
        export DTO_AUTO_ADJUST_KNOBS=0
    else
        unset LD_PRELOAD
        echo
        echo Without DTO
        disable_dsa

        unset DTO_USESTDC_CALLS
        unset DTO_COLLECT_STATS
        unset DTO_WAIT_METHOD
        unset DTO_MIN_BYTES
        unset DTO_CPU_SIZE_FRACTION
        unset DTO_AUTO_ADJUST_KNOBS
    fi
}

run_test() {
    local test=$1
    local numpages=$2

    echo 3 > /proc/sys/vm/drop_caches
    sleep 3
    # echo '>> iteration='$iter 

    # ${SCRIPTDIR}/bin/run $test $numpages
    numactl --physcpubind=38 --interleave=all ${SCRIPTDIR}/bin/run $test $numpages

    # ${SCRIPTDIR}/bin/run $test $numpages
}


disable_dsa () {
    accel-config disable-device dsa0
    accel-config disable-device dsa2
    accel-config disable-device dsa4
    accel-config disable-device dsa6
    # accel-config disable-device dsa8
    # accel-config disable-device dsa10
    # accel-config disable-device dsa12
    # accel-config disable-device dsa14
}

configure_dsa_echo_exp () {

    # accel-config load-config -c ${ROOTDIR}/dependencies/DTO/dto-0-dsa.conf
    accel-config load-config -c ${ROOTDIR}/dependencies/DTO/dto-4-dsa.conf

    accel-config enable-device dsa0
    accel-config enable-device dsa2
    accel-config enable-device dsa4
    accel-config enable-device dsa6

    accel-config enable-wq dsa0/wq0.0
    accel-config enable-wq dsa2/wq2.0
    accel-config enable-wq dsa4/wq4.0
    accel-config enable-wq dsa6/wq6.0

    if [[ $IN_HOST == true ]]; then
        export DTO_USESTDC_CALLS=0
        export DTO_COLLECT_STATS=0
        export DTO_WAIT_METHOD=yield
        export DTO_MIN_BYTES=8192
        export DTO_CPU_SIZE_FRACTION=0
        export DTO_AUTO_ADJUST_KNOBS=0

        # @Note: libdto load is done in start_server/start_client
    fi
}



main "$@"; exit