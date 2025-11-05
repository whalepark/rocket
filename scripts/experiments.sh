#!/bin/bash

export DEBIAN_FRONTEND=noninteractive

SCRIPT=$(basename "$0")
SCRIPTDIR=$(dirname "$(realpath "$0")")
ROOTDIR=$(realpath "$SCRIPTDIR/..")
TIMESTAMP=$(date +%Y%m%d-%H%M%S)
MY_PERF="/home/misun/.local/bin/perf"

echo "core" > /proc/sys/kernel/core_pattern
export GLIBC_TUNABLES="glibc.cpu.x86_non_temporal_threshold=0xfffffffffffffff:glibc.cpu.x86_rep_stosb_threshold=0xffffffffffffffff"

main () {
    if [[ $EUID != "0" ]]; then
        echo "Please run as root: e.g. sudo -E $0 $@"
        exit -1
    elif [[ ! -f ${ROOTDIR}/dependencies/DTO/libdto.so.1.0 ]]; then
        echo "Please build DTO first: e.g. ./init_env.sh (as a normal user)"
        exit -1
    fi
    COMMAND=$1
    parse_arg "${@:2}"
    
    case $COMMAND in
    build)
        build
        ;;
    vtune-server)
        vtune_server $VTUNE_RESULT_DIR
        ;;
    dto-in-container)
        dto_in_container
        ;;
    echo-exp)
        echo_exp $HOST_OR_CONTAINER
        ;;
    nop-exp)
        nop_exp $HOST_OR_CONTAINER
        ;;
    echo-pinned-exp)
        echo_pinned_exp $HOST_OR_CONTAINER
        ;;
    nop-pinned-exp)
        nop_pinned_exp $HOST_OR_CONTAINER
        ;;
    streaming)
        streaming_exp $IPC_DSA
        ;;
    streaming-pinned|streaming-pin)
        streaming_pinned_exp $IPC_DSA
        ;;
    gaussian)
        gaussian_exp $IPC_DSA
        ;;
    gaussian-pinned|gaussian-pin)
        gaussian_pinned_exp $IPC_DSA
        ;;
    gaussian-service)
        gaussian_service_exp $IPC_DSA
        ;;
    matmul-exp)
        matmul_exp $IPC_DSA
        ;;
    matmul-pinned-exp)
        matmul_pinned_exp $IPC_DSA
        ;;
    matmul_async-exp)
        matmul_async_exp $IPC_DSA
        ;;
    vit-exp)
        vit_exp $IPC_DSA
        ;;
    vit_async-exp)
        vit_async_exp $IPC_DSA
        ;;
    vit_pl-exp)
        vit_pl_exp $IPC_DSA
        ;;
    mobilenetv2-exp)
        mobilenetv2_exp $IPC_DSA
        ;;
    mobilenetv2_async-exp)
        mobilenetv2_async_exp $IPC_DSA
        ;;
    mobilenetv2_pl-exp)
        mobilenetv2_pl_exp $IPC_DSA
        ;;
    xgboost-exp)
        xgboost_exp $IPC_DSA
        ;;
    xgboost_async-exp)
        xgboost_async_exp $IPC_DSA
        ;;
    xgboost_pl-exp)
        xgboost_pl_exp $IPC_DSA
        ;;
    pagerank-exp)
        pagerank_exp $IPC_DSA
        ;;
    pagerank_async-exp)
        pagerank_async_exp $IPC_DSA
        ;;
    pagerank_pl-exp)
        pagerank_pl_exp $IPC_DSA
        ;;
    milvus_mobilenetv2-exp)
        milvus_mobilenetv2_exp $IPC_DSA
        ;;
    milvus_mobilenetv2_async-exp)
        milvus_mobilenetv2_async_exp $IPC_DSA
        ;;
    milvus_mobilenetv2_pl-exp)
        milvus_mobilenetv2_pl_exp $IPC_DSA
        ;;
    mobilenetv2-int8-exp)
        mobilenetv2_int8_exp $IPC_DSA
        ;;
    mobilenetv2-int8_async-exp)
        mobilenetv2_int8_async_exp $IPC_DSA
        ;;
    mobilenetv2-int8_pl-exp)
        mobilenetv2_int8_pl_exp $IPC_DSA
        ;;
    param-sens-exp)
        param_sens_exp $IPC_DSA
        ;;
    param-sens_async-exp)
        param_sens_async_exp $IPC_DSA
        ;;
    param-sens_pl-exp)
        param_sens_pl_exp $IPC_DSA
        ;;
    ubench|ubench-exp)
        ubench_exp $IPC_DSA
        ;;
    ubench-cache-exp)
        ubench_cache_exp
        ;;
    ubench-polling-exp)
        ubench_polling_exp
        ;;
    help)
        help
        ;;
    *)
        echo Unknown Command: $COMMAND
        help
        ;;
    esac
    if [[ $VTUNE == on ]]; then
        chown -R $USER $ROOTDIR/results $ROOTDIR/tmp
        chgrp -R $USER $ROOTDIR/results $ROOTDIR/tmp
    fi
}

help () {
    echo todo: under development

}

build () {
    # ubuntu23.04
    # shmem base: server, client --> 2h
    # grpc base: server, client --> 1h

    # in-container DTO
    rm -rf ${SCRIPTDIR}/tmp
    mkdir -p ${SCRIPTDIR}/tmp
    cp -R resources/DTO ${SCRIPTDIR}/tmp/DTO
    docker build --no-cache -f ${SCRIPTDIR}/dockerfiles/Dockerfile.dto-in-container -t dto-in-container ${SCRIPTDIR}/tmp
}

vtune_server () {
    if [[ -z $ONEAPI_ROOT ]]; then
        source $HOME/intel/oneapi/setvars.sh ""
    fi
    local result_dir=${1:-${ROOTDIR}/results}
    vtune-backend \
        --web-port=8080 \
        --allow-remote-access \
        --data-directory=${result_dir} \
        --enable-server-profiling \
        --reset-passphrase
}

