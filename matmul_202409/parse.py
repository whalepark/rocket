import os
import sys
import re
from statistics import mean

    
def main():
    current_script_dir = os.path.dirname(os.path.realpath(__file__))
    # subdirs = ['async', 'sync']
    subdirs = ['async']
    for subdir in subdirs:
        subdir_path = os.path.join(current_script_dir, subdir)
        for file in os.listdir(subdir_path):
            pattern = r'numclients=(\d+)_matsize=(\d+)'
            match = re.search(pattern, file)
            
            if match:
                numclients = int(match.group(1))
                size = int(match.group(2))
                
                chunks = get_chunks(os.path.join(subdir_path, file))
                for chunk in chunks:
                    mat_size, device, cpu_bind, cache_inject = get_chunk_header(chunk)
                    server_instructions, server_cycles, server_cache_misses, server_cache_refs = get_server_stats(chunk)
                    clients_stats = get_clients_stats(chunk)
                    
                    # summary_chunk_pretty(numclients, mat_size, device, cpu_bind, cache_inject, server_instructions, server_cycles, server_cache_misses, server_cache_refs, clients_stats)
                    summary_chunk_csv(subdir, numclients, mat_size, device, cache_inject, cpu_bind, server_instructions, server_cycles, server_cache_misses, server_cache_refs, clients_stats)
                    
                
def get_chunks(file):
    pattern = r'>> PARAM.*?>> END'
    text = None
    with open(file, 'r') as f:
        text = f.read()
    chunks = re.findall(pattern, text, re.DOTALL)
    return chunks

def get_chunk_header(chunk):
    pattern = r"SIZE=(\d+)\n.*?IPC_DSA=(\w+)\nCPU_BIND=(\w+)\n.*?DSA_CACHE_INJECTION=(\w+)"
    header_match = re.search(pattern, chunk, re.DOTALL)
    if header_match:
        mat_size = int(header_match.group(1))
        device = 'dsa' if header_match.group(2) == 'on' else 'cpu'
        cpu_bind = header_match.group(3)
        cache_inject = header_match.group(4)
        return mat_size, device, cpu_bind, cache_inject
    else:
        print("Chunk:")
        print(chunk[:500])
        raise Exception("Header not found")

def get_server_stats(chunk):
    server_perf_pattern = re.compile(
        r"RESULT\s+SERVER.*?\n.*?"
        r"(\d{1,3}(?:,\d{3})*)\s+instructions.*?\n.*?"
        r"(\d{1,3}(?:,\d{3})*)\s+cycles.*?\n.*?"
        r"(\d{1,3}(?:,\d{3})*)\s+cache-misses.*?\n.*?"
        r"(\d{1,3}(?:,\d{3})*)\s+cache-references",
        re.DOTALL
    )

    server_perf_match = server_perf_pattern.search(chunk)

    if server_perf_match:
        server_instructions = int(server_perf_match.group(1).replace(',', ''))
        server_cycles = int(server_perf_match.group(2).replace(',', ''))
        server_cache_misses = int(server_perf_match.group(3).replace(',', ''))
        server_cache_refs = int(server_perf_match.group(4).replace(',', ''))
    
        return server_instructions, server_cycles, server_cache_misses, server_cache_refs
    
    else:
        print("Chunk:")
        print(chunk)
        raise Exception("Server stats not found")

def get_clients_stats(chunk):
    # Define the regex pattern to capture client performance stats
    client_perf_pattern = re.compile(
        r"RESULT\s+CLIENT=(\d+).*?\n\s*(\d{1,3}(?:,\d{3})*)\s+instructions.*?\n\s*(\d{1,3}(?:,\d{3})*)\s+cycles.*?\n\s*(\d{1,3}(?:,\d{3})*)\s+cache-misses.*?\n\s*(\d{1,3}(?:,\d{3})*)\s+cache-references",
        re.DOTALL
    )
    
    # 추가: 클라이언트 total_time과 handling_time 패턴
    client_time_pattern = re.compile(
        r"total_time=(\d+)\s+microseconds.*?\n\[results/handling_time/matmul/shmem\]\s+(\d+)", 
        re.DOTALL
    )

    # Find all matching groups for client performance
    client_perf_matches = client_perf_pattern.findall(chunk)

    # Find matching groups for time
    client_time_matches = client_time_pattern.findall(chunk)

    clients_stats = []
    for i, client_perf_match in enumerate(client_perf_matches):
        client_id = int(client_perf_match[0])
        client_instructions = int(client_perf_match[1].replace(',', ''))
        client_cycles = int(client_perf_match[2].replace(',', ''))
        client_cache_misses = int(client_perf_match[3].replace(',', ''))
        client_cache_references = int(client_perf_match[4].replace(',', ''))

        # 추가: total_time 및 average handling time 파싱
        if i < len(client_time_matches):
            total_time = int(client_time_matches[i][0])  # total_time in microseconds
            handling_time = int(client_time_matches[i][1])  # average handling time
        else:
            total_time = handling_time = None  # 일치하는 것이 없을 경우 None

        clients_stats.append((
            client_id, client_instructions, client_cycles, 
            client_cache_misses, client_cache_references, 
            total_time, handling_time
        ))

    if len(clients_stats) == 0:
        print("Chunk:")
        print(chunk)
        raise Exception("Clients stats not found")
    
    return clients_stats
    
