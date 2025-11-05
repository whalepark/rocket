import sys
import os
import shutil
import csv

script_dir = os.path.dirname(__file__)
env_info = {}
total_num_messages = 346

def parse(dir_path):
    dir_path = os.path.abspath(dir_path)
    print_env_info(dir_path)
    
    if env_info['IPC'] == 'grpc':
        shutil.rmtree(dir_path)
        return

    if env_info['PERF'] == 'off':
        consume, comm, produce, num_clients = get_t(dir_path)
    else:
        server_hitrate, server_pagefaults = get_server_counters(dir_path)
        client_hitrate, client_pagefaults = get_client_counters(dir_path)
        _, _, _, num_clients = get_t(dir_path)  # Assuming these are still relevant

    # Identify workload and resource type from the path
    workload = 'gaussian' if 'gaussian' in dir_path else 'streaming'
    resource_type = 'unlimited' if env_info['CPU_BIND'] == 'off' else 'oversubscribed' if num_clients > 5 else 'matched'
    wait_mode = env_info.get('DSA_WAIT_METHOD', 'unknown')  # Default if not found
    cache_injection = env_info.get('DSA_CACHE_INJECTION', 'unknown')  # Default if not found

    # Prepare data row
    row = [
        workload,
        resource_type,
        'cpu' if 'cpu' in dir_path else 'dsa',
        wait_mode,
        cache_injection,
        num_clients,
        server_hitrate if 'server_hitrate' in locals() else 'n/a',
        server_pagefaults if 'server_pagefaults' in locals() else 'n/a',
        client_hitrate if 'client_hitrate' in locals() else 'n/a',
        client_pagefaults if 'client_pagefaults' in locals() else 'n/a',
        comm if 'comm' in locals() else 'n/a',
        produce if 'produce' in locals() else 'n/a',
        consume if 'consume' in locals() else 'n/a'
    ]

    return row

def main(rootpaths):
    num_subdir = 0
    subdirectories = ['streaming/cpu', 'streaming/dsa', 'gaussian/cpu', 'gaussian/dsa']
    rows = []

    for rootpath in rootpaths:
        for subdir in subdirectories:
            full_path = os.path.join(rootpath, subdir)
            if os.path.exists(full_path):
                for dir in os.listdir(full_path):
                    path = os.path.join(full_path, dir)
                    if os.path.isdir(path):
                        num_subdir += 1
                        row = parse(path)
                        if row:
                            rows.append(row)
            else:
                print(f"Directory {full_path} does not exist.")
                
        print(f"Total number of subdirectories: {num_subdir}")


    # Write to CSV
    with open(script_dir + '/../tmp/summary_output.csv', 'w', newline='') as csvfile:
        writer = csv.writer(csvfile)
        writer.writerow(['workloads', 'resource', 'dsa or cpu', 'waitmode', 'cache injection', 'num_clients', 'server/$hitrate', 'server/pagefault', 'client/$hitrate', 'client/pagefault', 't_comm', 't_produce', 't_consume'])
        writer.writerows(rows)
        
# def parse(dir_path):
#     dir_path = os.path.abspath(dir_path)
#     print_env_info(dir_path)
#     if env_info['IPC'] == 'grpc':
#         shutil.rmtree(dir_path)
#         return
    
#     print('>')
#     if env_info['PERF'] == 'off':
#         consume, comm, produce, num_clients = get_t(dir_path)
#         print(f'consume: {consume}')
#         print(f'comm: {comm}')
#         print(f'produce: {produce}')
#         print(f'num_clients: {num_clients}')
#     else:
#         server_hitrate, server_pagefaults = get_server_counters(dir_path)
#         client_hitrate, client_pagefaults = get_client_counters(dir_path)
#         print(f'server_hitrate: {server_hitrate}')
#         print(f'server_pagefaults: {server_pagefaults}')
#         print(f'client_hitrate: {client_hitrate}')
#         print(f'client_pagefaults: {client_pagefaults}')



def print_env_info(dir_path):
    print('')
    print(dir_path)
    with open(os.path.join(dir_path, 'env.log'), 'r') as f:
        lines = f.readlines()
        for line in lines:
            if '=' in line:
                try:
                    key, value = line.strip().split('=')
                    env_info[key] = value
                    print(line.strip())
                except:
                    print(line.strip(), '(ignored)')

# def get_t(dir_path):
#     total_exec_times=[]
#     service_time_clients=[]
#     service_time_server=0
#     first_client = True
#     num_clients = 0

#     for file in os.listdir(dir_path):
#         if 'client' in file:
#             if first_client:
#                 total_num_messages = get_total_num_messages(os.path.join(dir_path, file))
#                 first_client = False
#             total_exec_time = get_total_exec_time(os.path.join(dir_path, file))
#             total_exec_times.append(total_exec_time)
#             service_time_client = get_service_time_client(os.path.join(dir_path, file))
#             service_time_clients.append(service_time_client)
#             num_clients += 1
#         elif 'server' in file:
#             service_time_server = get_service_time_server(os.path.join(dir_path, file))
            
#     print('total_exec_times: ', total_exec_times)
#     print('service_time_clients: ', service_time_clients)
#     print('service_time_server: ', service_time_server)
#     print('num_clients: ', num_clients)
            
