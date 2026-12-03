#include "Graph.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "Geo.h"
#include "MinHeap.h"

namespace sap {

int Graph::addNode(const std::string& label, const Location& loc) {
    validateLocation(loc, "Graph node '" + label + "'");
    nodes_.push_back({label, loc});
    adj_.emplace_back();
    return nodeCount() - 1;
}

void Graph::checkNode(int u, const char* what) const {
    if (u < 0 || u >= nodeCount())
        throw std::out_of_range(std::string(what) + ": node index " + std::to_string(u) + " does not exist");
}

void Graph::addEdge(int u, int v, double w) {
    checkNode(u, "addEdge");
    checkNode(v, "addEdge");
    if (std::isnan(w) || w < 0.0) throw std::invalid_argument("Edge weight must be a non-negative number");
    if (u == v) return;  // self-loops never help a shortest path
    auto upsert = [&](int a, int b) {
        for (auto& e : adj_[a])
            if (e.to == b) {
                e.weight = std::min(e.weight, w);
                return;
            }
        adj_[a].push_back({b, w});
    };
    upsert(u, v);
    upsert(v, u);
}

std::size_t Graph::edgeCount() const {
    std::size_t twice = 0;
    for (const auto& list : adj_) twice += list.size();
    return twice / 2;
}

const std::vector<Edge>& Graph::neighbours(int u) const {
    checkNode(u, "neighbours");
    return adj_[u];
}
const std::string& Graph::label(int u) const {
    checkNode(u, "label");
    return nodes_[u].label;
}
const Location& Graph::location(int u) const {
    checkNode(u, "location");
    return nodes_[u].loc;
}

// Labels every node with a component number using an iterative DFS.
std::vector<int> Graph::componentIds(int& count) const {
    std::vector<int> comp(nodes_.size(), -1);
    count = 0;
    std::vector<int> stack;
    for (int s = 0; s < nodeCount(); ++s) {
        if (comp[s] != -1) continue;
        comp[s] = count;
        stack.push_back(s);
        while (!stack.empty()) {
            int u = stack.back();
            stack.pop_back();
            for (const auto& e : adj_[u])
                if (comp[e.to] == -1) {
                    comp[e.to] = count;
                    stack.push_back(e.to);
                }
        }
        ++count;
    }
    return comp;
}

bool Graph::isConnected() const {
    int c = 0;
    componentIds(c);
    return c <= 1;
}

void Graph::buildKNearest(int k, double roadFactor) {
    if (k < 1) throw std::invalid_argument("k must be at least 1");
    if (!(roadFactor >= 1.0)) throw std::invalid_argument("roadFactor must be >= 1.0");
    for (auto& list : adj_) list.clear();
    const int n = nodeCount();
    if (n < 2) return;

    // Step 1: connect each node to its k nearest neighbours.
    for (int u = 0; u < n; ++u) {
        std::vector<std::pair<double, int>> cand;
        cand.reserve(n - 1);
        for (int v = 0; v < n; ++v)
            if (v != u) cand.push_back({haversineKm(nodes_[u].loc, nodes_[v].loc), v});
        int take = std::min<int>(k, static_cast<int>(cand.size()));
        std::partial_sort(cand.begin(), cand.begin() + take, cand.end());
        for (int i = 0; i < take; ++i) addEdge(u, cand[i].second, cand[i].first * roadFactor);
    }

    // Step 2: join disconnected islands with the shortest bridging edge
    // between component 0 and any other component, until connected.
    int compCount = 0;
    std::vector<int> comp = componentIds(compCount);
    while (compCount > 1) {
        double best = INF;
        int bu = -1, bv = -1;
        for (int u = 0; u < n; ++u) {
            if (comp[u] != 0) continue;
            for (int v = 0; v < n; ++v) {
                if (comp[v] == 0) continue;
                double d = haversineKm(nodes_[u].loc, nodes_[v].loc);
                if (d < best) { best = d; bu = u; bv = v; }
            }
        }
        addEdge(bu, bv, best * roadFactor);
        comp = componentIds(compCount);
    }
}

// ---------------------------------------------------------------------------
// Dijkstra's algorithm (lazy-deletion variant with a binary heap).
//
//   dist[source] = 0, all others = INF; push (0, source).
//   Repeatedly pop the node u with the smallest tentative distance.
//   If the popped distance is stale (> dist[u]) skip it.
//   Otherwise "relax" every edge u->v:  if dist[u] + w < dist[v], improve
//   dist[v], remember prev[v] = u and push (dist[v], v).
// Correct because all weights are non-negative: once a node is popped with
// its final distance, no later path can be shorter.
// Complexity: O((V + E) log V) time, O(V + E) space.
// ---------------------------------------------------------------------------
DijkstraResult Graph::dijkstra(int source) const {
    checkNode(source, "dijkstra");
    const int n = nodeCount();
    DijkstraResult r;
    r.source = source;
    r.dist.assign(n, INF);
    r.prev.assign(n, -1);

    using Item = std::pair<double, int>;  // (distance, node)
    auto cmp = [](const Item& a, const Item& b) { return a.first < b.first; };
    MinHeap<Item, decltype(cmp)> pq(cmp);

    r.dist[source] = 0.0;
    pq.push({0.0, source});
    while (!pq.empty()) {
        auto [d, u] = pq.pop();
        if (d > r.dist[u]) continue;  // stale entry
        for (const Edge& e : adj_[u]) {
            double nd = d + e.weight;
            if (nd < r.dist[e.to]) {
                r.dist[e.to] = nd;
                r.prev[e.to] = u;
                pq.push({nd, e.to});
            }
        }
    }
    return r;
}

std::vector<int> Graph::extractPath(const DijkstraResult& r, int target) {
    std::vector<int> path;
    if (target < 0 || target >= static_cast<int>(r.dist.size()) || r.dist[target] == INF) return path;
    for (int v = target; v != -1; v = r.prev[v]) path.push_back(v);
    std::reverse(path.begin(), path.end());
    return path;
}

std::vector<int> Graph::shortestPath(int source, int target, double* lengthKm) const {
    checkNode(target, "shortestPath");
    DijkstraResult r = dijkstra(source);
    if (lengthKm) *lengthKm = r.dist[target];
    return extractPath(r, target);
}

DistanceMatrix Graph::allPairs() const {
    const int n = nodeCount();
    DistanceMatrix m;
    m.dist.assign(n, std::vector<double>(n, INF));
    m.next.assign(n, std::vector<int>(n, -1));
    for (int s = 0; s < n; ++s) {
        DijkstraResult r = dijkstra(s);
        m.dist[s] = r.dist;
        // next[s][t] = first hop after s on the path to t: walk prev back from t.
        for (int t = 0; t < n; ++t) {
            if (t == s || r.dist[t] == INF) continue;
            int v = t;
            while (r.prev[v] != s) v = r.prev[v];
            m.next[s][t] = v;
        }
        m.next[s][s] = s;
    }
    return m;
}

std::vector<int> Graph::matrixPath(const DistanceMatrix& m, int from, int to) {
    std::vector<int> path;
    const int n = static_cast<int>(m.size());
    if (from < 0 || to < 0 || from >= n || to >= n || m.dist[from][to] == INF) return path;
    path.push_back(from);
    int cur = from;
    while (cur != to) {
        cur = m.next[cur][to];
        if (cur < 0 || static_cast<int>(path.size()) > n) return {};  // safety guard
        path.push_back(cur);
    }
    return path;
}

}  // namespace sap
