#!/bin/bash

export DEBIAN_FRONTEND=noninteractive
export LOCAL_INSTALL_DIR=$HOME/.local # this should be added to your $PATH
export LD_LIBRARY_PATH=$LOCAL_INSTALL_DIR/lib:$LD_LIBRARY_PATH

SCRIPT=$(basename "$0")
SCRIPTDIR=$(dirname "$(realpath "$0")")
ROOTDIR=$(realpath "$SCRIPTDIR/..")

main () {
    COMMAND=$1    
    case $COMMAND in
    f|full)
        build_full
        ;;
    m|make)
        make_f
        ;;
    c|clean)
        clean
        ;;
    d|debug)
        debug
        ;;
    *)
        echo Unknown Command: $COMMAND
        ;;
    esac
}

build_full () {
    cd ${ROOTDIR}/src
    rm -rf build
    mkdir build && cd build 
    cmake -DCMAKE_BUILD_TYPE=Debug .. 
    make -j 24

    # build type can be:
    # Debug, Release, RelWithDebInfo, MinSizeRel

    # find ${ROOTDIR}/bin -type f -executable -exec chmod u+s {} \;
}

make_f () {
    cd ${ROOTDIR}/src/build
    make -j 24
}

clean () {
    cd ${ROOTDIR}/src/build
    make clean
    cd ..
    rm -rf build
}

debug () {
    # for generating core dump (will be gone after reboot)
    ulimit -c unlimited
    echo 'core' | sudo tee /proc/sys/kernel/core_pattern
}




main "$@"; exit