#     sum_total_exec_time = sum(total_exec_times)
#     sum_service_time_client = sum(service_time_clients)
    
#     print("sum_total_exec_time: ", sum_total_exec_time)
#     print("sum_service_time_client: ", sum_service_time_client)
            
#     consume = sum_total_exec_time - sum_service_time_client
#     comm = sum_service_time_client - service_time_server
#     produce = service_time_server
    
#     print("consume: ", consume)
#     print("comm: ", comm)
#     print("produce: ", produce)
    
#     print(f'consume/#clients({num_clients}): {consume/num_clients}')
#     print(f'comm/#clients({num_clients}): {comm/num_clients}')
#     print(f'produce/#clients({num_clients}): {produce/num_clients}')

def get_t(dir_path):
    total_exec_times = []
    service_time_clients = []
    service_time_server = 0
    first_client = True
    num_clients = 0

    for file in os.listdir(dir_path):
        if 'client' in file:
            if first_client:
                total_num_messages = get_total_num_messages(os.path.join(dir_path, file))
                first_client = False
            total_exec_time = get_total_exec_time(os.path.join(dir_path, file))
            total_exec_times.append(total_exec_time)
            service_time_client = get_service_time_client(os.path.join(dir_path, file))
            service_time_clients.append(service_time_client)
            num_clients += 1
        elif 'server' in file:
            service_time_server = get_service_time_server(os.path.join(dir_path, file))
            
    sum_total_exec_time = sum(total_exec_times)
    sum_service_time_client = sum(service_time_clients)

    consume = sum_total_exec_time - sum_service_time_client
    comm = sum_service_time_client - service_time_server
    produce = service_time_server

    return consume, comm, produce, num_clients
    
def get_total_num_messages(file):
    with open(file, 'r') as f:
        lines = f.readlines()
        for line in lines:
            if 'totalNumMessages' in line and 'isDigit' not in line:
                # try:
                    return int(line.strip().split()[4])
                # except:
                #     print(line)
            
    return total_num_messages
    
def get_total_exec_time(file):
    with open(file, 'r') as f:
        lines = f.readlines()
        for line in lines:
            if 'Elapsed time' in line:
                return int(line.split()[2])
            
    print("Elapsed time not found in file: ", file)
    shutil.rmtree(os.path.dirname(file))
    return None

def get_service_time_client(file):
    with open(file, 'r') as f:
        lines = f.readlines()
        for line in lines:
            if 'results' in line and 'Sum' in line:
                return int(line.split()[1].split('=')[1])/1000 # to make milliseconds
            
    print("Service time not found in file: ", file)
    return None

def get_service_time_server(file):
    service_times = []
    with open(file, 'r') as f:
        lines = f.readlines()
        for line in lines:
            if line.startswith('[results/handling_time'):
                service_times.append(int(line.split()[1]))
                
    return sum(service_times)/1000 # to make milliseconds
            
    raise Exception("Service time not found in file: ", file)

def get_server_counters(dir_path):
    cache_misses = 0
    cache_references = 0
    page_faults = 0
    
    for file in os.listdir(dir_path):
        if 'server' in file:
            with open(os.path.join(dir_path, file), 'r') as f:
                lines = f.readlines()
                for line in lines:
                    if 'cache-misses' in line:
                        cache_misses = int(line.strip().replace(',', '').split()[0])
                    elif 'cache-references' in line:
                        cache_references = int(line.strip().replace(',', '').split()[0])
                    elif 'page-faults' in line:
                        page_faults = int(line.strip().replace(',', '').split()[0])
                        
    cache_hitrate = (cache_references - cache_misses)/cache_references
    print(f'[server] $_misses={cache_misses}, $_references={cache_references}, hitrate={cache_hitrate}, page_faults={page_faults}')
    
    return cache_hitrate, page_faults

def get_client_counters(dir_path):
    cache_misses = 0
    cache_references = 0
    page_faults = 0
    
    for file in os.listdir(dir_path):
        if 'client' in file:
            with open(os.path.join(dir_path, file), 'r') as f:
                lines = f.readlines()
                for line in lines:
                    try:
                        if 'cache-misses' in line:
                            cache_misses = int(line.strip().replace(',', '').split()[0])
                        elif 'cache-references' in line:
                            cache_references = int(line.strip().replace(',', '').split()[0])
                        elif 'page-faults' in line:
                            page_faults = int(line.strip().replace(',', '').split()[0])
                    except:
                        print(lines)
                        raise Exception("Error in file: ", file)
            
            if cache_references == 0:
                print("cache_references is 0 in file: ", file)
                raise Exception("cache_references is 0 in file: ", os.path.join(dir_path, file))
    
    cache_hitrate = (cache_references - cache_misses)/cache_references
    print(f'[client] $_misses={cache_misses}, $_references={cache_references}, hitrate={cache_hitrate}, page_faults={page_faults}')
    
    return cache_hitrate, page_faults

if __name__ == "__main__":
    if len(sys.argv) < 2:
        rootpaths = [os.path.realpath(os.path.join(os.path.dirname(__file__), '..', 'results'))]
    else:
        rootpaths = sys.argv[1:]
        
    main(rootpaths)