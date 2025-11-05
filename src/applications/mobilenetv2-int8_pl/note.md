```
numactl --hardware
numactl --physcpubind=20 --membind=0  ./client shmem
numactl --cpunodebind=0 --membind=0 perf stat ./client shmem

# call graph
sudo perf record -g  ./client shmem
sudo perf report
sudo perf report --stdio -i perf.data > perf_report.txt
sudo perf script -i perf.data > perf_dump.txt

```
* 

```
perf stat -e L1-dcache-load-misses,L1-dcache-loads,L1-dcache-store-misses,L1-dcache-stores,L1-icache-load-misses,L1-icache-loads,l2_request.all,l2_request.miss,LLC-load-misses,LLC-loads,LLC-store-misses,LLC-stores,bus-cycles,node-loads,node-load-misses,mem-loads,mem-loads-aux,mem-stores,page-faults -o perf-reg.txt ./client shmem

numactl --physcpubind=20 --membind=0 perf stat -e LL1-dcache-load-misses,L1-dcache-loads,L1-dcache-store-misses,L1-dcache-stores,L1-icache-load-misses,L1-icache-loads,l2_request.all,l2_request.miss,LLC-load-misses,LLC-loads,LLC-store-misses,LLC-stores,bus-cycles,node-loads,node-load-misses,mem-loads,mem-loads-aux,mem-stores,page-faults -o perf-opt.txt ./client shmem

numactl --cpunodebind=1 --membind=0 perf stat -e L1-dcache-load-misses,L1-dcache-loads,L1-dcache-store-misses,L1-dcache-stores,L1-icache-load-misses,L1-icache-loads,l2_request.all,l2_request.miss,LLC-load-misses,LLC-loads,LLC-store-misses,LLC-stores,bus-cycles,node-loads,node-load-misses,mem-loads,mem-loads-aux,mem-stores,page-faults -o perf-worst.txt ./client shmem

```