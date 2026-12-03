// Phase 2 tests: Haversine, MinHeap, Graph construction and Dijkstra.
#include <algorithm>
#include <random>

#include "Geo.h"
#include "Graph.h"
#include "MinHeap.h"
#include "TestFramework.h"

using namespace sap;

// ---------------- Haversine ----------------
TEST(haversine_zero_and_symmetry) {
    Location a{11.0168, 76.9558}, b{11.0045, 76.9616};
    CHECK_NEAR(haversineKm(a, a), 0.0, 1e-9);
    CHECK_NEAR(haversineKm(a, b), haversineKm(b, a), 1e-12);
}

TEST(haversine_known_distances) {
    // London -> Paris is about 343.5 km great-circle.
    CHECK_NEAR(haversineKm({51.5074, -0.1278}, {48.8566, 2.3522}), 343.5, 1.0);
    // One degree of latitude along a meridian = R * pi / 180 = 111.195 km.
    CHECK_NEAR(haversineKm({10.0, 76.0}, {11.0, 76.0}), 111.195, 0.01);
    // Antipodal points: half the Earth's circumference.
    CHECK_NEAR(haversineKm({0.0, 0.0}, {0.0, 180.0}), kEarthRadiusKm * 3.14159265358979, 1e-6);
    // Crossing the date line is handled (179.5E -> 179.5W is ~1 degree at equator).
    CHECK_NEAR(haversineKm({0.0, 179.5}, {0.0, -179.5}), 111.195, 0.01);
}

TEST(haversine_short_city_distance) {
    // Gandhipuram -> RS Puram, Coimbatore: roughly 2.5–3.5 km apart.
    double d = haversineKm({11.0183, 76.9725}, {11.0089, 76.9497});
    CHECK(d > 2.0 && d < 3.5);
}

TEST(travel_time) {
    CHECK_NEAR(travelMinutes(25.0, 25.0), 60.0, 1e-9);
    CHECK_NEAR(travelMinutes(0.0, 30.0), 0.0, 1e-9);
    CHECK_THROWS(travelMinutes(10.0, 0.0));
    CHECK_THROWS(travelMinutes(-1.0, 30.0));
}

// ---------------- MinHeap ----------------
TEST(minheap_sorts_random_input) {
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> dist(-1000, 1000);
    MinHeap<int> h;
    std::vector<int> ref;
    for (int i = 0; i < 500; ++i) { int x = dist(rng); h.push(x); ref.push_back(x); }
    std::sort(ref.begin(), ref.end());
    for (int x : ref) CHECK_EQ(h.pop(), x);
    CHECK(h.empty());
    CHECK_THROWS(h.pop());
    CHECK_THROWS(h.top());
}

TEST(minheap_custom_comparator_max_first) {
    auto greater = [](int a, int b) { return a > b; };
    MinHeap<int, decltype(greater)> h(greater);
    for (int x : {3, 9, 1, 7}) h.push(x);
    CHECK_EQ(h.pop(), 9);
    CHECK_EQ(h.pop(), 7);
}

// ---------------- Dijkstra on a hand-made graph ----------------
//      A --1-- B --1-- C
//      |               |
//      +------10-------+      direct A-C edge is longer than A-B-C
//      D (isolated)
static Graph smallGraph() {
    Graph g;
    for (const char* n : {"A", "B", "C", "D"}) g.addNode(n, {11.0, 77.0});
    g.addEdge(0, 1, 1.0);
    g.addEdge(1, 2, 1.0);
    g.addEdge(0, 2, 10.0);
    return g;
}

TEST(dijkstra_prefers_multi_hop_path) {
    Graph g = smallGraph();
    double len = 0;
    auto path = g.shortestPath(0, 2, &len);
    CHECK_NEAR(len, 2.0, 1e-12);
    CHECK_EQ(path.size(), size_t(3));
    CHECK_EQ(path[0], 0);
    CHECK_EQ(path[1], 1);
    CHECK_EQ(path[2], 2);
}

TEST(dijkstra_unreachable_node) {
    Graph g = smallGraph();
    DijkstraResult r = g.dijkstra(0);
    CHECK(r.dist[3] == Graph::INF);
    CHECK(Graph::extractPath(r, 3).empty());
    CHECK_NEAR(r.dist[0], 0.0, 1e-12);
    CHECK_EQ(Graph::extractPath(r, 0).size(), size_t(1));  // path to itself
}

