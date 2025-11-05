#!/bin/bash

ROOTDIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" >/dev/null 2>&1 && pwd )"
TIMESTAMP=$(date +%Y%m%d-%H%M%S)
LOGDIR=${ROOTDIR}/logs

# SIZE=$(bc <<< '1024')
SIZE=$(bc <<< '1024 * 1024 * 1')
COUNT=30
ITERATION=20
NUMPAGES=256 # 256 512 1024 => 1 2 4 MB

CACHEMODE="off" # on or off
MATMULMODE="off" # on or off

# todo: thp
# todo: grpc일때도 한번씩 쭉 볼것

main() {
    parse_args "${@:2}"
    EXPERIMENT=$1
    case $EXPERIMENT in
        manual-test)
            manual_test
            ;;
        hello-world)
            hello_world
            ;;
        moti|motivation)
            motivation
            ;;
        all)
            echo "Round Trip Time"; time
            echo "Execution Breakdown"; eb
            echo "Page Fault"; pf
            echo "Page Fault Benchmark"; init_pfbench_variables && pfbench
            echo "Wait Mode"; init_pfbench_variables && waitmode
            ;;
        nop|echo|nop-pinned|echo-pinned)
            unit_test $EXPERIMENT
            ;;
        time|round-trip-time|1)
            echo "Round Trip Time"
            time
            ;;
        eb|execution-breakdown|2)
            echo "Execution Breakdown"
            eb
            ;;
        pf|pagefault|3)
            echo "Page Fault"
            pf
            ;;
        pfbench|4)
            echo "Page Fault Benchmark"
            init_pfbench_variables
            pfbench
            ;;
        wm|waitmode|5)
            echo "Wait Mode"
            init_pfbench_variables
            waitmode
            ;;
        streaming|6)
            echo "Real World"
            streaming
            ;;
        streaming-pinned|7)
            echo "Real World Pinned"
            streaming_pinned
            ;;
        streaming-on-memory|8)
            echo "Real World On Memory"
            streaming_on_memory
            ;;
        matmul|9)
            # sample command:
            # bash scripts/experiments.sh matmul -s=4096 -c=30 -n=1 // i doesnt do anything
            echo "Matrix Multiplication"
            matmul
            ;;
        matmul_async|10)
            echo "Matrix Multiplication Async"
            matmul_async
            ;;
        vit)
            echo "VIT"
            vit
            ;;
        vit_async)
            echo "VIT Async"
            vit_async
            ;;
        vit_pl)
            echo "VIT Async PL"
            vit_pl
            ;;
        mobilenetv2)
            echo "MobileNetV2"
            mobilenetv2
            ;;
        mobilenetv2_async)
            echo "MobileNetV2 Async"
            mobilenetv2_async
            ;;
        mobilenetv2_pl)
            echo "MobileNetV2 Async PL"
            mobilenetv2_pl
            ;;
        xgboost)
            echo "XGBoost"
            xgboost
            ;;
        xgboost_async)
            echo "XGBoost Async"
            xgboost_async
            ;;
        xgboost_pl)
            echo "XGBoost Async PL"
            xgboost_pl
            ;;
        pagerank)
            echo "PageRank"
            pagerank
            ;;
        pagerank_async)
            echo "PageRank Async"
            pagerank_async
            ;;
        pagerank_pl)
            echo "PageRank Async PL"
            pagerank_pl
            ;;
        mobilenetv2-int8)
            echo "MobileNetV2Int8"
            mobilenetv2_int8
            ;;
        mobilenetv2-int8_async)
            echo "MobileNetV2Int8 Async"
            mobilenetv2_int8_async
            ;;
        mobilenetv2-int8_pl)
            echo "MobileNetV2Int8 Async PL"
            mobilenetv2_int8_pl
            ;;
        param-sens)
            echo "Parameter Sensitivity"
            param_sens
            ;;
        param-sens_async)
            echo "Parameter Sensitivity Async"
            param_sens_async
            ;;
        param-sens_pl)
            echo "Parameter Sensitivity Async PL"
            param_sens_pl
            ;;
        tmp_async)
            echo "Temporary Async" # last minute, for micro
            async_run_for_submission
            ;;
        d|debug)
            debug
            ;;
        *)
            echo "Unknown experiment: $EXPERIMENT"
            exit 1
            ;;
    esac
}

function parse_args() {
    for arg in "$@"; do
        case $arg in
            -s=*|--size=*)
                SIZE="${arg#*=}"
                NUMPAGES=$((SIZE/4096)) # or 6144
                shift
                ;;
            -c=*|--count=*)
                COUNT="${arg#*=}"
                shift
                ;;
            -i=*|--iteration=*)
                ITERATION="${arg#*=}"
                shift
                ;;
            -n=*|--num-clients=*)
                NUMCLIENTS="${arg#*=}"
                shift
                ;;
            -w=*|--wait-mode=*|--wait=*|--dsa-wait=*)
                WAITMODE="${arg#*=}"
                shift
                ;;
            --cache)
                CACHEMODE="on"
                shift
                ;;
            --matmul)
                MATMULMODE="on"
                shift
                ;;
            *)
                echo "Unknown argument: $arg"
                exit 1
                ;;
        esac
    done
}

function parse_perf() {
    local column=$1
    local files=(${@:2})

    python3 - <<'EOF' $column ${files[@]}
import sys
def main(column: str, files: list):
    columns = column.split(',')
    data = []
    sum_data = [{} for _ in range(len(files))]
    server_data = [{} for _ in range(len(files))]
    client_data = [{} for _ in range(len(files))]

    for file in files:
        print(file)
        perf_data = []
        data.append(perf_data)
        with open(file, 'r') as f:
            lines = f.readlines()
            store = False
            counter = 0
            for line in lines:
                # print(f'line={line}')
                if line.startswith(' Performance counter stats for'):
                    store=True
                    counter = 0
                if store and counter < 2:
                    counter += 1
                    continue
                if store and counter >= 2:
                    if not line.strip():
                        store = False
                        continue
                    # print(f'#ed line={line}')
                    if '#' in line:
                        if 'msec' in line:
                            line = line.replace('msec', '')
                        line = line.replace(',', '')
                        line = line.split('#')[0].strip()
                        line = line.split()
                        perf_data.append(line)
                    else:
                        line = line.replace(',', '')
                        line = line.split()
                        perf_data.append(line)


    for case, datapoints in enumerate(data):
        # print(f'Case {case}')
        # print(f'Data {datapoints}')
        for line in datapoints:
            counter = line[1]
            value = int(line[0]) if '.' not in line[0] else float(line[0])
            # print(f'counter={counter} value={value}')
            if counter not in sum_data[case]:
                sum_data[case][counter] = value
                server_data[case][counter] = value
            else:
                sum_data[case][counter] += value
                if counter not in client_data[case]:
                    client_data[case][counter] = [value,]
                else:
                    client_data[case][counter].append(value)
    print('')

    counters = list(sum_data[0].keys())
    column_string = '\t' + '\t'.join(columns)
    print(column_string)
    for counter in counters:
        # print(f'{counter}\t{sum_data[0][counter]:,}\t{sum_data[1][counter]:,}\t{sum_data[2][counter]:,}')
        print(f'{counter}', end='')
        for case_data in sum_data:
            print(f'\t{case_data[counter]:,}', end='')
        print('')
    print('')
    
    print(column_string)
    for counter in counters:
        # print(f'{counter}\t{server_data[0][counter]:,}\t{server_data[1][counter]:,}\t{server_data[2][counter]:,}')
        print(f'{counter}', end='')
        for case_data in server_data:
            print(f'\t{case_data[counter]:,}', end='')
        print('')
    print('')

    print(column_string)
    for counter in counters:
        # print(f'{counter}\t{sum(client_data[0][counter]):,}\t{sum(client_data[1][counter]):,}\t{sum(client_data[2][counter]):,}')
        print(f'{counter}', end='')
        for case_data in client_data:
            print(f'\t{sum(case_data[counter]):,}', end='')
        print('')
    print('')

if __name__ == '__main__':
    if len(sys.argv) < 2:
        print('Usage: python3 perf.py <column> <files>')
        sys.exit(1)
    main(sys.argv[1], sys.argv[2:])
EOF
}