def summary_chunk_csv(mode, numclients, mat_size, device, cache_inject, cpu_bind,  
                      server_cache_misses, server_cache_refs, server_instructions, server_cycles, clients_stats):
    # Define the correct header based on the image with total and average handling time between bytes/sec and server misses
    header = [
        "mode", "nclients", "size", "device", "$ injection", "cpu_bind", 
        "LLC miss rate", "IPC", "average_latency", "bytes/sec",
        "total_time", "average_request_handling_time",  # Inserted here
        "$ misses (server)", "$ access (server)", "instructions (server)", "cycles (server)"
    ]
    
    # Add client-specific columns to the header
    for i in range(1, len(clients_stats) + 1):
        header += [f"client{i}_$ misses", f"client{i}_$ access", f"client{i}_instructions", f"client{i}_cycles"]
    
    # Print the header (CSV format)
    print(",".join(header))
    
    # Calculate total and average handling times for clients
    total_time = mean([float(client[5]) for client in clients_stats])  # client[5]는 total_time
    average_handling_time = mean([float(client[6]) for client in clients_stats]) / len(clients_stats) if clients_stats else 0  # client[6]는 handling_time

    
    # Prepare the values for the corresponding header columns
    values = [
        mode, str(numclients), str(mat_size), device, cache_inject, cpu_bind,
        'NA', 'NA', 'NA', 'NA',
        str(total_time), str(average_handling_time),  # Inserted here
        str(server_cache_misses), str(server_cache_refs), str(server_instructions), str(server_cycles)
    ]
    
    # Add client-specific performance stats to the values
    for client_id, client_instructions, client_cycles, client_cache_misses, client_cache_refs in clients_stats:
        values += [str(client_cache_misses), str(client_cache_refs), str(client_instructions), str(client_cycles)]
    
    # Print the row values (CSV format)
    print(",".join(values))

    
def summary_chunk_pretty(numclients, mat_size, device, cpu_bind, cache_inject, server_instructions, server_cycles, server_cache_misses, server_cache_refs, clients_stats):
    # Define column widths for better alignment
    headers = ['NumClients', 'MatSize', 'Device', 'CPU Bind', 'Cache Inject', 'Server Inst.', 'Server Cycles', 'Server Misses', 'Server Refs']
    widths = [12, 10, 10, 10, 15, 18, 18, 18, 18]  # Adjusted widths for better alignment

    # Print the headers with the adjusted widths
    header_row = ''.join(f"{header:<{width}}" for header, width in zip(headers, widths))
    print(header_row)

    # Print the server stats with the same adjusted widths
    server_row = f"{numclients:<{widths[0]}}{mat_size:<{widths[1]}}{device:<{widths[2]}}{cpu_bind:<{widths[3]}}{cache_inject:<{widths[4]}}{server_instructions:<{widths[5]}}{server_cycles:<{widths[6]}}{server_cache_misses:<{widths[7]}}{server_cache_refs:<{widths[8]}}"
    print(server_row)

    # Print a separator to indicate client stats
    print("-" * sum(widths))

    # Print the client performance metrics aligned correctly under the server's performance metrics
    client_header = f"{'Client':<12}{'Instructions':<{widths[5]}}{'Cycles':<{widths[6]}}{'Cache Misses':<{widths[7]}}{'Cache Refs':<{widths[8]}}"
    print(client_header)

    for i, (client_id, client_instructions, client_cycles, client_cache_misses, client_cache_refs) in enumerate(clients_stats, start=1):
        client_row = f"Client {client_id:<6}{client_instructions:<{widths[5]}}{client_cycles:<{widths[6]}}{client_cache_misses:<{widths[7]}}{client_cache_refs:<{widths[8]}}"
        print(client_row)
        

if __name__ == "__main__":
    main()