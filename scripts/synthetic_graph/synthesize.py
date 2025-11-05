import numpy as np
import os

def generate_synthetic_graph(num_nodes, num_edges, filename):
    # node index: 0-(numnodes-1)
    src = np.random.randint(0, num_nodes, size=num_edges)
    dst = np.random.randint(0, num_nodes, size=num_edges)
    
    with open(filename, 'w') as f:
        # first line: number of nodes and edges
        f.write(f"{num_nodes} {num_edges}\n")
        # next lines: src dst
        for s, d in zip(src, dst):
            f.write(f"{s} {d}\n")
    print(f"Synthetic graph file '{filename}' generated with {num_nodes} nodes and {num_edges} edges.")

if __name__ == '__main__':
    num_nodes = 1000000
    num_edges = 10000000
    os.makedirs('dataset/graphs', exist_ok=True)
    for index in range(1, 30 + 1):
        filename = f"dataset/graphs/synthetic_graph_{index}.txt"
        generate_synthetic_graph(num_nodes, num_edges, filename)