function get_sum() {
    local numlist=($@)
    local sum=0
    for num in ${numlist[@]}; do
        sum=$(bc <<< "$sum + $num")
    done
    echo $sum
}

function print_metric() {
    local log_file=$1
    local metric_to_print=$2 
    
    if [[ ! -f $log_file ]]; then
        echo "Log file not found: $log_file"
        return 1
    fi

    total_time=$(get_sum $(grep total_time "$log_file" | awk '{print $2}'))
    total_time=$((total_time / numclients))

    handling_time=$(get_sum $(grep 'handling_time/client' "$log_file" | awk '{print $2}'))
    handling_time=$((handling_time / numclients))
    handling_time_avg=$((handling_time / (count + 1)))

    async_wait_time=$(get_sum $(grep 'async_wait_time' "$log_file" | awk '{print $2}'))
    async_wait_time=$((async_wait_time / numclients))
    async_wait_time_avg=$((async_wait_time / (count + 1)))

    e2e_time=$(get_sum $(grep e2e "$log_file" | awk '{print $2}'))
    e2e_time=$((e2e_time / numclients))
    e2e_time=$((e2e_time / (count + 1)))

    inference_time=$(get_sum $(grep inference "$log_file" | awk '{print $2}'))
    inference_time=$((inference_time / numclients))
    inference_time=$((inference_time / (count + 1)))

    dblookup_time=$(get_sum $(grep DBlookup "$log_file" | awk '{print $2}'))
    dblookup_time=$((dblookup_time / numclients))
    dblookup_time=$((dblookup_time / (count + 1)))

    actualwork_time=$(get_sum $(grep actualWorkDone "$log_file" | awk '{print $2}'))
    actualwork_time=$((actualwork_time / numclients))
    actualwork_time=$((actualwork_time / (count + 1)))

    copy_time=$(get_sum $(grep copy "$log_file" | awk '{print $2}'))
    copy_time=$((copy_time / numclients))
    copy_time=$((copy_time / (count + 1)))

    memcpy_server_time=$(get_sum $(grep 'server/memcpy' "$log_file" | awk '{print $2}'))
    memcpy_server_time=$((memcpy_server_time / numclients))
    memcpy_server_time_avg=$((memcpy_server_time / (count + 1)))

    memcpy_client_time=$(get_sum $(grep 'client/memcpy' "$log_file" | awk '{print $2}'))
    memcpy_client_time=$((memcpy_client_time / numclients))
    memcpy_client_time_avg=$((memcpy_client_time / (count + 1)))

    pipeline_time=$(get_sum $(grep pipeline "$log_file" | awk '{print $2}'))
    pipeline_time=$((pipeline_time / numclients))

    postprocess_time=$(get_sum $(grep postprocess "$log_file" | awk '{print $2}'))
    postprocess_time=$((postprocess_time / numclients))
    postprocess_time_avg=$((postprocess_time / (count + 1)))

    preprocess_time=$(get_sum $(grep preprocess_time "$log_file" | awk '{print $2}'))
    preprocess_time=$((preprocess_time / numclients))
    preprocess_time_avg=$((preprocess_time / (count + 1)))

    request_and_wait_time=$((total_time - preprocess_time - postprocess_time))

    server_uptime=$(grep 'server/uptime' "$log_file" | awk '{print $2}')
    request_count=$(grep 'request_count' "$log_file" | awk '{print $2}')
    image_count=$(grep 'image_count' "$log_file" | awk '{print $2}')
    image_count=$((image_count / (count + 1)))

    requests_per_usec=$(bc <<< "scale=10; $request_count / $server_uptime")
    requests_per_sec=$(bc <<< "$requests_per_usec * 1000000")

    images_per_usec=$(bc <<< "scale=10; $image_count / $server_uptime")
    images_per_sec=$(bc <<< "$images_per_usec * 1000000 / ($count + 1)")

    # Output
    echo "total_time=$total_time"
    echo
    echo "pipeline_time=$pipeline_time"
    echo "preprocess_time=$preprocess_time"
    echo "handling_time=$handling_time"
    echo "postprocess_time=$postprocess_time"
    echo "request_and_wait_time=$request_and_wait_time"
    echo "async_wait_time=$async_wait_time"
    echo
    echo "server_uptime=$server_uptime"
    echo "request_count=$request_count"
    echo "requests_per_sec=$requests_per_sec"
    echo "image_count=$image_count"
    echo "images_per_sec=$images_per_sec"
    echo
    echo "e2e_time(serverside)=$e2e_time"
    echo "inference_time=$inference_time"
    
    if [[ "$metric_to_print" == *"DBlookup"* ]]; then
        echo "DBlookup_time=$dblookup_time"
    fi

    if [[ "$metric_to_print" == *"actualWorkDone"* ]]; then
        echo "actualWork_time=$actualwork_time"
    fi

    echo "copy_time=$copy_time"
    echo "memcpy_server_time=$memcpy_server_time"
    echo "memcpy_client_time=$memcpy_client_time"
    echo
    echo "preprocess_time_avg=$preprocess_time_avg"
    echo "handling_time_avg=$handling_time_avg"
    echo "postprocess_time_avg=$postprocess_time_avg"
    echo "async_wait_time_avg=$async_wait_time_avg"
    echo "memcpy_server_time_avg=$memcpy_server_time_avg"
    echo "memcpy_client_time_avg=$memcpy_client_time_avg"
}