parse_arg () {
    IN_HOST=true
    IPC=shmem
    NUM_CLIENTS=1
    COUNT=$(bc <<< '30 + 1')
    SIZE=$(bc <<< '1024*1024*1')
    EXEC_BREAKDOWN=nop
    LIBDIR=
    EVENTS=
    VTUNE=off

    CPU_BIND=off
    PERF=off
    IPC_DSA=off
    DSA_WAIT_METHOD=yield
    DSA_CACHE_INJECTION=on

    CACHEMODE=off       # only for param sensitivity
    MATMULMODE=off      # only for param sensitivity

    while [[ $# -gt 0 ]]; do
        case $1 in
        --host)
            IN_HOST=true
            ;;
        --container)
            IN_HOST=false
            ;;
        --vtune-result)
            VTUNE_RESULT_DIR=$2
            shift
            ;;
        --ipc)
            IPC=$2
            export IPC_TYPE=$IPC
            shift
            ;;
        --count)
            COUNT=$(bc <<< "$2 + 1")
            shift
            ;;
        --size)
            SIZE=$2
            shift
            ;;
        -n|--num-client)
            NUM_CLIENTS=$2
            shift
            ;;
        --exec-breakdown)
            EXEC_BREAKDOWN=$2
            shift
            LIBDIR=$(realpath ${SCRIPTDIR}/../lib/intercept/lib${EXEC_BREAKDOWN}.so)
            ;;
        --event|--counter)
            EVENTS=$2
            # comma separated list of events
            # time,memop,pagefault,operandsize
            shift
            ;;
        --vtune)
            VTUNE=on
            echo 0 > /proc/sys/kernel/yama/ptrace_scope
            source $HOME/intel/oneapi/setvars.sh ""
            if [[ $(which vtune) == "" ]]; then
                echo "Can't find vtune. Please install vtune first: e.g. ./init_env.sh (as a normal user)"
                echo "Please install vtune first: e.g. ./init_env.sh (as a normal user)"
                exit -1
            fi
            ;;
        --ipc-dsa|--dsa) # --ipc-dsa on/off
            IPC_DSA=$2
            shift
            ;;
        --dsa-wait)
            DSA_WAIT_METHOD=$2
            export DSA_WAIT_METHOD=$DSA_WAIT_METHOD
            shift
            ;;
        --dsa-cache)
            DSA_CACHE_INJECTION=$2
            shift
            ;;
        --cpubind)
            CPU_BIND=on
            ;;
        --perf)
            PERF=on
            ;;
        --cache-mode)
            CACHEMODE=$2
            shift
            ;;
        --matmul-mode)
            MATMULMODE=$2
            shift
            ;;
        *)
            echo Unknown Argument: $1
            help
            exit -1
            ;;
        esac
        shift
    done

    echo IN_HOST=$IN_HOST
    echo IPC=$IPC
    echo NUM_CLIENTS=$NUM_CLIENTS
    echo COUNT=$COUNT
    echo SIZE=$SIZE
    echo EXEC_BREAKDOWN=$EXEC_BREAKDOWN \(LIBDIR=$LIBDIR\)
    echo EVENTS=$EVENTS
    echo VTUNE=$VTUNE
    echo TIMESTAMP=$TIMESTAMP
    echo IPC_DSA=$IPC_DSA
    echo CPU_BIND=$CPU_BIND
    echo PERF=$PERF
    echo DSA_WAIT_METHOD=$DSA_WAIT_METHOD
    echo DSA_CACHE_INJECTION=$DSA_CACHE_INJECTION
    echo MY_PERF=$MY_PERF
    echo CACHEMODE=$CACHEMODE
    echo MATMULMODE=$MATMULMODE

    if [[ ! -f ${MY_PERF} ]]; then
        echo "Can't find perf. Please install perf first: e.g. ./init_env.sh (as a normal user)"
        echo "Or, check whether the perf executable is what you intended."
        exit -1
    fi
}

dto_in_container () {
    echo todo
}

print_env_info() {
    local path_to_log=$1
    echo '>> ENVIRONMENT' > $path_to_log/env.log
    echo 'TIMESTAMP='$TIMESTAMP >> $path_to_log/env.log
    echo IN_HOST=$IN_HOST >> $path_to_log/env.log
    echo IPC=$IPC >> $path_to_log/env.log
    echo NUM_CLIENTS=$NUM_CLIENTS >> $path_to_log/env.log
    echo COUNT=$COUNT >> $path_to_log/env.log
    echo SIZE=$SIZE >> $path_to_log/env.log
    echo EXEC_BREAKDOWN=$EXEC_BREAKDOWN \(LIBDIR=$LIBDIR\) >> $path_to_log/env.log
    echo EVENTS=$EVENTS >> $path_to_log/env.log
    echo VTUNE=$VTUNE >> $path_to_log/env.log
    echo TIMESTAMP=$TIMESTAMP >> $path_to_log/env.log
    echo IPC_DSA=$IPC_DSA >> $path_to_log/env.log
    echo CPU_BIND=$CPU_BIND >> $path_to_log/env.log
    echo PERF=$PERF >> $path_to_log/env.log
    echo DSA_WAIT_METHOD=$DSA_WAIT_METHOD >> $path_to_log/env.log
    echo DSA_CACHE_INJECTION=$DSA_CACHE_INJECTION >> $path_to_log/env.log
    echo MY_PERF=$MY_PERF >> $path_to_log/env.log
    echo CACHEMODE=$CACHEMODE >> $path_to_log/env.log
    echo MATMULMODE=$MATMULMODE >> $path_to_log/env.log
}

