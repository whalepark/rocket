#ifndef BOOSTGL_HPP
#define BOOSTGL_HPP

#include <string>
#include <vector>
#include <memory>
#include <chrono>
#include "spdlog/spdlog.h"
#include "misc/constants.h"
#include <boost/graph/adjacency_list.hpp>
#include <boost/graph/page_rank.hpp>
#include <boost/property_map/property_map.hpp>


using namespace boost;

namespace service {
class BoostGL {
public:
    BoostGL() {
        spdlog::info("Creating BoostGL");
    }

    ~BoostGL() {
        spdlog::info("Destroying BoostGL");
        // XGBoosterFree(booster);
    }

    int pagerank(int numNodes, int numEdges, int *input, double *output) {
        spdlog::info("Running PageRank");
        std::chrono::high_resolution_clock::time_point start, mid, end;

        start = std::chrono::high_resolution_clock::now();
        mid = std::chrono::high_resolution_clock::now();
        typedef adjacency_list<vecS, vecS, directedS> DirectedGraph;
        DirectedGraph g(numNodes);
        
        for (int i = 0; i < numEdges; i++) {
            int src = input[2 * i];
            int dst = input[2 * i + 1];
            add_edge(src, dst, g);
        }
        
        double initialValue = 1.0 / numNodes; // Initial value for each node. uniform distribution
        std::vector<double> ranks(numNodes, initialValue);
        auto indexMap = get(vertex_index, g);
        typedef iterator_property_map<std::vector<double>::iterator, decltype(indexMap)> RankMap;
        RankMap rankMap(ranks.begin(), indexMap);
        
        page_rank(g, rankMap, graph::n_iterations(5)); // 100 iterations
        std::copy(ranks.begin(), ranks.end(), output);
        end = std::chrono::high_resolution_clock::now();

        fprintf(stderr, "[result/pagerank/e2e] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - start).count());
        fprintf(stderr, "[result/pagerank/inference] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(mid - start).count());
        fprintf(stderr, "[result/pagerank/copy] %ld\n", std::chrono::duration_cast<std::chrono::microseconds>(end - mid).count());
        return 0;
    }
private:
    // std::string modelName;
    // std::string modelPath;

    // BoosterHandle booster;

};

}   // namespace service

#endif // BOOSTGL_HPP