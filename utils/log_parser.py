import os
import sys
import re
import pandas as pd
import matplotlib.pyplot as plt


# results[nodebind/interleaving][shmem/grpc][echo/nop][elem_num:{duration,memcpy/memmove,memset}][size](dto={on,off})

results = {}
filename = ''

def main(argv):
    nowCollecting: bool = False
    valuePattern = r'\[(.*?)\]\s+(.*)'
    paramPattern = r'>> PARAM  nodebind=(\w+) op=(\w+) ipc=(\w+) size=(\d+) breakdown=(\w+)'
    
    sum_time = 0
    num_calls = 0
    sum_memcpymove = 0
    sum_memset = 0
    
    numacfg = ''
    op = ''
    ipc = ''
    size = ''
    dto = ''
    
    global filepath, results
    filepath = os.path.realpath(argv[0])
    with open(filepath) as f:
        for line in f:
            if line.startswith('>> PARAM'):
                numacfg, op, ipc, size, dto = convert_params(re.match(paramPattern, line).groups())
                # print(f'numacfg={numacfg}, op={op}, ipc={ipc}, size={size}, dto={dto}')
            elif line.startswith('>> START'):
                nowCollecting = True
                sum_time = 0
                num_calls = 0
                sum_memcpymove = 0
                sum_memset = 0
            elif line.startswith('>> END'):
                nowCollecting = False
                # print(f'sum_time={sum_time}, num_calls={num_calls}, sum_memcpymove={sum_memcpymove}, sum_memset={sum_memset}')
                
                mean_time = sum_time / num_calls
                mean_memcpymove = sum_memcpymove / num_calls
                mean_memset = sum_memset / num_calls
                mean_other = mean_time - mean_memcpymove - mean_memset
                
                # print(f'mean_time={mean_time}, mean_memcpymove={mean_memcpymove}, mean_memset={mean_memset}, mean_other={mean_other}')
                
                if numacfg not in results:
                    results[numacfg] = {}
                if ipc not in results[numacfg]:
                    results[numacfg][ipc] = {}
                if op not in results[numacfg][ipc]:
                    results[numacfg][ipc][op] = {}
                if size not in results[numacfg][ipc][op]:
                    results[numacfg][ipc][op][size] = {}
                if dto not in results[numacfg][ipc][op][size]:
                    results[numacfg][ipc][op][size][dto] = []
                results[numacfg][ipc][op][size][dto] = [mean_memcpymove, mean_memset, mean_other]
                                
            elif nowCollecting:
                match = re.match(valuePattern, line)
                if match:
                    header, contents = match.groups()
                    key_value_list = contents.split()
                    keys = header.split('/')
                    
                    if keys[0] != 'results':
                        continue
                    
                    if is_client(keys) and is_time(keys):
                        sum_time += get_time(contents)
                        num_calls += 1
                    elif is_memcpymove(keys):
                        sum_memcpymove += get_memcpymove(contents)
                    elif is_memset(keys):
                        sum_memset += get_memset(contents)
                    

                #     numPages = match.group(1)
                #     major = match.group(2)
                #     minor = match.group(3)
                #     first = match.group(4)
                #     mean = match.group(5)
                #     stdev = match.group(6)
                #     value = match.group(7)
                    
                #     if datasize not in elapsed_time_usec[testcase]:
                #         elapsed_time_usec[testcase][datasize] = [0, 0]
                #         maj_pagefaults[testcase][datasize] = [0, 0]
                #         min_pagefaults[testcase][datasize] = [0, 0]
                        
                #     print(f'dto={dto}')
                #     index = 0 if dto == 'dsa+dto' else 1
                #     elapsed_time_usec[testcase][datasize][index] = mean
                #     maj_pagefaults[testcase][datasize][index] = major
                #     min_pagefaults[testcase][datasize][index] = minor
                    
                    # df_time = pd.DataFrame(data, index = )
                    # df_maj_pf = pd.DataFrame(data, index = )
                    # df_min_pf = pd.DataFrame(data, index = )
                    
    print_dataframes()
                    
                    
