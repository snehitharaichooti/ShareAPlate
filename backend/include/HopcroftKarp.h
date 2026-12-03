#pragma once
// ---------------------------------------------------------------------------
// HopcroftKarp — maximum cardinality matching in a bipartite graph.
//
// Left side  = donors  (0 .. nLeft-1)
// Right side = NGOs    (0 .. nRight-1)
// A matching is a set of edges where no vertex is used twice.
//
// Idea: repeatedly find a MAXIMAL set of vertex-disjoint SHORTEST augmenting
// paths (paths that alternate unmatched/matched edges and start and end at
// free vertices) and flip them all at once.
//   * BFS from all free left vertices builds "layers" (dist[]).
//   * DFS from each free left vertex follows only edges that go exactly one
//     layer deeper, so it only finds shortest augmenting paths.
// Each such phase increases the matching by at least one, and there are at
// most O(√V) phases, so total time is O(E · √V).
// ---------------------------------------------------------------------------
#include <utility>
#include <vector>

namespace sap {

class HopcroftKarp {
public:
    HopcroftKarp(int nLeft, int nRight);

    void addEdge(int left, int right);

    // Runs the algorithm and returns the matching size.
    int maxMatching();

    // After maxMatching(): partner of each vertex, -1 if unmatched.
    const std::vector<int>& matchOfLeft() const { return matchL_; }
    const std::vector<int>& matchOfRight() const { return matchR_; }
    std::vector<std::pair<int, int>> pairs() const;

    int phases() const { return phases_; }  // number of BFS phases used

private:
    bool bfs();
    bool dfs(int u);

    int nL_, nR_;
    std::vector<std::vector<int>> adj_;
    std::vector<int> matchL_, matchR_, dist_;
    int phases_ = 0;
};

}  // namespace sap