function manual_test() {
    echo "Manual Test"

    echo "0. Initialize"
    echo     ipcrm -a
    sudo accel-config disable-device dsa0
    sudo accel-config disable-device dsa2
    sudo accel-config disable-device dsa4
    sudo accel-config disable-device dsa6
    sudo accel-config disable-device dsa8
    sudo accel-config disable-device dsa10
    sudo accel-config disable-device dsa12
    sudo accel-config disable-device dsa14

    # sudo accel-config load-config -c ${HOME}/postpocket/dependencies/DTO/dto-4-dsa.conf
    sudo accel-config load-config -c ${HOME}/postpocket/scripts/dsa-1.conf

    sudo accel-config enable-device dsa0
    sudo accel-config enable-device dsa2
    sudo accel-config enable-device dsa4
    sudo accel-config enable-device dsa6

    sudo accel-config enable-wq dsa0/wq0.0
    sudo accel-config enable-wq dsa2/wq2.0
    sudo accel-config enable-wq dsa4/wq4.0
    sudo accel-config enable-wq dsa6/wq6.0

    export DTO_USESTDC_CALLS=0
    export DTO_COLLECT_STATS=0
    export DTO_WAIT_METHOD=umwait
    export DTO_MIN_BYTES=8192
    export DTO_CPU_SIZE_FRACTION=0
    export DTO_AUTO_ADJUST_KNOBS=0


    echo "1. Run server"

    export LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH}
    sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 ./bin/nop/server shmem time
    sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 taskset -c 0 ./bin/streaming/server shmem time

    sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 ./bin/resnet50-int8/server shmem time

    sudo -E gdb --args ./bin/mobilenetv2-int8/server shmem time
    sudo -E gdb --args env LD_LIBRARY_PATH=/home/misun/.local/lib:$LD_LIBRARY_PATH ./bin/param-sens/server shmem matmul
# (gdb) set environment LD_LIBRARY_PATH=/home/misun/.local/lib:$LD_LIBRARY_PATH
# # (gdb) set environment LD_PRELOAD=/home/misun/postpocket/resources/DTO/libdto.so.1.0
# (gdb) run


    echo
    echo "2. Run client"

    echo export LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH}
    echo sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 ./bin/nop/client shmem 1 1 time # count 1, size 1byte
    echo sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 taskset -c 1 ./bin/streaming/client shmem time # count 1, size 1byte
    echo sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 taskset -c 2 ./bin/streaming/client shmem time # count 1, size 1byte
sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 ./bin/mobilenetv2-int8/client shmem 20
sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 IPC_DSA=on ./bin/mobilenetv2-int8_pl/client shmem 20





sudo -E gdb --args env LD_LIBRARY_PATH=/home/misun/.local/lib:$LD_LIBRARY_PATH ./bin/param-sens/server shmem matmul

sudo -E gdb --args env LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} ./bin/param-sens/client shmem 20
sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} LD_PRELOAD=${HOME}/postpocket/resources/DTO/libdto.so.1.0 IPC_DSA=on ./bin/param-sens/client shmem 20


sudo -E gdb --args env LD_LIBRARY_PATH=/home/misun/.local/lib:$LD_LIBRARY_PATH ./bin/param-sens_async/server shmem matmul

sudo -E gdb --args env LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} IPC_DSA=on ./bin/param-sens/client shmem 20
sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} ./bin/param-sens_async/client shmem 20



sudo -E gdb --args env LD_LIBRARY_PATH=/home/misun/.local/lib:$LD_LIBRARY_PATH ./bin/param-sens_pl/server shmem matmul
sudo -E LD_LIBRARY_PATH=/home/misun/.local/lib:$LD_LIBRARY_PATH ./bin/param-sens_pl/server shmem matmul

sudo -E gdb --args env LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} IPC_DSA=on ./bin/param-sens_pl/client shmem 20
sudo -E LD_LIBRARY_PATH=${HOME}/.local/lib:${LD_LIBRARY_PATH} ./bin/param-sens_pl/client shmem 20


}

function hello_world() {
    _round_trip_time nop cpu shmem
}

function unit_test() {
    local op=$1
    _round_trip_time $op cpu shmem
    # _round_trip_time $op cpu grpc
    # _round_trip_time $op dsa shmem
    # _round_trip_time $op dsa grpc
}

function time() {
    mkdir -p ${LOGDIR}/round_trip_time/{nop,echo,nop-pinned,echo-pinned}/{cpu,dsa}/{shmem,grpc}/{256,512,1024,2048,4096}
    mkdir -p ${LOGDIR}/complete/round_trip_time/{nop,echo,nop-pinned,echo-pinned}/{cpu,dsa}/{shmem,grpc}/{256,512,1024,2048,4096}

    for kb in 256 512 1024 2048 4096; do
        SIZE=$((kb * 1024))
        NUMPAGES=$((SIZE/4096)) 
        for i in $(seq $ITERATION); do
            local index=$(printf "%03d" $i)
            for op in nop echo nop-pinned echo-pinned; do
                for device in cpu dsa; do
                    for ipc in shmem grpc; do
                        echo "[$(date +%Y%m%d-%H:%M:%S)] $index / $ITERATION [$op $device $ipc $kb]"
                        local tmpfile=${LOGDIR}/round_trip_time/${op}/${device}/${ipc}/${kb}/${index}.raw
                        local dstfile=${LOGDIR}/complete/round_trip_time/${op}/${device}/${ipc}/${kb}/${index}.raw
                        if [[ ! -f $dstfile ]]; then
                            while true; do
                            _round_trip_time $op $device $ipc &> $tmpfile
                            if [[ $? -eq 0 ]]; then
                                break
                            fi
                            done
                            grep -v "^\[DEBUG\]" $tmpfile > $dstfile
                        fi
                    done
                done
            done
        done
    done
}

function eb() {
    mkdir -p ${LOGDIR}/execution_breakdown/{nop,echo,nop-pinned,echo-pinned}/{cpu,dsa}/{shmem,grpc}/{256,512,1024,2048,4096}
    mkdir -p ${LOGDIR}/complete/execution_breakdown/{nop,echo,nop-pinned,echo-pinned}/{cpu,dsa}/{shmem,grpc}/{256,512,1024,2048,4096}
    for kb in 256 512 1024 2048 4096; do
        SIZE=$((kb * 1024))
        NUMPAGES=$((SIZE/4096)) 
        for i in $(seq $ITERATION); do
            local index=$(printf "%03d" $i)

            for op in nop echo nop-pinned echo-pinned; do
                for device in cpu dsa; do
                    for ipc in shmem grpc; do
                        echo "[$(date +%Y%m%d-%H:%M:%S)] $index / $ITERATION [$op $device $ipc $kb]"
                        local tmpfile=${LOGDIR}/execution_breakdown/${op}/${device}/${ipc}/${kb}/${index}.raw
                        local dstfile=${LOGDIR}/complete/execution_breakdown/${op}/${device}/${ipc}/${kb}/${index}.raw
                        if [[ ! -f $dstfile ]]; then
                            while true; do
                            _execution_breakdown $op $device $ipc &> $tmpfile
                            if [[ $? -eq 0 ]]; then
                                break
                            fi
                            done
                            grep -v "^\[DEBUG\]" $tmpfile > $dstfile
                        fi
                    done
                done
            done
        done
    done
}

