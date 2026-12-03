#pragma once
// ---------------------------------------------------------------------------
// Graph — weighted undirected graph of locations + Dijkstra shortest paths.
//
// WHY A SPARSE GRAPH?
// We have no road-network data (that would need OpenStreetMap etc.).
// If every location were connected to every other one by a straight line,
// the shortest path would always be the direct edge and Dijkstra would be
// pointless. Instead we build a "road-like" graph:
//
//   1. Each location is connected to its k nearest neighbours
//      (a vehicle normally drives to nearby junctions, not straight across
//      the city).
//   2. Edge weight = Haversine distance × roadFactor. A circuity factor of
//      about 1.3 is commonly used to approximate urban road distance from
//      straight-line distance.
//   3. If the k-NN graph splits into separate islands, we join them with
//      the shortest possible connecting edge (repeated until connected),
//      so every pair of locations has a route.
//
// Dijkstra then finds the cheapest chain of hops between any two places,
// and allPairs() builds the distance matrix used by matching and routing.
// This is an approximation of road travel and is documented as such.
// ---------------------------------------------------------------------------
#include <limits>
#include <string>
#include <vector>

#include "Location.h"

namespace sap {

struct Edge {
    int to;
    double weight;  // km
};

struct DijkstraResult {
    int source = -1;
    std::vector<double> dist;  // dist[v] = shortest km from source (INF if unreachable)
    std::vector<int> prev;     // prev[v] = previous node on the shortest path (-1 if none)
};

struct DistanceMatrix {
    std::vector<std::vector<double>> dist;  // dist[i][j] in km
    std::vector<std::vector<int>> next;     // next[i][j] = first hop on path i->j (-1 if none)
    std::size_t size() const { return dist.size(); }
};

class Graph {
public:
    static constexpr double INF = std::numeric_limits<double>::infinity();

    // Adds a node and returns its index (0, 1, 2, ...).
    int addNode(const std::string& label, const Location& loc);
    // Undirected edge. Weight must be >= 0 (Dijkstra requirement). Duplicate
    // edges keep the smaller weight.
    void addEdge(int u, int v, double weightKm);

    // Builds edges as described above. Removes any existing edges first.
    void buildKNearest(int k, double roadFactor = 1.3);

    int nodeCount() const { return static_cast<int>(nodes_.size()); }
    std::size_t edgeCount() const;  // number of undirected edges
    const std::vector<Edge>& neighbours(int u) const;
    const std::string& label(int u) const;
    const Location& location(int u) const;

    // Single-source shortest paths. Throws std::out_of_range on bad source.
    DijkstraResult dijkstra(int source) const;

    // Rebuilds the node sequence source -> target from a Dijkstra result.
    // Returns an empty vector if target is unreachable.
    static std::vector<int> extractPath(const DijkstraResult& r, int target);

    // Convenience: shortest path between two nodes (empty if unreachable).
    std::vector<int> shortestPath(int source, int target, double* lengthKm = nullptr) const;

    // Runs Dijkstra from every node: O(V · (V+E) log V).
    DistanceMatrix allPairs() const;
    // Reconstructs a path from the `next` table of a DistanceMatrix.
    static std::vector<int> matrixPath(const DistanceMatrix& m, int from, int to);

    bool isConnected() const;

private:
    void checkNode(int u, const char* what) const;
    std::vector<int> componentIds(int& count) const;

    struct Node {
        std::string label;
        Location loc;
    };
    std::vector<Node> nodes_;
    std::vector<std::vector<Edge>> adj_;
};

}  // namespace sap
