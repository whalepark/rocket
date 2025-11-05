import os
import sys

def main(rawfile):
    rawfile = os.path.abspath(rawfile)
    with open(rawfile, 'r') as f:
        do_some_data_parsing()
        
    plot_figures()
    
def plot_figures():
    pass

if __name__ == '__main__':
    main(sys.argv[1])