start_server_basic () {
    local dto=$1 # on/off
    local experiment=$2 # echo, ...
    local output=$3 # output file

    case $IN_HOST in
        true)
            export IPC_ROLE=server
            export LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH}
            if [[ $EXEC_BREAKDOWN == timeddto ]]; then
                configure_dsa_echo_exp
            fi
            if [[ $VTUNE == on ]]; then
                mkdir -p ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/server_${dto}
                vtune -collect hotspots -result-dir ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/server_${dto} -- ${ROOTDIR}/bin/${experiment}/server $IPC &> "${output}" &
            else
                export LD_PRELOAD=$LIBDIR
                echo LD_PRELOAD=$LD_PRELOAD
                echo LD_LIBRARY_PATH=$LD_LIBRARY_PATH
                ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
                unset LD_PRELOAD
            fi
            SERVER_HDL=$!
            if [[ $EXEC_BREAKDOWN == timeddto ]]; then
                disable_dsa
            fi
            unset LD_LIBRARY_PATH
            unset IPC_ROLE
            ;;
        false)
            echo under development.
            exit -1
            ;;
    esac
}

start_client_basic () {
    local dto=$1 # on/off
    local experiment=$2 # echo
    local output=$3

    echo '[DEBUG] start_client'
    case $IN_HOST in
        true)
            echo '[DEBUG] in_host'
            export IPC_ROLE=client
            export LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH}
            if [[ $EXEC_BREAKDOWN == timeddto ]]; then
                configure_dsa_echo_exp
                echo '[DEBUG] dsa configured'
            fi
            if [[ $VTUNE == on ]]; then
                mkdir -p ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/client_${dto}
                vtune -collect hotspots -result-dir ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/client_${dto} -- ${ROOTDIR}/bin/${experiment}/client $IPC $COUNT $SIZE &> "${output}"
            else
                export LD_PRELOAD=$LIBDIR
                echo '[DEBUG] output='$output
                ${ROOTDIR}/bin/${experiment}/client $IPC $COUNT $SIZE $EVENTS &> "${output}"
                unset LD_PRELOAD
                echo '[DEBUG] client executed'
            fi
            if [[ $EXEC_BREAKDOWN == timeddto ]]; then
                disable_dsa
                echo '[DEBUG] dsa disabled'
            fi
            unset LD_LIBRARY_PATH
            unset IPC_ROLE
            echo '[DEBUG] client unset'
            ;;
        false)
            echo under development.
            exit -1
            ;;
        default)
            echo Unknown Argument: $1
            ;;
    esac
}


start_server () {
    local ipc_dsa=$1 # on/off
    local experiment=$2 # echo, ...
    local output=$3 # output file
    local counters="instructions,cpu-cycles"
    # counters+=",cpu-clock,task-clock"
    counters+=",cache-misses,cache-references,bus-cycles,node-loads,node-load-misses,mem-loads,mem-loads-aux,mem-stores"
    counters+=",LLC-load-misses,LLC-loads,LLC-store-misses,LLC-stores"
    counters+=",dTLB-load-misses,dTLB-loads,dTLB-store-misses,dTLB-stores"
    # counters+=",L1-dcache-load-misses,L1-dcache-loads,L1-dcache-store-misses,L1-dcache-stores,L1-icache-load-misses,L1-icache-loads,l2_request.all,l2_request.miss"
    counters+=",major-faults,minor-faults"
    counters+=",dTLB-load-misses,dTLB-store-misses"
    counters+=",cycle_activity.stalls_l3_miss,memory_activity.stalls_l3_miss,mem_trans_retired.load_latency_gt_64"
    counters+=",branch-misses,branch-instructions"

    [ "$MATMULMODE" = "on" ] && EVENTS="matmul" || EVENTS=""

    case $IN_HOST in
        true)
            export IPC_ROLE=server
            export LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH}
            if [[ $ipc_dsa == on ]]; then
                enable_dsa
                export IPC_DSA=on
            fi

            if [[ $CPU_BIND == on ]] && [[ $PERF == on ]]; then
                export OMP_NUM_THREADS=2
                # eval "numactl --physcpubind=0-1 --interleave=0 perf stat -e \"$counters\" ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> \"${output}\" &"
                numactl --physcpubind=10-11 --membind=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
            elif [[ $CPU_BIND == on ]] && [[ $VTUNE != on ]]; then
                export OMP_NUM_THREADS=2
                numactl --physcpubind=10-11 --membind=0 ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
            elif [[ $PERF == on ]]; then
                ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
                # perf stat -e cache-misses,cache-references,page-faults,cycles,instructions,dTLB-load-misses,dTLB-store-misses ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
            elif [[ $VTUNE == on ]]; then
                export OMP_NUM_THREADS=2
                mkdir -p ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/${IPC_ROLE}_dsa=${IPC_DSA}_n=${NUM_CLIENTS}
                # numactl --physcpubind=0-1 --interleave=0 vtune -collect hotspots -result-dir ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/${IPC_ROLE}_dsa=${IPC_DSA}_n=${NUM_CLIENTS} -- ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
                # numactl --physcpubind=0-1 --interleave=0 vtune -collect memory-consumption -result-dir ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/${IPC_ROLE}_dsa=${IPC_DSA}_n=${NUM_CLIENTS} -- ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
                numactl --physcpubind=10-11 --membind=0 vtune -collect memory-access -result-dir ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/${IPC_ROLE}_dsa=${IPC_DSA}_n=${NUM_CLIENTS} -- ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
            else # default, fall into here
                echo command ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS 
                echo output "${output}" 
                ${ROOTDIR}/bin/${experiment}/server $IPC $EVENTS &> "${output}" &
            fi

            # SERVER_HDL=$!
            if [[ $PERF == on ]]; then
                # SERVER_HDL=$(pgrep -f ${ROOTDIR}/bin/${experiment}/server)
                PERF_HDL=$(pgrep perf)
                echo '[DEBUG] perf started: ' $PERF_HDL
                sleep 3
            fi
            # pgrep server
            SERVER_HDL=$(pgrep server --newest)
            # SERVER_HDL=$(pgrep -f ${ROOTDIR}/bin/${experiment}/server)
            echo '[DEBUG] server started: ' $SERVER_HDL

            unset LD_LIBRARY_PATH
            unset IPC_ROLE
            ;;
        false)
            echo under development.
            exit -1
            ;;
    esac
}

