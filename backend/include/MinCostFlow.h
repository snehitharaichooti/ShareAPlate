#pragma once
// ---------------------------------------------------------------------------
// MinCostFlow — successive shortest paths, using SPFA to find each path.
//
// A flow network has directed edges with a CAPACITY (max units) and a COST
// per unit. Goal: send as much flow as possible (up to `maxFlow`) from
// source s to sink t with the smallest total cost.
//
// Residual graph: every edge u->v (cap c, cost w) gets a reverse edge
// v->u (cap 0, cost -w). Pushing f units on u->v reduces its capacity by f
// and adds f to the reverse edge, so a later path may "undo" the decision.
//
// Algorithm:
//   repeat
//     find the cheapest s->t path in the residual graph   (SPFA)
//     if none exists or flow == maxFlow: stop
//     push bottleneck = min residual capacity along the path
//
// WHY SPFA (and not Dijkstra)? Reverse edges have NEGATIVE costs, and our
// own model also uses negative costs (urgency bonus). Dijkstra is wrong
// with negative edges; SPFA (queue-based Bellman-Ford) handles them as long
// as there is no negative cycle, which successive shortest paths guarantees
// when started from a network without negative cycles (ours is a DAG).
//
// SPFA: put s in a queue; pop u; relax each residual edge u->v; if v's
// distance improved and v is not in the queue, push it. Average case is
// close to O(E), worst case O(V·E).
// Total: O(A · V · E) where A = number of augmentations.
// ---------------------------------------------------------------------------
#include <vector>

namespace sap {

class MinCostFlow {
public:
    struct Result {
        long long flow = 0;
        double cost = 0;
        int augmentations = 0;
    };

    explicit MinCostFlow(int nodes);

    // Returns an edge id usable with flowOn(). Capacity must be >= 0.
    int addEdge(int from, int to, long long capacity, double cost);

    // Sends up to maxFlow units from s to t at minimum cost.
    Result run(int s, int t, long long maxFlow);

    long long flowOn(int edgeId) const;   // units sent along an added edge
    int nodeCount() const { return static_cast<int>(graph_.size()); }

private:
    struct E {
        int to;
        int rev;          // index of reverse edge in graph_[to]
        long long cap;    // remaining residual capacity
        double cost;
        long long original;
    };
    std::vector<std::vector<E>> graph_;
    std::vector<std::pair<int, int>> edgeRef_;  // edge id -> (node, index)
};

}  // namespace sap
