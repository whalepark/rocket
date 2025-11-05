#!/bin/bash

ROOTDIR=/home/misun/postpocket

main() {
    COMMAND=$1
    case $COMMAND in
        dsa1|1)
            config_dsa1
            ;;
        dsa|dsa8|8)
            config_dsa
            ;;
        dsa4|4)
            config_dsa4
            ;;
        dto)
            config_dto
            ;;
        disable)
            disable_dsa
            ;;
        reset)
            reset_dsa
            ;;
        ls)
            ls /sys/bus/dsa/devices | grep dsa
            ;;
        *)
            config_dsa
            config_dto
            ;;
    esac
}

config_dsa1() {
    echo "Configuring DSA..."
    disable_dsa
    sudo accel-config load-config -c ${ROOTDIR}/scripts/dsa-1.conf

    sudo accel-config enable-device dsa0
    sudo accel-config enable-wq dsa0/wq0.0
}

config_dsa() {
    echo "Configuring DSA..."
    sudo accel-config load-config -c ${ROOTDIR}/scripts/dsa.conf

    sudo accel-config enable-device dsa0
    sudo accel-config enable-device dsa2
    sudo accel-config enable-device dsa4
    sudo accel-config enable-device dsa6
    sudo accel-config enable-device dsa8
    sudo accel-config enable-device dsa10
    sudo accel-config enable-device dsa12
    sudo accel-config enable-device dsa14

    sudo accel-config enable-wq dsa0/wq0.0
    sudo accel-config enable-wq dsa2/wq2.0
    sudo accel-config enable-wq dsa4/wq4.0
    sudo accel-config enable-wq dsa6/wq6.0
    sudo accel-config enable-wq dsa8/wq8.0
    sudo accel-config enable-wq dsa10/wq10.0
    sudo accel-config enable-wq dsa12/wq12.0
    sudo accel-config enable-wq dsa14/wq14.0
}

config_dto() {
    echo "Configuring DTO..."
    export DTO_USESTDC_CALLS=0
    export DTO_COLLECT_STATS=0
    export DTO_WAIT_METHOD=umwait
    # export DTO_WAIT_METHOD=yield
    export DTO_MIN_BYTES=8192
    export DTO_CPU_SIZE_FRACTION=0
    export DTO_AUTO_ADJUST_KNOBS=0
}

disable_dsa() {
    sudo accel-config disable-wq dsa0/wq0.0
    sudo accel-config disable-wq dsa2/wq2.0
    sudo accel-config disable-wq dsa4/wq4.0
    sudo accel-config disable-wq dsa6/wq6.0
    sudo accel-config disable-wq dsa8/wq8.0
    sudo accel-config disable-wq dsa10/wq10.0
    sudo accel-config disable-wq dsa12/wq12.0
    sudo accel-config disable-wq dsa14/wq14.0

    sudo accel-config disable-device dsa0
    sudo accel-config disable-device dsa2
    sudo accel-config disable-device dsa4
    sudo accel-config disable-device dsa6
    sudo accel-config disable-device dsa8
    sudo accel-config disable-device dsa10
    sudo accel-config disable-device dsa12
    sudo accel-config disable-device dsa14

    sudo accel-config disable-wq iax1/wq1.0
    sudo accel-config disable-device iax1
}

config_dsa4() {
    echo "Configuring DSA4..."
    disable_dsa
    
    sudo accel-config load-config -c ${ROOTDIR}/scripts/dsa-4.conf

    sudo accel-config enable-device dsa0
    sudo accel-config enable-device dsa2
    sudo accel-config enable-device dsa4
    sudo accel-config enable-device dsa6

    sudo accel-config enable-wq dsa0/wq0.0
    sudo accel-config enable-wq dsa2/wq2.0
    sudo accel-config enable-wq dsa4/wq4.0
    sudo accel-config enable-wq dsa6/wq6.0
}

reset_dsa() {
    echo "Resetting DSA..."
    sudo killall -9 server
    sudo killall -9 client
    sudo fuser -k /sys/devices/pci0000:f2/0000:f2:01.0/dsa0/wq0.0

    sudo lsof | grep wq0.0 | grep -v 'lsof: WARNING' | grep ${HOME} | awk '{print $2}' | xargs sudo kill -9
    sudo lsof | grep dsa | grep -v 'lsof: WARNING' | grep ${HOME} | awk '{print $2}' | xargs sudo kill -9
    sudo lsof | grep 'iax/wq1.0' | grep -v 'lsof: WARNING' | awk '{print $2}' | xargs sudo kill -9
    sudo lsof | grep iax | grep -v 'lsof: WARNING' | awk '{print $2}' | xargs sudo kill -9

    disable_dsa

    sudo modprobe -r idxd
    sleep 2
    sudo modprobe idxd
    ls /sys/bus/dsa/devices
    sudo lsof | grep wq0.0 | grep -v 'lsof: WARNING' | grep ${HOME} | awk '{print $2}' | xargs sudo kill -9
    sudo lsof | grep dsa | grep -v 'lsof: WARNING' | grep ${HOME} | awk '{print $2}' | xargs sudo kill -9
}

main "$@"