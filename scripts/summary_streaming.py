import sys
import os
import shutil
import pandas as pd
import numpy as np


script_dir = os.path.abspath(os.path.dirname(__file__))
env_info = {}
total_num_messages = 100
num_cores = 2
num_invalid = 0

def main(rootpaths):
    num_subdir = 0
    # subdirectories = ['streaming/cpu', 'streaming/dsa', 'gaussian/cpu', 'gaussian/dsa']
    subdirectories = ['streaming/cpu', 'streaming/dsa', 'gaussian/cpu', 'gaussian/dsa', \
                      'streaming-pinned/cpu', 'streaming-pinned/dsa', 'gaussian-pinned/cpu', 'gaussian-pinned/dsa', \
                      'gaussian_service/cpu', 'gaussian_service/dsa', 'streaming-wo-disk/cpu', 'streaming-wo-disk/dsa']
    
    table = pd.DataFrame(columns=['workload',
                                  'resource',
                                  'dsa_or_cpu',
                                  'waitmode',
                                  'cache_injection',
                                  'event_or_timing',
                                  'server_$hitrate',
                                  'client_$hitrate',
                                  'server_pagefaults',
                                  'client_pagefaults',
                                  't_comm',
                                  't_consume',
                                  't_produce', 
                                  'num_reqs',
                                  'server_up_time'])
    
    for rootpath in rootpaths:
        for subdir in subdirectories:
            full_path = os.path.join(rootpath, subdir)
            workload, dsa_or_cpu = subdir.split('/')
            
            if os.path.exists(full_path):
                for dir in os.listdir(full_path):
                    path = os.path.join(full_path, dir)
                    # print(path)
                    if os.path.isdir(path):
                        num_subdir += 1
                        env_info = get_header(path)
                        row_header = [workload,
                                      get_resource(env_info),
                                      dsa_or_cpu,
                                      env_info.get('DSA_WAIT_METHOD', 'unknown'),
                                      env_info.get('DSA_CACHE_INJECTION', 'unknown'),
                                      env_info.get('PERF', 'unknown')]
                        # print(row_header)
                        row_values = parse(path, env_info)
                        if len(row_values) == 0:
                            continue

                        table.loc[len(table)] = row_header + row_values                       
                
            else:
                print(f'Directory {full_path} does not exist.')
            
    print(f"\nTotal number of subdirectories: {num_subdir}, output file: {os.path.join(script_dir, '../tmp/summary.csv')}\n")
    print(f'Number of invalid directories: {num_invalid}')
    table = processing_duplicates(table)
    table.to_csv(os.path.join(script_dir, '../tmp/summary.csv'), index=False)
    
def get_header(dir_path):
    dir_path = os.path.abspath(dir_path)
    env_info = {}
    with open(os.path.join(dir_path, 'env.log'), 'r') as f:
        lines = f.readlines()
        for line in lines:
            if '=' in line:
                try:
                    key, value = line.strip().split('=')
                    env_info[key] = value
                    # print(line.strip())
                except:
                    # print(line.strip(), '(ignored)') # Ignore lines that don't have '=' or more than 1 '='
                    pass
    return env_info

def get_resource(env_info):
    if env_info['CPU_BIND'] == 'off':
        return 'unlimited'
    elif env_info['CPU_BIND'] == 'on':
        if int(env_info['NUM_CLIENTS']) > num_cores:
            return 'oversubscribed'
        else:
            return 'matched'
        
def processing_duplicates(table):
    grouped = table.groupby(['workload', 'resource', 'dsa_or_cpu', 'waitmode', 'cache_injection', 'event_or_timing'])
    mean_df = grouped.mean().reset_index()
    
    mean_df = mean_df.drop('event_or_timing', axis=1)
    
    mean_df = mean_df.groupby(['workload', 'resource', 'dsa_or_cpu', 'waitmode', 'cache_injection']).agg('first').reset_index()
    print(mean_df)
    
    return mean_df
    