start_client () {
    local ipc_dsa=$1 # on/off
    local experiment=$2 # echo
    local output=$3
    local index=${4:-0}
    local counters="instructions,cpu-cycles"
    # counters+=",cpu-clock,task-clock"
    counters+=",cache-misses,cache-references,bus-cycles,node-loads,node-load-misses,mem-loads,mem-loads-aux,mem-stores"
    counters+=",LLC-load-misses,LLC-loads,LLC-store-misses,LLC-stores"
    counters+=",dTLB-load-misses,dTLB-loads,dTLB-store-misses,dTLB-stores"
    # counters+=",L1-dcache-load-misses,L1-dcache-loads,L1-dcache-store-misses,L1-dcache-stores,L1-icache-load-misses,L1-icache-loads,l2_request.all,l2_request.miss"
    counters+=",major-faults,minor-faults"
    counters+=",dTLB-load-misses,dTLB-store-misses"
    counters+=",cycle_activity.stalls_l3_miss,memory_activity.stalls_l3_miss,mem_trans_retired.load_latency_gt_64"
    counters+=",branch-misses,branch-instructions"

    if [[ "$COMMAND" == *param-sens* ]]; then
        COUNT=""
        [ "$CACHEMODE" = "on" ] && EVENTS="cache" || EVENTS=""
    fi

    echo '[DEBUG] start_client'
    case $IN_HOST in
        true)
            echo '[DEBUG] in_host'
            export IPC_ROLE=client
            export LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH}
            if [[ $ipc_dsa == on ]]; then
                export IPC_DSA=on
            fi
            
            if [[ $CPU_BIND == on ]] && [[ $PERF == on ]]; then
                numactl --physcpubind=2${index} --membind=0 ${MY_PERF} stat -e "${counters}" ${ROOTDIR}/bin/${experiment}/client $IPC $COUNT $SIZE $EVENTS &> "${output}"
                # numactl --physcpubind=1${index} --interleave=0 perf stat -e "$counters" ${ROOTDIR}/bin/${experiment}/client $IPC $COUNT $SIZE $EVENTS &> "${output}"
            elif [[ $CPU_BIND == on ]] && [[ $VTUNE != on ]]; then
                numactl --physcpubind=2${index} --membind=0 ${ROOTDIR}/bin/${experiment}/client $IPC $COUNT $SIZE $EVENTS &> "${output}"
            elif [[ $PERF == on ]]; then
                ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/${experiment}/client $IPC $COUNT $SIZE $EVENTS &> "${output}"
            elif [[ $VTUNE == on ]]; then
                mkdir -p ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/${IPC_ROLE}_dsa=${IPC_DSA}_n=${NUM_CLIENTS}_i=${index}
                numactl --physcpubind=2${index} --membind=0 vtune -collect hotspots -result-dir ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/${IPC_ROLE}_dsa=${IPC_DSA}_n=${NUM_CLIENTS}_i=${index} -- ${ROOTDIR}/bin/${experiment}/client $IPC $EVENTS &> "${output}"
                # numactl --physcpubind=1${index} --interleave=0 vtune -collect hotspots -result-dir ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/${IPC_ROLE}_dsa=${IPC_DSA}_n=${NUM_CLIENTS}_i=${index} -- ${ROOTDIR}/bin/${experiment}/client $IPC $EVENTS &> "${output}"
            else
                ${ROOTDIR}/bin/${experiment}/client $IPC $COUNT $SIZE $EVENTS &> "${output}"
            fi

            if [[ $ipc_dsa == on ]]; then
                unset IPC_DSA
            fi
            unset LD_LIBRARY_PATH
            unset IPC_ROLE
            echo '[DEBUG] client unset'
            ;;
        false)
            echo under development.
            exit -1
            ;;
        default)
            echo Unknown Argument: $1
            ;;
    esac
}

stop_server () {
    local experiment=$1 
    local server_output=$2
    local client_output=$3

    if [[ $VTUNE == on ]]; then
        if [[ ${experiment} = "" ]]; then
            echo -e  "\e[1;31m' "experiment is not specified to stop vtune profiling" \e[0m"
            exit -1
        fi
        echo $experiment
    fi

    case $IN_HOST in
        true)
            if [[ $PERF == on ]]; then
                echo '[DEBUG] SERVER_HDL='$SERVER_HDL

                if [[ -n "$SERVER_HDL" && "$SERVER_HDL" =~ ^[0-9]+$ ]]; then
                    kill -INT "$SERVER_HDL"
                    while kill -0 "$SERVER_HDL" 2> /dev/null; do
                        sleep 1
                    done
                else
                    echo "[ERROR] SERVER_HDL is not a valid PID: '$SERVER_HDL'"
                    exit 1
                fi
            elif [[ $VTUNE == on ]]; then
                vtune -r ${ROOTDIR}/results/${experiment}/vtune/$TIMESTAMP/server_dsa=${IPC_DSA}_n=${NUM_CLIENTS} -command stop
                sleep 3
            else
                if [[ -n "$SERVER_HDL" && "$SERVER_HDL" =~ ^[0-9]+$ ]]; then
                    kill -TERM $SERVER_HDL
                    wait $SERVER_HDL
                else
                    echo "Error: SERVER_HDL is not a valid PID: '$SERVER_HDL'"
                    exit 1
                fi
            fi
            ;;
        false)
            echo under development.
            exit -1
            ;;
    esac
}

terminate_lingering_process () {
    killall -9 server
    killall -9 client
    ps aux | grep '/home/misun/intel/oneapi/vtune/' | grep -v 'grep' | awk '{ print $2 }' | xargs kill -9
    # ps aux | grep '/home/misun/intel/oneapi/vtune/' | grep -v 'grep' | awk '{ print $2 }' | xargs kill -9
}