function pf() {
    mkdir -p ${LOGDIR}/pagefault/{nop,echo,nop-pinned,echo-pinned}/{cpu,dsa}/{shmem,grpc}/{256,512,1024,2048,4096}
    mkdir -p ${LOGDIR}/complete/pagefault/{nop,echo,nop-pinned,echo-pinned}/{cpu,dsa}/{shmem,grpc}/{256,512,1024,2048,4096}
    for kb in 256 512 1024 2048 4096; do
        SIZE=$((kb * 1024))
        NUMPAGES=$((SIZE/4096)) 
        for i in $(seq $ITERATION); do
            local index=$(printf "%03d" $i)
            for op in nop echo nop-pinned echo-pinned; do
                for device in cpu dsa; do
                    for ipc in shmem grpc; do
                        echo "[$(date +%Y%m%d-%H:%M:%S)] $index / $ITERATION [$op $device $ipc $kb]"
                        local tmpfile=${LOGDIR}/pagefault/${op}/${device}/${ipc}/${kb}/${index}.raw
                        local dstfile=${LOGDIR}/complete/pagefault/${op}/${device}/${ipc}/${kb}/${index}.raw
                        if [[ ! -f $dstfile ]]; then
                            while true; do
                            _pagefault $op $device $ipc &> $tmpfile
                            if [[ $? -eq 0 ]]; then
                                break
                            fi
                            done
                            grep -v "^\[DEBUG\]" $tmpfile > $dstfile
                        fi
                    done
                done
            done
        done
    done
}

function debug() {
    _round_trip_time nop cpu shmem; exit
    
    # _pagefault nop cpu shmem
    # _pagefault nop cpu grpc
    # _execution_breakdown nop cpu shmem
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 0 cpu 1024
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 0 dsa 1024
    # sudo DTO_COLLECT_STATS=1 bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 0 dsa 256
    # _execution_breakdown echo cpu grpc

    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 5 cpu 1024
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 5 dsa 1024
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 6 cpu 512
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 6 dsa 512
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 7 cpu 1024
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 7 dsa 1024
    
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 2 cpu 1024
    # sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh 2 dsa 1024

    # _round_trip_time ssdresnet cpu shmem


    # rm -rf results debug_results_time_*
    # export OPENCV_FFMPEG_THREAD_NUMBER=4
    
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa off --perf
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on  --perf
    # mv results debug_results_time_01_nt=4_unliminted_perf

    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa off --cpubind --perf
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on  --cpubind --perf
    # mv results debug_results_time_01_nt=4_cpubind_perf

    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa off --cpubind
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on  --cpubind
    # mv results debug_results_time_01_nt=4_cpubind

    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa off --cpubind
    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind
    # mv results debug_results_time_02_nt=4_cpubind

    # export OPENCV_FFMPEG_THREAD_NUMBER=4
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa off --cpubind
    # bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind
    # mv results debug_results_time_04_nt=4_gaussian

    chown -R misun * && chgrp -R misun *; exit

    # rm -rf results debug_results_memory_access
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa off  --vtune; sleep 10
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on --vtune
    # mv results debug_results_memory_access
    # chown -R misun * && chgrp -R misun *; exit

    bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on  --cpubind --dsa-cache on   --vtune
    bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on  --cpubind --dsa-cache off  --vtune
    bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa off --cpubind                  --vtune
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on  --cpubind --dsa-cache on
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on  --cpubind --dsa-cache off
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa off --cpubind

    cp -R results debug_results_n=1_memory-access

    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on
    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache off
    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa off --cpubind
    # bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on
    # bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache off
    # bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa off --cpubind

    # cp -R results debug_results_n=2

    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on   --vtune
    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache off  --vtune
    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa off --cpubind                  --vtune
    # bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on   --vtune
    # bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache off  --vtune
    # bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa off --cpubind                  --vtune

    # cp -R results debug_results_n=2_vtune
}

function _round_trip_time() {
    local op=$1 # nop or echo
    local device=$2 # cpu or dsa
    local ipc=$3 # shmem or grpc
    
    echo ">> PARAM " nodebind=true op=$op device=$device ipc=$ipc size=$SIZE count=$COUNT
    echo ">> START"
    sudo -E numactl --cpunodebind=0 --membind=0 bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --ipc $ipc \
        --size $SIZE \
        --count $COUNT \
        --event time # --exec-breakdown none was skipped (default option: none)
    echo ">> END"
}

function _execution_breakdown() {
    local op=$1 # nop or echo
    local device=$2 # cpu or dsa
    local ipc=$3 # shmem or grpc
    local library=$([ $device == "cpu" ] && echo "timedlibc" || echo "timeddto")
    
    echo ">> PARAM " nodebind=true op=$op device=$device ipc=$ipc size=$SIZE count=$COUNT
    echo ">> START"
    sudo -E numactl --cpunodebind=0 --membind=0 bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --ipc $ipc \
        --size $SIZE \
        --count $COUNT \
        --exec-breakdown $library
    echo ">> END"
}

function _pagefault() {
    local op=$1 # nop or echo
    local device=$2 # cpu or dsa
    local ipc=$3 # shmem or grpc

    echo ">> PARAM " nodebind=true op=$op device=$device ipc=$ipc size=$SIZE count=$COUNT
    echo ">> START"
    sudo -E numactl --cpunodebind=0 --membind=0 bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --ipc $ipc \
        --size $SIZE \
        --count $COUNT \
        --exec-breakdown nop \
        --event pagefault
    echo ">> END"
}

# todo:
function _operandsize() {
    local op=$1 # nop or echo
    local device=$2 # cpu or dsa
    local ipc=$3 # shmem or grpc

    echo ">> PARAM " nodebind=true op=$op device=$devicef ipc=$ipc size=$SIZE count=$COUNT
    echo ">> START"
    sudo -E numactl --cpunodebind=0 --membind=0 bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --ipc $ipc \
        --size $SIZE \
        --count $COUNT \
        --exec-breakdown none \
        --event operandsize
    echo ">> END"
}

function init_pfbench_variables() {
    MEMCPY=0
    MEMCPY_AFTER_MARK_DIRTY_EACH_PAGE=1
    MEMCPY_AFTER_MLOCKALL=2
    MEMCPY_TO_THE_SAME_ADDRESS=3
    MEMCPY_PLUS_MLOCK=4
    MEMCPY_WITH_MATMUL_WITHOUT_PINNING=5
    MEMCPY_WITH_MATMUL_WITH_PINNING=6
    MEMCPY_WITH_MATMUL_PLUS_PINNING=7

    MEMCPY_OPS=(
        $MEMCPY
        $MEMCPY_AFTER_MARK_DIRTY_EACH_PAGE
        $MEMCPY_AFTER_MLOCKALL
        $MEMCPY_TO_THE_SAME_ADDRESS
        $MEMCPY_PLUS_MLOCK
        $MEMCPY_WITH_MATMUL_WITHOUT_PINNING
        $MEMCPY_WITH_MATMUL_WITH_PINNING
        $MEMCPY_WITH_MATMUL_PLUS_PINNING
    )

    # MEMCPY_HUGEPAGE=101
    # MEMCPY_HUGEPAGE_AFTER_MARK_DIRTY_EACH_PAGE=102
    # MEMCPY_HUGEPAGE_AFTER_MLOCKALL=103
}