TEST(dijkstra_invalid_inputs) {
    Graph g = smallGraph();
    CHECK_THROWS(g.dijkstra(-1));
    CHECK_THROWS(g.dijkstra(99));
    CHECK_THROWS(g.addEdge(0, 1, -5.0));  // negative weights are not allowed
    CHECK_THROWS(g.addEdge(0, 42, 1.0));
    Graph empty;
    CHECK_THROWS(empty.dijkstra(0));
    CHECK(empty.isConnected());
    CHECK_EQ(empty.allPairs().size(), size_t(0));
}

TEST(duplicate_edge_keeps_minimum) {
    Graph g = smallGraph();
    g.addEdge(0, 2, 1.5);  // cheaper than A-B-C now
    double len = 0;
    auto path = g.shortestPath(0, 2, &len);
    CHECK_NEAR(len, 1.5, 1e-12);
    CHECK_EQ(path.size(), size_t(2));
    CHECK_EQ(g.edgeCount(), size_t(3));
}

// ---------------- k-nearest graph + distance matrix ----------------
static Graph randomCityGraph(int n, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> lat(10.95, 11.10), lon(76.90, 77.05);  // Coimbatore box
    Graph g;
    for (int i = 0; i < n; ++i) g.addNode("N" + std::to_string(i), {lat(rng), lon(rng)});
    return g;
}

TEST(knn_graph_is_connected_even_with_far_cluster) {
    Graph g = randomCityGraph(12, 7);
    // Add a far-away cluster (Tiruppur, ~45 km) that k-NN alone would not link.
    g.addNode("Far1", {11.1085, 77.3411});
    g.addNode("Far2", {11.1100, 77.3450});
    g.buildKNearest(1, 1.3);
    CHECK(g.isConnected());
}

TEST(knn_road_factor_and_lower_bound) {
    Graph g = randomCityGraph(15, 3);
    g.buildKNearest(3, 1.3);
    DistanceMatrix m = g.allPairs();
    for (int i = 0; i < g.nodeCount(); ++i)
        for (int j = 0; j < g.nodeCount(); ++j) {
            double straight = haversineKm(g.location(i), g.location(j));
            // A road path can never be shorter than 1.3x the straight line.
            CHECK(m.dist[i][j] + 1e-9 >= straight * 1.3);
        }
}

TEST(distance_matrix_properties) {
    Graph g = randomCityGraph(20, 11);
    g.buildKNearest(4, 1.3);
    DistanceMatrix m = g.allPairs();
    const int n = g.nodeCount();
    for (int i = 0; i < n; ++i) {
        CHECK_NEAR(m.dist[i][i], 0.0, 1e-12);
        for (int j = 0; j < n; ++j) {
            CHECK_NEAR(m.dist[i][j], m.dist[j][i], 1e-9);  // undirected => symmetric
            for (int k = 0; k < n; ++k)                     // triangle inequality
                CHECK(m.dist[i][j] <= m.dist[i][k] + m.dist[k][j] + 1e-9);
        }
    }
}

TEST(matrix_path_matches_dijkstra_length) {
    Graph g = randomCityGraph(18, 5);
    g.buildKNearest(3, 1.3);
    DistanceMatrix m = g.allPairs();
    for (int s = 0; s < g.nodeCount(); ++s)
        for (int t = 0; t < g.nodeCount(); ++t) {
            auto path = Graph::matrixPath(m, s, t);
            CHECK(!path.empty());
            CHECK_EQ(path.front(), s);
            CHECK_EQ(path.back(), t);
            // Summing edge weights along the path reproduces the matrix distance.
            double sum = 0;
            for (size_t i = 1; i < path.size(); ++i)
                for (const auto& e : g.neighbours(path[i - 1]))
                    if (e.to == path[i]) { sum += e.weight; break; }
            CHECK_NEAR(sum, m.dist[s][t], 1e-9);
        }
}

TEST(knn_invalid_parameters) {
    Graph g = randomCityGraph(5, 1);
    CHECK_THROWS(g.buildKNearest(0));
    CHECK_THROWS(g.buildKNearest(3, 0.8));
    Graph one;
    one.addNode("only", {11.0, 77.0});
    one.buildKNearest(3);  // single node: no edges, no crash
    CHECK_EQ(one.edgeCount(), size_t(0));
    CHECK_THROWS(one.addNode("bad", {123.0, 77.0}));
}

int main() { return sap_test::runAll(); }