clean_ipcs () {
    ipcrm -a
}

disable_dsa () {
    accel-config disable-device dsa0
    accel-config disable-device dsa2
    accel-config disable-device dsa4
    accel-config disable-device dsa6
    accel-config disable-device dsa8
    accel-config disable-device dsa10
    accel-config disable-device dsa12
    accel-config disable-device dsa14
    sleep 2
}

enable_dsa () {

    accel-config load-config -c ${ROOTDIR}/scripts/dsa-1.conf

    accel-config enable-device dsa0
    accel-config enable-device dsa2
    accel-config enable-device dsa4
    accel-config enable-device dsa6

    accel-config enable-wq dsa0/wq0.0
    accel-config enable-wq dsa2/wq2.0
    accel-config enable-wq dsa4/wq4.0
    accel-config enable-wq dsa6/wq6.0
}

configure_dsa_echo_exp () {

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
        export DTO_COLLECT_STATS=1
        export DTO_WAIT_METHOD=umwait
        # export DTO_WAIT_METHOD=yield
        export DTO_MIN_BYTES=8192
        export DTO_CPU_SIZE_FRACTION=0
        export DTO_AUTO_ADJUST_KNOBS=0
        # @Note: libdto load is done in start_server/start_client
    fi
}

clean_previous_footprints () {
    rm -rf ${ROOTDIR}/results/applications
}

disable_ramfs() {
    if [[ -d /mnt/ramfs ]]; then
        umount /mnt/ramfs
        rm -rf /mnt/ramfs
    fi
}

enable_ramfs() {
    mkdir -p /mnt/ramfs
    mount -t ramfs -o size=1G ramfs /mnt/ramfs
    cp -R ${ROOTDIR}/resources/video_clips /mnt/ramfs/video_clips
}