function pfbench() {
    mkdir -p ${ROOTDIR}/logs/ubench/memcpy/{0,1,2,3,4,5,6,7}/{cpu}/{256,512,1024,2048,4096}
    mkdir -p ${ROOTDIR}/logs/complete/ubench/memcpy/{0,1,2,3,4,5,6,7}/{cpu,dsa}/{256,512,1024,2048,4096}
    for kb in 256 512 1024 2048 4096; do
        SIZE=$((kb * 1024))
        NUMPAGES=$((SIZE/4096)) 
        for i in $(seq $ITERATION); do
            local index=$(printf "%03d" $i)
            for op in ${MEMCPY_OPS[@]}; do
                for device in cpu dsa; do
                    echo "[$(date +%Y%m%d-%H:%M:%S)] $index / $ITERATION [$op $device $kb]"
                    local tmpfile=${ROOTDIR}/logs/ubench/memcpy/${op}/${device}/${kb}/${index}.raw
                    local dstfile=${ROOTDIR}/logs/complete/ubench/memcpy/${op}/${device}/${kb}/${index}.raw
                    if [[ ! -f $dstfile ]]; then
                        sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh $op $device $NUMPAGES &> $tmpfile
                        grep -v "^\[DEBUG\]" $tmpfile > $dstfile
                    fi
                done
            done
        done
    done
}

function waitmode() {
    mkdir -p ${ROOTDIR}/logs/ubench/waitmode/{2,6}/{cpu,yield,umwait,busypoll}/{256,512,1024,2048,4096}
    mkdir -p ${ROOTDIR}/logs/complete/ubench/waitmode/{2,6}/{cpu,yield,umwait,busypoll}/{256,512,1024,2048,4096}
    for kb in 256 512 1024 2048 4096; do
        SIZE=$((kb * 1024))
        NUMPAGES=$((SIZE/4096)) 
        for i in $(seq $ITERATION); do
            local index=$(printf "%03d" $i)
            for op in 2 6; do
                for device in cpu dsa; do
                    echo "[$(date +%Y%m%d-%H:%M:%S)] $index / $ITERATION [$op $device $kb]"
                    if [[ $device = "dsa" ]]; then
                        for waitmode in yield umwait busypoll; do
                            local tmpfile=${ROOTDIR}/logs/ubench/waitmode/${op}/${waitmode}/${kb}/${index}.raw
                            local dstfile=${ROOTDIR}/logs/complete/ubench/waitmode/${op}/${waitmode}/${kb}/${index}.raw
                            if [[ ! -f $dstfile ]]; then
                                sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh $op $device $NUMPAGES $waitmode &> $tmpfile
                                grep -v "^\[DEBUG\]" $tmpfile > $dstfile
                            fi
                        done
                    else
                        local tmpfile=${ROOTDIR}/logs/ubench/waitmode/${op}/cpu/${kb}/${index}.raw
                        local dstfile=${ROOTDIR}/logs/complete/ubench/waitmode/${op}/cpu/${kb}/${index}.raw
                        if [[ ! -f $dstfile ]]; then
                            sudo bash ${ROOTDIR}/ubench/1_pagefault/engine.sh $op $device $NUMPAGES &> $tmpfile
                            grep -v "^\[DEBUG\]" $tmpfile > $dstfile
                        fi
                    fi
                done
            done
        done
    done
}

function streaming() {
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa off
    # bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa on
    exit


    for iter in $(seq 1 10); do
    echo iter=$iter

    echo exp 1
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa off --cpubind

    echo exp 2
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa off --cpubind

    echo exp 3
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa off --cpubind --perf

    echo exp 4
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa off --cpubind --perf

    echo exp 5
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 6
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 7
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --perf

    echo exp 8
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --perf


    echo exp 9
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa off --cpubind

    echo exp 10
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa off --cpubind

    echo exp 11
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa off --cpubind --perf

    echo exp 12
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa off --cpubind --perf

    echo exp 13
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 14
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 15
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --perf

    echo exp 16
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --perf

    done


    # # line for debugging
    # # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on --vtune; exit

    # echo exp vtune 1
    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on --vtune
    # bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --vtune

    # echo exp vtune 2
    # bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa off --vtune
    # bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa off --vtune

    # echo exp vtune 3
    # bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on --vtune
    # bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --vtune

    # echo exp vtune 4
    # bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa off --vtune
    # bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa off --vtune

    # # when you debug..???
    # bash scripts/experiments.sh streaming -n 1 --ipc shmem --dsa on --cpubind
}

function streaming_on_memory() {

    for iter in $(seq 1 7); do
    echo iter=$iter

    echo exp 1
    bash scripts/experiments.sh streaming-wo-disk -n 4 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh streaming-wo-disk -n 4 --ipc shmem --dsa off --cpubind

    echo exp 2
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa off --cpubind

    echo exp 3
    bash scripts/experiments.sh streaming-wo-disk -n 4 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh streaming-wo-disk -n 4 --ipc shmem --dsa off --cpubind --perf

    echo exp 4
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa off --cpubind --perf

    echo exp 5
    bash scripts/experiments.sh streaming-wo-disk -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh streaming-wo-disk -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 6
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 7
    bash scripts/experiments.sh streaming-wo-disk -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh streaming-wo-disk -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --perf

    echo exp 8
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh streaming-wo-disk -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --perf


    echo exp 9
    bash scripts/experiments.sh gaussian-service -n 4 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh gaussian-service -n 4 --ipc shmem --dsa off --cpubind

    echo exp 10
    bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa off --cpubind

    echo exp 11
    bash scripts/experiments.sh gaussian-service -n 4 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh gaussian-service -n 4 --ipc shmem --dsa off --cpubind --perf

    echo exp 12
    bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa off --cpubind --perf

    echo exp 13
    bash scripts/experiments.sh gaussian-service -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh gaussian-service -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 14
    bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 15
    bash scripts/experiments.sh gaussian-service -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh gaussian-service -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --perf

    echo exp 16
    bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh gaussian-service -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --perf

    done
}

