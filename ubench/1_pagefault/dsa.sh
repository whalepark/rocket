#!/bin/bash

main () {
    local dsa=$1
    case $dsa in
    on)
        echo "dsa on"
        enable_dsa
        ;;
    dsa)
        set_dsa
        ;;
    dto)
        set_env
        ;;
    off)    
        echo "dsa off"
        disable_dsa
        ;;
    *)
        echo param error
    esac
}

set_dsa() {
    accel-config load-config -c ./dto-4-dsa.conf

    accel-config enable-device dsa0
    accel-config enable-device dsa2
    accel-config enable-device dsa4
    accel-config enable-device dsa6

    accel-config enable-wq dsa0/wq0.0
    accel-config enable-wq dsa2/wq2.0
    accel-config enable-wq dsa4/wq4.0
    accel-config enable-wq dsa6/wq6.0
}

set_env() {
    export DTO_USESTDC_CALLS=0
    export DTO_COLLECT_STATS=0
    export DTO_WAIT_METHOD=yield
    export DTO_MIN_BYTES=8192
    export DTO_CPU_SIZE_FRACTION=0
    export DTO_AUTO_ADJUST_KNOBS=0
}

enable_dsa () {
    accel-config load-config -c ./dto-4-dsa.conf

    accel-config enable-device dsa0
    accel-config enable-device dsa2
    accel-config enable-device dsa4
    accel-config enable-device dsa6

    accel-config enable-wq dsa0/wq0.0
    accel-config enable-wq dsa2/wq2.0
    accel-config enable-wq dsa4/wq4.0
    accel-config enable-wq dsa6/wq6.0

    export DTO_USESTDC_CALLS=0
    export DTO_COLLECT_STATS=0
    export DTO_WAIT_METHOD=yield
    export DTO_MIN_BYTES=8192
    export DTO_CPU_SIZE_FRACTION=0
    export DTO_AUTO_ADJUST_KNOBS=0
}

disable_dsa () {
    for i in 0 2 4 6 8 10 12 14; do
        accel-config disable-device dsa${i}
    done
}

main "$@"