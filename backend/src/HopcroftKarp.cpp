#include "HopcroftKarp.h"

#include <limits>
#include <stdexcept>

namespace sap {

namespace {
constexpr int kInf = std::numeric_limits<int>::max();
}

HopcroftKarp::HopcroftKarp(int nLeft, int nRight) : nL_(nLeft), nR_(nRight) {
    if (nLeft < 0 || nRight < 0) throw std::invalid_argument("HopcroftKarp: sizes must be non-negative");
    adj_.assign(nL_, {});
    matchL_.assign(nL_, -1);
    matchR_.assign(nR_, -1);
    dist_.assign(nL_, kInf);
}

void HopcroftKarp::addEdge(int l, int r) {
    if (l < 0 || l >= nL_ || r < 0 || r >= nR_)
        throw std::out_of_range("HopcroftKarp::addEdge: vertex out of range");
    adj_[l].push_back(r);
}

// BFS: layer every left vertex by its distance from the set of FREE left
// vertices, moving left -> right along any edge and right -> left along the
// matched edge. Returns true if some free right vertex is reachable, i.e. an
// augmenting path exists.
bool HopcroftKarp::bfs() {
    std::vector<int> queue;
    queue.reserve(nL_);
    for (int u = 0; u < nL_; ++u) {
        if (matchL_[u] == -1) {
            dist_[u] = 0;
            queue.push_back(u);
        } else {
            dist_[u] = kInf;
        }
    }
    bool foundFree = false;
    for (std::size_t head = 0; head < queue.size(); ++head) {
        int u = queue[head];
        for (int v : adj_[u]) {
            int w = matchR_[v];  // left vertex currently matched to v
            if (w == -1) {
                foundFree = true;  // v is free: augmenting path ends here
            } else if (dist_[w] == kInf) {
                dist_[w] = dist_[u] + 1;
                queue.push_back(w);
            }
        }
    }
    return foundFree;
}

// DFS: try to extend a shortest augmenting path from left vertex u.
// Only edges into the next BFS layer are followed. On success the path is
// flipped (matched <-> unmatched) while the recursion unwinds.
bool HopcroftKarp::dfs(int u) {
    for (int v : adj_[u]) {
        int w = matchR_[v];
        if (w == -1 || (dist_[w] == dist_[u] + 1 && dfs(w))) {
            matchL_[u] = v;
            matchR_[v] = u;
            return true;
        }
    }
    dist_[u] = kInf;  // dead end: don't revisit in this phase
    return false;
}

int HopcroftKarp::maxMatching() {
    matchL_.assign(nL_, -1);
    matchR_.assign(nR_, -1);
    phases_ = 0;
    int matching = 0;
    while (bfs()) {
        ++phases_;
        for (int u = 0; u < nL_; ++u)
            if (matchL_[u] == -1 && dfs(u)) ++matching;
    }
    return matching;
}

std::vector<std::pair<int, int>> HopcroftKarp::pairs() const {
    std::vector<std::pair<int, int>> out;
    for (int u = 0; u < nL_; ++u)
        if (matchL_[u] != -1) out.push_back({u, matchL_[u]});
    return out;
}

}  // namespace sap