function streaming_pinned() {
    for iter in $(seq 1 4); do
    echo iter=$iter, pinned
    echo exp 1
    bash scripts/experiments.sh streaming-pinned -n 4 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh streaming-pinned -n 4 --ipc shmem --dsa off --cpubind

    echo exp 2
    bash scripts/experiments.sh streaming-pinned -n 2 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh streaming-pinned -n 2 --ipc shmem --dsa off --cpubind

    echo exp 3
    bash scripts/experiments.sh streaming-pinned -n 4 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh streaming-pinned -n 4 --ipc shmem --dsa off --cpubind --perf

    echo exp 4
    bash scripts/experiments.sh streaming-pinned -n 2 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh streaming-pinned -n 2 --ipc shmem --dsa off --cpubind --perf

    echo exp 5
    bash scripts/experiments.sh streaming-pinned -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh streaming-pinned -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 6
    bash scripts/experiments.sh streaming-pinned -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh streaming-pinned -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 7
    bash scripts/experiments.sh streaming-pinned -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh streaming-pinned -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --perf

    echo exp 8
    bash scripts/experiments.sh streaming-pinned -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh streaming-pinned -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --perf


    echo exp 9
    bash scripts/experiments.sh gaussian-pinned -n 4 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh gaussian-pinned -n 4 --ipc shmem --dsa off --cpubind

    echo exp 10
    bash scripts/experiments.sh gaussian-pinned -n 2 --ipc shmem --dsa on  --cpubind
    bash scripts/experiments.sh gaussian-pinned -n 2 --ipc shmem --dsa off --cpubind

    echo exp 11
    bash scripts/experiments.sh gaussian-pinned -n 4 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh gaussian-pinned -n 4 --ipc shmem --dsa off --cpubind --perf

    echo exp 12
    bash scripts/experiments.sh gaussian-pinned -n 2 --ipc shmem --dsa on  --cpubind --perf
    bash scripts/experiments.sh gaussian-pinned -n 2 --ipc shmem --dsa off --cpubind --perf

    echo exp 13
    bash scripts/experiments.sh gaussian-pinned -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh gaussian-pinned -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 14
    bash scripts/experiments.sh gaussian-pinned -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on
    bash scripts/experiments.sh gaussian-pinned -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off

    echo exp 15
    bash scripts/experiments.sh gaussian-pinned -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh gaussian-pinned -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --perf

    echo exp 16
    bash scripts/experiments.sh gaussian-pinned -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf
    bash scripts/experiments.sh gaussian-pinned -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --perf
    done

    for iter in $(seq 1 4); do
    echo iter=$iter, waitmode=busypoll

    echo exp 1
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on  --cpubind --dsa-wait busypoll
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa off --cpubind --dsa-wait busypoll

    echo exp 2
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-wait busypoll
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa off --cpubind --dsa-wait busypoll

    echo exp 3
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on  --cpubind --perf --dsa-wait busypoll
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa off --cpubind --perf --dsa-wait busypoll

    echo exp 4
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --perf --dsa-wait busypoll
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa off --cpubind --perf --dsa-wait busypoll

    echo exp 5
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --dsa-wait busypoll
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --dsa-wait busypoll

    echo exp 6
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --dsa-wait busypoll
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --dsa-wait busypoll

    echo exp 7
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf --dsa-wait busypoll
    bash scripts/experiments.sh streaming -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --perf --dsa-wait busypoll

    echo exp 8
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf --dsa-wait busypoll
    bash scripts/experiments.sh streaming -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --perf --dsa-wait busypoll


    echo exp 9
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind --dsa-wait busypoll
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa off --cpubind --dsa-wait busypoll

    echo exp 10
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-wait busypoll
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa off --cpubind --dsa-wait busypoll

    echo exp 11
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind --perf --dsa-wait busypoll
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa off --cpubind --perf --dsa-wait busypoll

    echo exp 12
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --perf --dsa-wait busypoll
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa off --cpubind --perf --dsa-wait busypoll

    echo exp 13
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --dsa-wait busypoll
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --dsa-wait busypoll

    echo exp 14
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --dsa-wait busypoll
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --dsa-wait busypoll

    echo exp 15
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf --dsa-wait busypoll
    bash scripts/experiments.sh gaussian -n 4 --ipc shmem --dsa on --cpubind --dsa-cache off --perf --dsa-wait busypoll

    echo exp 16
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on  --cpubind --dsa-cache on --perf --dsa-wait busypoll
    bash scripts/experiments.sh gaussian -n 2 --ipc shmem --dsa on --cpubind --dsa-cache off --perf --dsa-wait busypoll

    done
}

function pfbench_memcpy() {
    local tmpfile=${ROOTDIR}/logs/ubench/memcpy/${TIMESTAMP}.tmp
    echo ">> PARAM " nodebind=true op=memcpy device=cpu ipc=shmem size=$SIZE count=$COUNT
    echo ">> START"
    sudo -E numactl --cpunodebind=0 --membind=0 bash ${ROOTDIR}/scripts/experiments.sh memcpy-exp \
        --ipc shmem \
        --size $SIZE \
        --count $COUNT \
        --exec-breakdown none \
        --event ubench \
        --ubench-type memcpy
    echo ">> END"
}

function matmul() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=matmul

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}-size=${size}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --num-client $numclients &> $working_dir/raw/cpu-time.log
    total_time_list=$(cat $working_dir/raw/cpu-time.log | grep total_time | awk '{print $2}')
    total_time=0
    for time in $total_time_list; do
        total_time=$((total_time + time))
    done
    total_time=$((total_time / $numclients))

    handling_time_list=$(cat $working_dir/raw/cpu-time.log | grep handling_time | awk '{print $2}')
    handling_time=0
    for time in $handling_time_list; do
        handling_time=$((handling_time + time))
    done
    handling_time=$((handling_time / (count+1)))

    echo total_time="$total_time"
    echo handling_time="$handling_time"
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log
    total_time_list=$(cat $working_dir/raw/dsa-time-cache_off.log | grep total_time | awk '{print $2}')
    handling_time_list=$(cat $working_dir/raw/dsa-time-cache_off.log | grep handling_time | awk '{print $2}')
    total_time=0
    for time in $total_time_list; do
        total_time=$((total_time + time))
    done
    total_time=$((total_time / $numclients))
    handling_time=0
    for time in $handling_time_list; do
        handling_time=$((handling_time + time))
    done
    handling_time=$((handling_time / (count+1)))

    echo total_time="$total_time"
    echo handling_time="$handling_time"
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log
    total_time_list=$(cat $working_dir/raw/dsa-time-cache_on.log | grep total_time | awk '{print $2}')
    handling_time_list=$(cat $working_dir/raw/dsa-time-cache_on.log | grep handling_time | awk '{print $2}')
    total_time=0
    for time in $total_time_list; do
        total_time=$((total_time + time))
    done
    total_time=$((total_time / $numclients))
    handling_time=0
    for time in $handling_time_list; do
        handling_time=$((handling_time + time))
    done
    handling_time=$((handling_time / (count+1)))
    echo total_time="$total_time"
    echo handling_time="$handling_time"
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function matmul_async() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=matmul_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}-size=${size}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --num-client $numclients &> $working_dir/raw/cpu-time.log
    total_time_list=$(cat $working_dir/raw/cpu-time.log | grep total_time | awk '{print $2}')
    total_time=0
    for time in $total_time_list; do
        total_time=$((total_time + time))
    done
    total_time=$((total_time / $numclients))

    handling_time_list=$(cat $working_dir/raw/cpu-time.log | grep handling_time | awk '{print $2}')
    handling_time=0
    for time in $handling_time_list; do
        handling_time=$((handling_time + time))
    done
    handling_time=$((handling_time / (count+1)))

    echo total_time="$total_time"
    echo handling_time="$handling_time"
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log
    total_time_list=$(cat $working_dir/raw/dsa-time-cache_off.log | grep total_time | awk '{print $2}')
    handling_time_list=$(cat $working_dir/raw/dsa-time-cache_off.log | grep handling_time | awk '{print $2}')
    total_time=0
    for time in $total_time_list; do
        total_time=$((total_time + time))
    done
    total_time=$((total_time / $numclients))
    handling_time=0
    for time in $handling_time_list; do
        handling_time=$((handling_time + time))
    done
    handling_time=$((handling_time / (count+1)))

    echo total_time="$total_time"
    echo handling_time="$handling_time"
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log
    total_time_list=$(cat $working_dir/raw/dsa-time-cache_on.log | grep total_time | awk '{print $2}')
    handling_time_list=$(cat $working_dir/raw/dsa-time-cache_on.log | grep handling_time | awk '{print $2}')
    total_time=0
    for time in $total_time_list; do
        total_time=$((total_time + time))
    done
    total_time=$((total_time / $numclients))
    handling_time=0
    for time in $handling_time_list; do
        handling_time=$((handling_time + time))
    done
    handling_time=$((handling_time / (count+1)))
    echo total_time="$total_time"
    echo handling_time="$handling_time"
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log

}

