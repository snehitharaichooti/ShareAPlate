#include "MinCostFlow.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace sap {

namespace {
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kEps = 1e-9;  // tolerance for floating-point cost comparisons
}  // namespace

MinCostFlow::MinCostFlow(int nodes) {
    if (nodes < 0) throw std::invalid_argument("MinCostFlow: node count must be non-negative");
    graph_.assign(nodes, {});
}

int MinCostFlow::addEdge(int from, int to, long long capacity, double cost) {
    const int n = nodeCount();
    if (from < 0 || from >= n || to < 0 || to >= n) throw std::out_of_range("MinCostFlow::addEdge: bad node");
    if (capacity < 0) throw std::invalid_argument("MinCostFlow::addEdge: capacity must be >= 0");
    if (!std::isfinite(cost)) throw std::invalid_argument("MinCostFlow::addEdge: cost must be finite");
    // Forward edge, then its reverse with 0 capacity and negated cost.
    graph_[from].push_back({to, static_cast<int>(graph_[to].size()) + (from == to ? 1 : 0), capacity, cost, capacity});
    graph_[to].push_back({from, static_cast<int>(graph_[from].size()) - 1, 0, -cost, 0});
    edgeRef_.push_back({from, static_cast<int>(graph_[from].size()) - 1});
    return static_cast<int>(edgeRef_.size()) - 1;
}

long long MinCostFlow::flowOn(int edgeId) const {
    if (edgeId < 0 || edgeId >= static_cast<int>(edgeRef_.size())) throw std::out_of_range("flowOn: bad edge id");
    const E& e = graph_[edgeRef_[edgeId].first][edgeRef_[edgeId].second];
    return e.original - e.cap;
}

MinCostFlow::Result MinCostFlow::run(int s, int t, long long maxFlow) {
    const int n = nodeCount();
    if (s < 0 || s >= n || t < 0 || t >= n) throw std::out_of_range("MinCostFlow::run: bad source/sink");
    if (s == t) throw std::invalid_argument("MinCostFlow::run: source and sink must differ");
    Result res;

    std::vector<double> dist(n);
    std::vector<int> prevNode(n), prevEdge(n), relaxCount(n);
    std::vector<char> inQueue(n);
    std::vector<int> queue;  // circular buffer would also work; vector + head index is simplest

    while (res.flow < maxFlow) {
        // ---------------- SPFA: cheapest s->t path in the residual graph ----
        std::fill(dist.begin(), dist.end(), kInf);
        std::fill(prevNode.begin(), prevNode.end(), -1);
        std::fill(inQueue.begin(), inQueue.end(), 0);
        std::fill(relaxCount.begin(), relaxCount.end(), 0);
        queue.clear();
        dist[s] = 0;
        queue.push_back(s);
        inQueue[s] = 1;
        for (std::size_t head = 0; head < queue.size(); ++head) {
            int u = queue[head];
            inQueue[u] = 0;
            for (int i = 0; i < static_cast<int>(graph_[u].size()); ++i) {
                const E& e = graph_[u][i];
                if (e.cap <= 0) continue;
                double nd = dist[u] + e.cost;
                if (nd < dist[e.to] - kEps) {
                    dist[e.to] = nd;
                    prevNode[e.to] = u;
                    prevEdge[e.to] = i;
                    if (!inQueue[e.to]) {
                        // A node relaxed more than n times means a negative cycle.
                        if (++relaxCount[e.to] > n)
                            throw std::runtime_error("MinCostFlow: negative-cost cycle detected");
                        inQueue[e.to] = 1;
                        queue.push_back(e.to);
                    }
                }
            }
        }
        if (dist[t] == kInf) break;  // no more augmenting paths

        // ---------------- Augment along the path ---------------------------
        long long push = maxFlow - res.flow;
        for (int v = t; v != s; v = prevNode[v]) push = std::min(push, graph_[prevNode[v]][prevEdge[v]].cap);
        for (int v = t; v != s; v = prevNode[v]) {
            E& e = graph_[prevNode[v]][prevEdge[v]];
            e.cap -= push;
            graph_[v][e.rev].cap += push;
        }
        res.flow += push;
        res.cost += push * dist[t];
        ++res.augmentations;
    }
    return res;
}

}  // namespace sap