echo_exp () {
    local experiment=echo

    local tmp_for_server_wodto=$(mktemp)
    local tmp_for_client_wodto=()
    local tmp_for_server_wdto=$(mktemp)
    local tmp_for_client_wdto=()

    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client_wodto+=($(mktemp))
        tmp_for_client_wdto+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server_wodto "${tmp_for_client_wodto[@]}" $tmp_for_server_wdto "${tmp_for_client_wdto[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    echo '[DEBUG] lingering processes terminated'
    sleep 1.5
    clean_ipcs
    echo '[DEBUG] ipcs cleaned'
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa
    # echo "[${SCRIPT}] w/o DTO"
    echo '[DEBUG] dsa disabled'
    CLIENT_HDL_LIST=()
    
    local dto=off
    start_server_basic $dto $experiment $tmp_for_server_wodto
    sleep 3
    echo '[DEBUG] server started'

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        start_client_basic $dto $experiment ${tmp_for_client_wodto[$i]} &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        { sleep 300; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started'

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server
    echo '[DEBUG] clients stopped'

    echo '>> RESULT    SERVER'
    cat $tmp_for_server_wodto
    # cat $tmp_for_server_wodto | grep '^\[result'
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client_wodto[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        cat $elem
        echo '>> RESULT_END    CLIENT='"${index}"
        # cat $elem | grep '^\[result'
        echo
    done

    # echo "[${SCRIPT}] w/ DTO"
    # clean_ipcs
    # configure_dsa_echo_exp
    # CLIENT_HDL_LIST=()

    # dto=on
    # start_server $dto $experiment $tmp_for_server_wdto
    # sleep 3
    
    # for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
    #     start_client $dto $experiment ${tmp_for_client_wdto[$i]} &
    #     CLIENT_HDL_LIST+=($!)
    # done
    # sleep 3

    # for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
    #     wait "${CLIENT_HDL_LIST[$i]}"
    # done
    # stop_server

    # cat $tmp_for_server_wdto | grep '^\[result'
    # for elem in ${tmp_for_client_wdto[@]}; do
    #     echo $elem
    #     cat $elem | grep '^\[result'
    #     # cat $elem | grep '^\[result' | cut -d'=' -f2
    #     echo
    # done

    # rm -f ${tmpfiles[@]}
    # disable_dsa > /dev/null 2>&1
    terminate_lingering_process > /dev/null 2>&1
}

nop_exp () {
    local experiment=nop

    local tmp_for_server_wodto=$(mktemp)
    local tmp_for_client_wodto=()
    local tmp_for_server_wdto=$(mktemp)
    local tmp_for_client_wdto=()

    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client_wodto+=($(mktemp))
        tmp_for_client_wdto+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server_wodto "${tmp_for_client_wodto[@]}" $tmp_for_server_wdto "${tmp_for_client_wdto[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa
    echo "[${SCRIPT}] w/o DTO"
    
    local dto=off
    start_server_basic $dto $experiment $tmp_for_server_wodto
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        start_client_basic $dto $experiment ${tmp_for_client_wodto[$i]} &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        { sleep 300; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started'

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server

    echo '>> RESULT    SERVER'
    cat $tmp_for_server_wodto
    # cat $tmp_for_server_wodto | grep '^\[result'

    local index=0
    for elem in ${tmp_for_client_wodto[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        cat $elem
        # cat $elem | grep '^\[result'
        echo
    done

    # echo "[${SCRIPT}] w/ DTO"
    # clean_ipcs
    # configure_dsa_echo_exp
    # CLIENT_HDL_LIST=()

    # dto=on
    # start_server $dto $experiment $tmp_for_server_wdto
    # sleep 3
    
    # for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
    #     start_client $dto $experiment ${tmp_for_client_wdto[$i]} &
    #     CLIENT_HDL_LIST+=($!)
    # done
    # sleep 3

    # for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
    #     wait "${CLIENT_HDL_LIST[$i]}"
    # done
    # stop_server

    # cat $tmp_for_server_wdto | grep '^\[result'
    # for elem in ${tmp_for_client_wdto[@]}; do
    #     echo $elem
    #     cat $elem | grep '^\[result'
    #     # cat $elem | grep '^\[result' | cut -d'=' -f2
    #     echo
    # done

    # rm -f ${tmpfiles[@]}
    # disable_dsa > /dev/null 2>&1
    terminate_lingering_process > /dev/null 2>&1
}

echo_pinned_exp () {
    local experiment=echo-pinned

    local tmp_for_server_wodto=$(mktemp)
    local tmp_for_client_wodto=()
    local tmp_for_server_wdto=$(mktemp)
    local tmp_for_client_wdto=()

    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client_wodto+=($(mktemp))
        tmp_for_client_wdto+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server_wodto "${tmp_for_client_wodto[@]}" $tmp_for_server_wdto "${tmp_for_client_wdto[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    echo '[DEBUG] lingering processes terminated'
    sleep 1.5
    clean_ipcs
    echo '[DEBUG] ipcs cleaned'
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa
    # echo "[${SCRIPT}] w/o DTO"
    echo '[DEBUG] dsa disabled'
    CLIENT_HDL_LIST=()
    
    local dto=off
    start_server_basic $dto $experiment $tmp_for_server_wodto
    sleep 3
    echo '[DEBUG] server started'

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        start_client_basic $dto $experiment ${tmp_for_client_wodto[$i]} &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        { sleep 300; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started'

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server
    echo '[DEBUG] clients stopped'

    echo '>> RESULT    SERVER'
    cat $tmp_for_server_wodto
    # cat $tmp_for_server_wodto | grep '^\[result'

    local index=0
    for elem in ${tmp_for_client_wodto[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        cat $elem
        # cat $elem | grep '^\[result'
        echo
    done

    # echo "[${SCRIPT}] w/ DTO"
    # clean_ipcs
    # configure_dsa_echo_exp
    # CLIENT_HDL_LIST=()

    # dto=on
    # start_server $dto $experiment $tmp_for_server_wdto
    # sleep 3
    
    # for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
    #     start_client $dto $experiment ${tmp_for_client_wdto[$i]} &
    #     CLIENT_HDL_LIST+=($!)
    # done
    # sleep 3

    # for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
    #     wait "${CLIENT_HDL_LIST[$i]}"
    # done
    # stop_server

    # cat $tmp_for_server_wdto | grep '^\[result'
    # for elem in ${tmp_for_client_wdto[@]}; do
    #     echo $elem
    #     cat $elem | grep '^\[result'
    #     # cat $elem | grep '^\[result' | cut -d'=' -f2
    #     echo
    # done

    # rm -f ${tmpfiles[@]}
    # disable_dsa > /dev/null 2>&1
    terminate_lingering_process > /dev/null 2>&1
}

nop_pinned_exp () {
    local experiment=nop-pinned

    local tmp_for_server_wodto=$(mktemp)
    local tmp_for_client_wodto=()
    local tmp_for_server_wdto=$(mktemp)
    local tmp_for_client_wdto=()

    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client_wodto+=($(mktemp))
        tmp_for_client_wdto+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server_wodto "${tmp_for_client_wodto[@]}" $tmp_for_server_wdto "${tmp_for_client_wdto[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa
    echo "[${SCRIPT}] w/o DTO"
    
    local dto=off
    start_server_basic $dto $experiment $tmp_for_server_wodto
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        start_client_basic $dto $experiment ${tmp_for_client_wodto[$i]} &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        { sleep 300; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started'

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server

    echo '>> RESULT    SERVER'
    cat $tmp_for_server_wodto
    # cat $tmp_for_server_wodto | grep '^\[result'

    local index=0
    for elem in ${tmp_for_client_wodto[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        cat $elem
        # cat $elem | grep '^\[result'
        echo
    done

    # echo "[${SCRIPT}] w/ DTO"
    # clean_ipcs
    # configure_dsa_echo_exp
    # CLIENT_HDL_LIST=()

    # dto=on
    # start_server $dto $experiment $tmp_for_server_wdto
    # sleep 3
    
    # for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
    #     start_client $dto $experiment ${tmp_for_client_wdto[$i]} &
    #     CLIENT_HDL_LIST+=($!)
    # done
    # sleep 3

    # for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
    #     wait "${CLIENT_HDL_LIST[$i]}"
    # done
    # stop_server

    # cat $tmp_for_server_wdto | grep '^\[result'
    # for elem in ${tmp_for_client_wdto[@]}; do
    #     echo $elem
    #     cat $elem | grep '^\[result'
    #     # cat $elem | grep '^\[result' | cut -d'=' -f2
    #     echo
    # done

    # rm -f ${tmpfiles[@]}
    # disable_dsa > /dev/null 2>&1
    terminate_lingering_process > /dev/null 2>&1
}


streaming_exp () {
    local ipc_dsa=${1:-off}
    local experiment=streaming

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 7
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
}

gaussian_exp () {
    local ipc_dsa=${1:-off}
    local experiment=gaussian

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
}

streaming_pinned_exp () {
    local ipc_dsa=${1:-off}
    local experiment=streaming-pinned

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 7
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
}

gaussian_pinned_exp () {
    local ipc_dsa=${1:-off}
    local experiment=gaussian-pinned

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
}


gaussian_service_exp () {
    local ipc_dsa=${1:-off}
    local experiment=gaussian_service

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

matmul_exp () {
    local ipc_dsa=${1:-off}
    local experiment=matmul

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

matmul_pinned_exp () {
    local ipc_dsa=${1:-off}
    local experiment=matmul-pinned

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 3
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

matmul_async_exp () {
    local ipc_dsa=${1:-off}
    local experiment=matmul_async

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 10
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}


vit_exp () {
    local ipc_dsa=${1:-off}
    local experiment=vit

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 4
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

vit_async_exp () {
    local ipc_dsa=${1:-off}
    local experiment=vit_async

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 4
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}


vit_pl_exp () {
    local ipc_dsa=${1:-off}
    local experiment=vit_pl

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

mobilenetv2_exp () {
    local ipc_dsa=${1:-off}
    local experiment=mobilenetv2

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

mobilenetv2_async_exp () {
    local ipc_dsa=${1:-off}
    local experiment=mobilenetv2_async

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

mobilenetv2_pl_exp () {
    local ipc_dsa=${1:-off}
    local experiment=mobilenetv2_pl

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}


xgboost_exp () {
    local ipc_dsa=${1:-off}
    local experiment=xgboost

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

xgboost_async_exp () {
    local ipc_dsa=${1:-off}
    local experiment=xgboost_async

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

xgboost_pl_exp () {
    local ipc_dsa=${1:-off}
    local experiment=xgboost_pl

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

pagerank_exp () {
    local ipc_dsa=${1:-off}
    local experiment=pagerank

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

pagerank_async_exp () {
    local ipc_dsa=${1:-off}
    local experiment=pagerank_async

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

pagerank_pl_exp () {
    local ipc_dsa=${1:-off}
    local experiment=pagerank_pl

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        echo '[DEBUG] client pid='${client_pid}
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

ubench_cache_exp() {
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    clean_ipcs
    disable_dsa
    enable_dsa
    sleep 5

    # export GLIBC_TUNABLES="glibc.memcpy.nt_threshold=104857600"
    # /lib64/ld-linux-x86-64.so.2 --list-tunables

    export GLIBC_TUNABLES="glibc.cpu.x86_non_temporal_threshold=0xfffffffffffffff:glibc.cpu.x86_rep_stosb_threshold=0xffffffffffffffff"
    ${ROOTDIR}/bin/ubench/cache-injection

    disable_dsa
}

ubench_polling_exp() {
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    clean_ipcs
    disable_dsa
    enable_dsa
    sleep 5

    # export GLIBC_TUNABLES="glibc.memcpy.nt_threshold=104857600"
    # /lib64/ld-linux-x86-64.so.2 --list-tunables

    export GLIBC_TUNABLES="glibc.cpu.x86_non_temporal_threshold=0xfffffffffffffff:glibc.cpu.x86_rep_stosb_threshold=0xffffffffffffffff"
    ${ROOTDIR}/bin/ubench/sync-overheads

    disable_dsa
}

milvus_mobilenetv2_exp () {
    local ipc_dsa=${1:-off}
    local experiment=milvus_mobilenetv2

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 6
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 6
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

milvus_mobilenetv2_async_exp () {
    local ipc_dsa=${1:-off}
    local experiment=milvus_mobilenetv2_async

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}


milvus_mobilenetv2_pl_exp () {
    local ipc_dsa=${1:-off}
    local experiment=milvus_mobilenetv2_pl

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}


mobilenetv2_int8_exp () {
    local ipc_dsa=${1:-off}
    local experiment=mobilenetv2-int8

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

mobilenetv2_int8_async_exp () {
    local ipc_dsa=${1:-off}
    local experiment=mobilenetv2-int8_async

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

mobilenetv2_int8_pl_exp () {
    local ipc_dsa=${1:-off}
    local experiment=mobilenetv2-int8_pl

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}


param_sens_exp () {
    local ipc_dsa=${1:-off}
    local experiment=param-sens

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

param_sens_async_exp () {
    local ipc_dsa=${1:-off}
    local experiment=param-sens_async

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}

param_sens_pl_exp () {
    local ipc_dsa=${1:-off}
    local experiment=param-sens_pl

    local tmp_for_server=$(mktemp)
    local tmp_for_client=()


    for i in $(seq 1 $NUM_CLIENTS); do
        tmp_for_client+=($(mktemp))
    done

    local tmpfiles=($tmp_for_server "${tmp_for_client[@]}")
    
    terminate_lingering_process > /dev/null 2>&1
    clean_previous_footprints
    disable_ramfs; enable_ramfs
    CLIENT_HDL_LIST=()
    sleep 1.5
    clean_ipcs
    echo "[${SCRIPT}] Disable DSA"
    disable_dsa

    if [[ $DSA_CACHE_INJECTION == on ]]; then
        export DSA_CACHE_INJECTION=on
    else 
        export DSA_CACHE_INJECTION=off
    fi

    echo '[DEBUG] tmpfiles='${tmpfiles[@]}
    
    start_server $ipc_dsa $experiment $tmp_for_server
    sleep 7
    
    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] starting client '${i}
        start_client $ipc_dsa $experiment ${tmp_for_client[$i]} $i &
        local client_pid=$!
        CLIENT_HDL_LIST+=($client_pid)
        sleep 3
        # { sleep 3600; kill -TERM $client_pid; } &
    done
    sleep 3
    echo '[DEBUG] clients started: ' $(date)

    for i in $(seq 0 $(($NUM_CLIENTS - 1))); do
        echo '[DEBUG] waiting for client '${i}, ${tmp_for_client[$i]}
        # tail -f ${tmp_for_client_wodto[$i]}
        wait "${CLIENT_HDL_LIST[$i]}"
        if [[ $? == $((9+128)) ]]; then
            exit -9
        fi
    done
    stop_server ${experiment}
    sleep 3
    if [[ $ipc_dsa == on ]]; then
        disable_dsa
    fi

    local dsa_or_cpu=$([[ $ipc_dsa == on ]] && echo 'dsa' || echo 'cpu')
    local path_to_log=${ROOTDIR}/results/${experiment}/$dsa_or_cpu/${TIMESTAMP}

    mkdir -p $path_to_log
    print_env_info $path_to_log

    echo '>> RESULT    SERVER'
    cat $tmp_for_server > $path_to_log/server.log
    # cat $tmp_for_server_wodto | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/server.log
    # cat $tmp_for_server_wodto | grep '^\[result'
    cat $path_to_log/server.log
    echo '>> RESULT_END    SERVER'

    local index=0
    for elem in ${tmp_for_client[@]}; do
        # echo $elem
        index=$(($index + 1))
        echo '>> RESULT    CLIENT='"${index}"
        # cat $elem 
        # cat $elem | grep '^\[result' > ${ROOTDIR}/results/${experiment}/${TIMESTAMP}/client_${index}.log
        cat $elem > $path_to_log/client_${index}.log
        cat $path_to_log/client_${index}.log
        echo '>> RESULT_END    CLIENT='"${index}"
        echo
    done

    terminate_lingering_process > /dev/null 2>&1
    disable_ramfs
}



ubench_exp () {
    local experiment=ubench
    local size=${SIZE:-6144}
    # local size=6144
    # local size=2048
    local counters="instructions,cycles"
    # counters+=",cpu-clock,task-clock"
    counters+=",cache-misses,cache-references,bus-cycles,node-loads,node-load-misses,mem-loads,mem-loads-aux,mem-stores"
    counters+=",LLC-load-misses,LLC-loads,LLC-store-misses,LLC-stores"
    counters+=",dTLB-load-misses,dTLB-loads,dTLB-store-misses,dTLB-stores"
    # counters+=",L1-dcache-load-misses,L1-dcache-loads,L1-dcache-store-misses,L1-dcache-stores,L1-icache-load-misses,L1-icache-loads,l2_request.all,l2_request.miss"
    counters+=",major-faults,minor-faults"
    counters+=",dTLB-load-misses,dTLB-store-misses"
    counters+=",cycle_activity.stalls_l3_miss,memory_activity.stalls_l3_miss,mem_trans_retired.load_latency_gt_64"
    counters+=",branch-misses,branch-instructions"
    
    disable_dsa
    echo ""
    echo ">>> op=write size=${size} device=cpu sync=true"
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device cpu --sync true
    echo ""
    echo ">>> op=write size=${size} device=cpu sync=false"
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device cpu --sync false
    echo ""
    
    enable_dsa
    echo ""
    echo ">>> op=write size=${size} device=dsa cache_inject=false sync=false"
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject false --sync false
    echo ""
    echo ">>> op=write size=${size} device=dsa cache_inject=true sync=false"
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject true --sync false
    echo ""
    echo ">>> op=write size=${size} device=dsa cache_inject=false sync=true"
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject false --sync true
    echo ""
    echo ">>> op=write size=${size} device=dsa cache_inject=true sync=true"
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject true --sync true
    echo ""
    disable_dsa

    echo ""
    echo ">>> op=write size=${size} device=cpu sync=true"
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device cpu --sync true
    echo ""
    echo ">>> op=write size=${size} device=cpu sync=false"
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device cpu --sync false
    echo ""
    
    enable_dsa
    echo ""
    echo ">>> op=write size=${size} device=dsa cache_inject=false sync=false"
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject false --sync false
    echo ""
    echo ">>> op=write size=${size} device=dsa cache_inject=true sync=false"
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject true --sync false
    echo ""
    echo ">>> op=write size=${size} device=dsa cache_inject=false sync=true"
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject false --sync true
    echo ""
    echo ">>> op=write size=${size} device=dsa cache_inject=true sync=true"
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject true --sync true
    echo ""
    disable_dsa

    echo ""
    echo ">> op=write size=${size} device=cpu sync=true"
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device cpu --sync true
    echo ""
    echo ">> op=write size=${size} device=cpu sync=false"
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device cpu --sync false
    echo ""
    
    enable_dsa
    echo ""
    echo ">> op=write size=${size} device=dsa cache_inject=false sync=false"
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject false --sync false
    echo ""
    echo ">> op=write size=${size} device=dsa cache_inject=true sync=false"
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject true --sync false
    echo ""
    echo ">> op=write size=${size} device=dsa cache_inject=false sync=true"
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject false --sync true
    echo ""
    echo ">> op=write size=${size} device=dsa cache_inject=true sync=true"
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/prod-store --size $size -i 100 --device dsa --cache_inject true --sync true
    echo ""
    disable_dsa

    echo ""
    echo ""

    echo ">>>>>>>> Reading Exp"

    local rows=$size
    local seed=1989
    mkdir -p ${ROOTDIR}/resources/matrix
    python3 - <<EOF
import numpy as np

rows = int("${rows}")
cols = int("${rows}")
seed = int("${seed}")

np.random.seed(seed)
matrix = np.random.randint(0, 100, (rows, cols), dtype=np.int32)
matrix.tofile(f'${ROOTDIR}/resources/matrix/matrix_{rows}x{cols}.bin')
print(f'matrix_{rows}x{cols}.bin')
EOF


    disable_dsa
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device cpu --sync true
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device cpu --sync false
    enable_dsa
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync false  --cache_inject false
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync false  --cache_inject true
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync true  --cache_inject false
    numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync true  --cache_inject true
    disable_dsa

    disable_dsa
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device cpu --sync true
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device cpu --sync false
    enable_dsa
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync false  --cache_inject false
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync false  --cache_inject true
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync true  --cache_inject false
    numactl --physcpubind=10 --interleave=0 ${MY_PERF} stat -e "$counters" ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync true  --cache_inject true
    disable_dsa

    disable_dsa
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device cpu --sync true
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device cpu --sync false
    enable_dsa
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync false  --cache_inject false
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync false  --cache_inject true
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync true  --cache_inject false
    /usr/bin/time -v numactl --physcpubind=10 --interleave=0 ${ROOTDIR}/bin/ubench/load-cons --size $size -i 100 --device dsa --sync true  --cache_inject true
    disable_dsa


    # local tmp_for_server=$(mktemp)
    # local tmp_for_client=()
}

summarize_echo_exp () {
    local server_wodto=$1
    local client_wodto=$2
    local server_wdto=$3
    local client_wdto=$4

    echo "w/o DTO"
    cat $client_wodto   | grep '[result/client/time]'
    
    echo
    echo "w/ DTO"
    cat $client_wdto    | grep '[result/client/time]'
}

main "$@"; exit