def parse(dir_path, env_info):
    global num_invalid
    dir_path = os.path.abspath(dir_path)
    
    if env_info['IPC'] == 'grpc':
        shutil.rmtree(dir_path)
        return

    if env_info.get('ERROR_SPECIFIC', None) != None:
        print(f'[{dir_path}] ERROR_SPECIFIC={env_info["ERROR_SPECIFIC"]}')
        return []

    try:
        if env_info['PERF'] == 'off':
            consume, comm, produce, num_clients, num_reqs, up_time = get_t(dir_path)
        else:
            server_hitrate, server_pagefaults = get_server_counters(dir_path)
            client_hitrate, client_pagefaults = get_client_counters(dir_path)
            # _, _, _, num_clients = get_t(dir_path)  # Assuming these are still relevant
            if server_hitrate < 0 or client_hitrate < 0:
                print(f'[{dir_path}] server_hitrate={server_hitrate}, server_pagefaults={server_pagefaults}, \n \
                    client_hitrate={client_hitrate}, client_pagefaults={client_pagefaults}')
                print(f'path={os.path.join(dir_path, "server.log")}, env_info={env_info}')
                print(f'path={os.path.join(dir_path, "clientn.log")}, env_info={env_info}')
                # with open(os.path.join(dir_path, 'server.log'), 'r') as f:
                #     print(f.read())
                input()
                raise Exception("Negative hitrate")
    except Exception as e:
        # marking this directory as a failure
        num_invalid += 1
        print(f'[{dir_path}] ERROR={e}')
        with open(os.path.join(dir_path, 'env.log'), 'a') as f:
            f.write(f'ERROR_SPECIFIC={e}\n')

    # # Identify workload and resource type from the path
    # workload = 'gaussian' if 'gaussian' in dir_path else 'streaming'
    # resource_type = 'unlimited' if env_info['CPU_BIND'] == 'off' else 'oversubscribed' if num_clients > num_cores else 'matched'
    # wait_mode = env_info.get('DSA_WAIT_METHOD', 'unknown')  # Default if not found
    # cache_injection = env_info.get('DSA_CACHE_INJECTION', 'unknown')  # Default if not found

    # Prepare data row
    row = [
        server_hitrate if 'server_hitrate' in locals() else np.nan,
        client_hitrate if 'client_hitrate' in locals() else np.nan,
        server_pagefaults if 'server_pagefaults' in locals() else np.nan,
        client_pagefaults if 'client_pagefaults' in locals() else np.nan,
        comm if 'comm' in locals() else np.nan,
        consume if 'consume' in locals() else np.nan,
        produce if 'produce' in locals() else np.nan,
        num_reqs if 'num_reqs' in locals() else np.nan,
        up_time if 'up_time' in locals() else np.nan
    ]

    return row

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
            # [results/shmem/server/up_time(msec)] 79114
            # [results/shmem/server/numrequests] 200
            up_time = get_service_up_time(os.path.join(dir_path, file))
            num_reqs = get_service_num_requests(os.path.join(dir_path, file))
            
    sum_total_exec_time = sum(total_exec_times)
    sum_service_time_client = sum(service_time_clients)

    consume = sum_total_exec_time - sum_service_time_client
    comm = sum_service_time_client - service_time_server
    produce = service_time_server
    
    # print(f'[{dir_path}] consume={consume}, comm={comm}, produce={produce}, num_clients={num_clients}')
    # print(service_time_server)
    # print(service_time_clients)
    # print(total_exec_times)
    # input()

    return consume, comm, produce, num_clients, num_reqs, up_time
    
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


# [results/shmem/server/up_time(msec)] 79114
# [results/shmem/server/numrequests] 200
def get_service_up_time(file):
    with open(file, 'r') as f:
        lines = f.readlines()
        for line in lines:
            if 'up_time' in line:
                return int(line.strip().split()[1])
            
    return np.nan
    # raise Exception("up_time not found in file: ", file)

def get_service_num_requests(file):
    with open(file, 'r') as f:
        lines = f.readlines()
        for line in lines:
            if 'numrequests' in line:
                return int(line.strip().split()[1])
            
    raise Exception("numrequests not found in file: ", file)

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
    # print(f'[server] $_misses={cache_misses}, $_references={cache_references}, hitrate={cache_hitrate}, page_faults={page_faults}')
    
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
                raise Exception(f"cache_references is 0 in file: {os.path.join(dir_path, file)}, env: {os.path.join(dir_path, 'env.log')}")
    
    cache_hitrate = (cache_references - cache_misses)/cache_references
    # print(f'[client] $_misses={cache_misses}, $_references={cache_references}, hitrate={cache_hitrate}, page_faults={page_faults}')
    
    return cache_hitrate, page_faults



if __name__ == "__main__":
    if len(sys.argv) < 2:
        rootpaths = [os.path.realpath(os.path.join(os.path.dirname(__file__), '..', 'results'))]
    else:
        rootpaths = sys.argv[1:]
        
    main(rootpaths)