def print_dataframes():
    isCreation = True
    for numacfg, v1 in results.items():
        for ipc, v2 in v1.items():
            for op, v3 in v2.items():
                indices_array = [
                    ['1M', '1M', '1M', '1M', '1M', '1M', '2M', '2M', '2M', '2M', '2M', '2M', '4M', '4M', '4M', '4M', '4M', '4M'],
                    ['dsa+dto', 'dsa+dto', 'dsa+dto', 'cpu+libc', 'cpu+libc', 'cpu+libc', 'dsa+dto', 'dsa+dto', 'dsa+dto', 'cpu+libc', 'cpu+libc', 'cpu+libc', 'dsa+dto', 'dsa+dto', 'dsa+dto', 'cpu+libc', 'cpu+libc', 'cpu+libc'],
                    ['mem{cpy,move}', 'memset', 'other', 'mem{cpy,move}', 'memset', 'other', 'mem{cpy,move}', 'memset', 'other', 'mem{cpy,move}', 'memset', 'other', 'mem{cpy,move}', 'memset', 'other', 'mem{cpy,move}', 'memset', 'other']
                ]
                indices = pd.MultiIndex.from_arrays(indices_array, names=['size', 'dto', 'memop'])
                values = [
                    results[numacfg][ipc][op]['1M']['dsa+dto'][0],
                    results[numacfg][ipc][op]['1M']['dsa+dto'][1],
                    results[numacfg][ipc][op]['1M']['dsa+dto'][2],
                    results[numacfg][ipc][op]['1M']['cpu+libc'][0],
                    results[numacfg][ipc][op]['1M']['cpu+libc'][1],
                    results[numacfg][ipc][op]['1M']['cpu+libc'][2],
                    results[numacfg][ipc][op]['2M']['dsa+dto'][0],
                    results[numacfg][ipc][op]['2M']['dsa+dto'][1],
                    results[numacfg][ipc][op]['2M']['dsa+dto'][2],
                    results[numacfg][ipc][op]['2M']['cpu+libc'][0],
                    results[numacfg][ipc][op]['2M']['cpu+libc'][1],
                    results[numacfg][ipc][op]['2M']['cpu+libc'][2],
                    results[numacfg][ipc][op]['4M']['dsa+dto'][0],
                    results[numacfg][ipc][op]['4M']['dsa+dto'][1],
                    results[numacfg][ipc][op]['4M']['dsa+dto'][2],
                    results[numacfg][ipc][op]['4M']['cpu+libc'][0],
                    results[numacfg][ipc][op]['4M']['cpu+libc'][1],
                    results[numacfg][ipc][op]['4M']['cpu+libc'][2]
                ]
                df = pd.DataFrame({'Value': values}, index = indices)
                # df['Percentage'] = df.groupby(['size', 'dto'])['Value'].apply(lambda x: 100 * x / x.sum())

                print(f'numacfg={numacfg}, ipc={ipc}, op={op}')
                # print(df)
                df_unstacked = df.unstack('memop')
                print(df_unstacked)
                print('')
                
                dirname = os.path.dirname(filepath)
                basename = os.path.basename(filepath).split('.')[0]
                if isCreation:
                    flag = 'w'
                    isCreation = False
                else:
                    flag = 'a'
                with open(f'{dirname}/{basename}.csv', flag) as f:
                    f.write(f'numacfg={numacfg}, ipc={ipc}, op={op}\n')
                    f.write(df_unstacked.to_csv())
                    f.write('\n')
                
                # fig, ax = plt.subplots(figsize=(10, 6))

                # sizes = df.index.get_level_values('size').unique()
                # for i, size in enumerate(sizes):
                #     subset = df.xs(size, level='size')
                #     subset_index = range(len(subset.index.get_level_values('dto').unique()))
                #     for j, (label, row) in enumerate(subset.groupby('dto')):
                #         ax.bar([x + i * 0.2 for x in subset_index], row['Value'], label=f'{size} {label}', width=0.2)

                # ax.set_xticks(range(len(subset.index.get_level_values('dto').unique())))
                # ax.set_xticklabels(subset.index.get_level_values('dto').unique())

                # ax.legend()
                # plt.show()

def is_client(keys):
    return keys[3] == 'client'

def is_time(keys):
    return keys[1] == 'time'

def is_memcpymove(keys):
    return keys[1] == 'memop' and (keys[2] == 'memcpy' or keys[2] == 'memmove')

def is_memset(keys):
    return keys[1] == 'memop' and keys[2] == 'memset'

def get_time(contents):
    return float(contents.split()[0].split('=')[1])

def get_memcpymove(contents):
    return float(contents.split()[1].split('=')[1])

def get_memset(contents):
    return float(contents.split()[1].split('=')[1])
        
def convert_params(params):
    numacfg = 'bind' if params[0] == 'true' else 'interleave'
    op = params[1]
    ipc = params[2]
    size = str(params[3]) + 'M'
    dto = 'dsa+dto' if 'dto' in params[4] else 'cpu+libc'
    
    return numacfg, op, ipc, size, dto
    
if __name__ == "__main__":
    main(sys.argv[1:])