function vit() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=vit

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --num-client $numclients &> $working_dir/raw/cpu-time.log

    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log
    
    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log
    
    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> START"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function vit_async() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=vit_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --num-client $numclients &> $working_dir/raw/cpu-time.log
    
    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log
    
    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log
    
    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    # parse_perf \
    #     "cpu" \
    #     $working_dir/raw/perf-cpu.log &> $working_dir/perf.log
    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function vit_pl() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=vit_pl

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    # echo
    # echo ">> $(date)"
    # echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    # echo ">> START"
    # sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
    #     --cpubind \
    #     --ipc shmem \
    #     --size $size \
    #     --count $count \
    #     --num-client $numclients &> $working_dir/raw/cpu-time.log
    # total_time_list=$(cat $working_dir/raw/cpu-time.log | grep total_time | awk '{print $2}')
    # total_time=0
    # for time in $total_time_list; do
    #     total_time=$((total_time + time))
    # done
    # total_time=$((total_time / $numclients))

    # handling_time_list=$(cat $working_dir/raw/cpu-time.log | grep handling_time | awk '{print $2}')
    # handling_time=0
    # for time in $handling_time_list; do
    #     handling_time=$((handling_time + time))
    # done
    # handling_time=$((handling_time / (count+1)))

    # echo total_time="$total_time"
    # echo handling_time="$handling_time"
    # echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log
    total_time_list=$(cat $working_dir/raw/dsa-time-cache_off.log | grep total_time | awk '{print $2}')
    handling_time_list=$(cat $working_dir/raw/dsa-time-cache_off.log | grep handling_time | awk '{print $2}')
    total_time=0
    for time in $total_time_list; do
        total_time=$((total_time + time))
    done
    total_time=$((total_time / $numclients))
    handling_time=0
    for time in $handling_time_list; do
        handling_time=$((handling_time + time))
    done
    handling_time=$((handling_time / (count+1)))

    echo total_time="$total_time"
    echo handling_time="$handling_time"
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log
    total_time_list=$(cat $working_dir/raw/dsa-time-cache_on.log | grep total_time | awk '{print $2}')
    handling_time_list=$(cat $working_dir/raw/dsa-time-cache_on.log | grep handling_time | awk '{print $2}')
    total_time=0
    for time in $total_time_list; do
        total_time=$((total_time + time))
    done
    total_time=$((total_time / $numclients))
    handling_time=0
    for time in $handling_time_list; do
        handling_time=$((handling_time + time))
    done
    handling_time=$((handling_time / (count+1)))
    echo total_time="$total_time"
    echo handling_time="$handling_time"
    echo ">> END"

    # echo 
    # echo ">> $(date)"
    # echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    # echo ">> START"
    # sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
    #     --perf \
    #     --ipc shmem \
    #     --size $size \
    #     --count $count \
    #     --dsa-cache off \
    #     --cpubind \
    #     --num-client $numclients &> $working_dir/raw/perf-cpu.log
    # echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function mobilenetv2() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=mobilenetv2

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log
        
    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dto-time.log
    unset LD_PRELOAD
    print_metric $working_dir/raw/dto-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dto.log
    unset LD_PRELOAD
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dto,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dto.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    # parse_perf \
    #     "dto" \
    #     $working_dir/raw/perf-dto.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function mobilenetv2_async() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=mobilenetv2_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --num-client $numclients &> $working_dir/raw/cpu-time.log
    
    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function mobilenetv2_pl() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=mobilenetv2_pl

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    # echo
    # echo ">> $(date)"
    # echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    # echo ">> START"
    # sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
    #     --cpubind \
    #     --ipc shmem \
    #     --size $size \
    #     --count $count \
    #     --num-client $numclients &> $working_dir/raw/cpu-time.log
    # total_time_list=$(cat $working_dir/raw/cpu-time.log | grep total_time | awk '{print $2}')
    # total_time=0
    # for time in $total_time_list; do
    #     total_time=$((total_time + time))
    # done
    # total_time=$((total_time / $numclients))

    # handling_time_list=$(cat $working_dir/raw/cpu-time.log | grep handling_time | awk '{print $2}')
    # handling_time=0
    # for time in $handling_time_list; do
    #     handling_time=$((handling_time + time))
    # done
    # handling_time=$((handling_time / (count+1)))

    # echo total_time="$total_time"
    # echo handling_time="$handling_time"
    # echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    # echo 
    # echo ">> $(date)"
    # echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    # echo ">> START"
    # sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
    #     --perf \
    #     --ipc shmem \
    #     --size $size \
    #     --count $count \
    #     --dsa-cache off \
    #     --cpubind \
    #     --num-client $numclients &> $working_dir/raw/perf-cpu.log
    # echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}


function xgboost() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=xgboost

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log

    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dto-time.log
    unset LD_PRELOAD
    print_metric $working_dir/raw/dto-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log
    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dto.log
    unset LD_PRELOAD
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dto,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dto.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    # parse_perf \
    #     "dto" \
    #     $working_dir/raw/perf-dto.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function xgboost_async() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=xgboost_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log

    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function xgboost_pl() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=xgboost_pl

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function pagerank() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=pagerank

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log

    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dto-time.log
    unset LD_PRELOAD
    print_metric $working_dir/raw/dto-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dto.log
    unset LD_PRELOAD
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    # parse_perf \
    #     "dto" \
    #     $working_dir/raw/perf-dto.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function pagerank_async() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=pagerank_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log

    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function pagerank_pl() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=pagerank_pl

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function async_run_for_submission() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=mobilenetv2_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa off \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa off \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu-cache_off.log
    echo ">> END"

    parse_perf \
        "cpu" \
        $working_dir/raw/perf-cpu-cache_off.log &> $working_dir/perf.log

    cat $working_dir/perf.log

    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=xgboost_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa off \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa off \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu-cache_off.log
    echo ">> END"

    parse_perf \
        "cpu" \
        $working_dir/raw/perf-cpu-cache_off.log &> $working_dir/perf.log

    cat $working_dir/perf.log

}

