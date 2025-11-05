import os
import sys
import re
import pandas as pd

test_cases = {
    0: 'no_pf_prevention',
    1: 'marking_dirty',
    2: 'pinning_pages',
    3: 'to_the_same_buf',
    4: 'including_pinning_time',
    5: 'including_pinning_time_and_matmul',
    7: 'w/ matmul'
}

elapsed_time_usec = {}
maj_pagefaults = {}
min_pagefaults = {}
# result[test_case][datasize](on, off)

def main(argv):
    nowCollecting: bool = False
    valuePattern = r'numPages=(\d+), major=(\d+), minor=(\d+), first=(\d+), mean=(\d+), stdev=(\d+), value=(\d+)'
    paramPattern = r'>> PARAM  test=(\d+) num_page=(\d+) dto=(\w+)'
    
    filepath = os.path.realpath(argv[0])
    with open(filepath) as f:
        testcase: str = ''
        datasize: int = 0
        dto: bool = False
        for line in f:
            if line.startswith('>> PARAM'):
                testcase, datasize, dto = convert_params(re.match(paramPattern, line).groups())
                if testcase not in elapsed_time_usec:
                    elapsed_time_usec[testcase] = {}
                    maj_pagefaults[testcase] = {}
                    min_pagefaults[testcase] = {}

            elif line.startswith('>> START'):
                nowCollecting = True
            elif line.startswith('>> END'):
                nowCollecting = False
            elif nowCollecting:
                match = re.match(valuePattern, line)
                if match:
                    numPages = match.group(1)
                    major = match.group(2)
                    minor = match.group(3)
                    first = match.group(4)
                    mean = match.group(5)
                    stdev = match.group(6)
                    value = match.group(7)
                    
                    if datasize not in elapsed_time_usec[testcase]:
                        elapsed_time_usec[testcase][datasize] = [0, 0]
                        maj_pagefaults[testcase][datasize] = [0, 0]
                        min_pagefaults[testcase][datasize] = [0, 0]
                        
                    index = 0 if dto == 'dsa+dto' else 1
                    elapsed_time_usec[testcase][datasize][index] = mean
                    maj_pagefaults[testcase][datasize][index] = major
                    min_pagefaults[testcase][datasize][index] = minor
                    
                    # df_time = pd.DataFrame(data, index = )
                    # df_maj_pf = pd.DataFrame(data, index = )
                    # df_min_pf = pd.DataFrame(data, index = )
                    
    print_dataframes()
                    
                    
def print_dataframes():
    for k, v in test_cases.items():
        print(f'{v} elapsed_time_usec')
        # test_cases[v] = k
        # print(elapsed_time_usec)
        # exit(1)
        print(pd.DataFrame(elapsed_time_usec[v], index=['dsa+dto', 'cpu+libc']).to_csv())
        print(f'{v} maj_pagefaults')
        print(pd.DataFrame(maj_pagefaults[v], index=['dsa+dto', 'cpu+libc']).to_csv())
        print(f'{v} min_pagefaults')
        print(pd.DataFrame(min_pagefaults[v], index=['dsa+dto', 'cpu+libc']).to_csv())
        print()
        
def convert_params(params):
    testcase = test_cases[int(params[0])]
    datasize = 0
    dto = params[2]
    
    bytesize = int(params[1]) * 4 * 1024
    if bytesize >= 1024 * 1024:
        datasize = str(bytesize / 1024 / 1024) + 'M'
    elif bytesize >= 1024:
        datasize = str(bytesize / 1024) + 'K'
        
    if dto == 'on':
        dto = 'dsa+dto'
    elif dto == 'off':
        dto = 'cpu+libc'
    else:
        raise Exception(f'dto={dto}')
    return testcase, datasize, dto
    
if __name__ == "__main__":
    main(sys.argv[1:])