function milvus_mobilenetv2() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=milvus_mobilenetv2

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log

    print_metric $working_dir/raw/cpu-time.log DBlookupactualWorkDone
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log DBlookupactualWorkDone
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log DBlookupactualWorkDone
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function milvus_mobilenetv2_async() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=milvus_mobilenetv2_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log

    print_metric $working_dir/raw/cpu-time.log DBlookupactualWorkDone
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log DBlookupactualWorkDone
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log DBlookupactualWorkDone
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function milvus_mobilenetv2_pl() {
    local size=${SIZE:-4096} # deprecated
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=milvus_mobilenetv2_pl

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log DBlookupactualWorkDone
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log DBlookupactualWorkDone
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}


function param_sens() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=param-sens

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}-size=${size}-cache=${CACHEMODE}-matmul=${MATMULMODE}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log
        
    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/dto-time.log
    unset LD_PRELOAD
    print_metric $working_dir/raw/dto-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-dto.log
    unset LD_PRELOAD
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dto,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dto.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function param_sens_async() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=param-sens_async

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}-size=${size}-cache=${CACHEMODE}-matmul=${MATMULMODE}
    mkdir -p $working_dir/raw

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/cpu-time.log
    
    print_metric $working_dir/raw/cpu-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/dto-time.log
    unset LD_PRELOAD
    print_metric $working_dir/raw/dto-time.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-cpu.log
    echo ">> END"

    echo 
    echo ">> $(date)"
    echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    export LD_PRELOAD=${ROOTDIR}/dependencies/DTO/libdto.so.1.0
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --num-client $numclients &> $working_dir/raw/perf-dto.log
    unset LD_PRELOAD
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "cpu,dto,dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-cpu.log \
        $working_dir/raw/perf-dto.log \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

function param_sens_pl() {
    local size=${SIZE:-4096}
    local count=${COUNT:-3}
    local numclients=${NUMCLIENTS:-2}
    local op=param-sens_pl

    local total_time=0
    local handling_time=0

    local working_dir=${ROOTDIR}/logs/$(date +%Y%m%d)/${op}-n=${numclients}-size=${size}-cache=${CACHEMODE}-matmul=${MATMULMODE}
    mkdir -p $working_dir/raw

    # echo
    # echo ">> $(date)"
    # echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    # echo ">> START"
    # sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
    #     --cpubind \
    #     --ipc shmem \
    #     --size $size \
    #     --count $count \
    #     --num-client $numclients &> $working_dir/raw/cpu-time.log
    # total_time_list=$(cat $working_dir/raw/cpu-time.log | grep total_time | awk '{print $2}')
    # total_time=0
    # for time in $total_time_list; do
    #     total_time=$((total_time + time))
    # done
    # total_time=$((total_time / $numclients))

    # handling_time_list=$(cat $working_dir/raw/cpu-time.log | grep handling_time | awk '{print $2}')
    # handling_time=0
    # for time in $handling_time_list; do
    #     handling_time=$((handling_time + time))
    # done
    # handling_time=$((handling_time / (count+1)))

    # echo total_time="$total_time"
    # echo handling_time="$handling_time"
    # echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_off.log

    print_metric $working_dir/raw/dsa-time-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=total_time
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --cpubind \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/dsa-time-cache_on.log

    print_metric $working_dir/raw/dsa-time-cache_on.log
    echo ">> END"

    # echo 
    # echo ">> $(date)"
    # echo ">> PARAM " dev=cpu cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    # echo ">> START"
    # sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
    #     --perf \
    #     --ipc shmem \
    #     --size $size \
    #     --count $count \
    #     --dsa-cache off \
    #     --cpubind \
    #     --num-client $numclients &> $working_dir/raw/perf-cpu.log
    # echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=false cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache off \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_off.log
    echo ">> END"

    echo
    echo ">> $(date)"
    echo ">> PARAM " dev=dsa cache_inj=true cpubind=true numclients=$numclients count=$count value=perf
    echo ">> START"
    sudo -E bash ${ROOTDIR}/scripts/experiments.sh ${op}-exp \
        --dsa on \
        --perf \
        --ipc shmem \
        --size $size \
        --count $count \
        --dsa-cache on \
        --cpubind \
        --dsa-wait ${WAITMODE:-yield} \
        --cache-mode ${CACHEMODE:-off} \
        --matmul-mode ${MATMULMODE:-off} \
        --num-client $numclients &> $working_dir/raw/perf-dsa-cache_on.log
    echo ">> END"

    parse_perf \
        "dsa-cache_off,dsa-cache_on" \
        $working_dir/raw/perf-dsa-cache_off.log \
        $working_dir/raw/perf-dsa-cache_on.log &> $working_dir/perf.log

    cat $working_dir/perf.log
}

sudo sh -c 'echo 0 > /proc/sys/kernel/nmi_watchdog'
sudo sh -c 'echo 0 > /proc/sys/kernel/nmi_watchdog'
main "$@"
sudo sh -c 'echo 1 > /proc/sys/kernel/nmi_watchdog'
exit


SCRIPTDIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" >/dev/null 2>&1 && pwd )"
SCRIPT=$(basename "$0")

EXEC_BREAKDOWN=(timedlibc timeddto chunksize)
IPC_TYPES=(shmem grpc)

for op in echo nop; do
    for ipc in ${IPC_TYPES[@]}; do
        for size in 1 2 4; do
            for breakdown in ${EXEC_BREAKDOWN[@]}; do
echo '>> PARAM ' nodebind=true op=$op ipc=$ipc size=$size breakdown=$breakdown
echo '>> START'
sudo -E numactl --cpunodebind=0 --membind=0 bash ${SCRIPTDIR}/scripts/experiments.sh ${op}-exp \
    --ipc $ipc \
    --size $(bc <<< "1024*1024*${size}") \
    --count 31 \
    --exec-breakdown $breakdown
echo '>> END'
echo ========================================
            done
        done
    done
done



for op in echo nop; do
    for ipc in ${IPC_TYPES[@]}; do
        for size in 1 2 4; do
            for breakdown in ${EXEC_BREAKDOWN[@]}; do
echo '>> PARAM ' nodebind=false op=$op ipc=$ipc size=$size breakdown=$breakdown
echo '>> START'
sudo -E numactl --interleave=all bash ${SCRIPTDIR}/scripts/experiments.sh ${op}-exp \
    --ipc $ipc \
    --size $(bc <<< "1024*1024*${size}") \
    --count 31 \
    --exec-breakdown $breakdown
echo '>> END'
echo ========================================
            done
        done
    done
done

