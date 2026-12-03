// Phase 5 tests: nearest neighbour, 2-opt, pickup-and-delivery planning.
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>

#include "RoutePlanner.h"
#include "TestFramework.h"

using namespace sap;

static const Minutes START = parseIsoMinutes("2026-11-03T18:00");

// Complete graph so the distance matrix equals edge weights (easy to reason about).
struct World {
    Graph g;
    DistanceMatrix m;
};

static World completeWorld(const std::vector<Location>& pts) {
    World w;
    for (size_t i = 0; i < pts.size(); ++i) w.g.addNode("P" + std::to_string(i), pts[i]);
    w.g.buildKNearest(static_cast<int>(pts.size()), 1.0);
    w.m = w.g.allPairs();
    return w;
}

static World randomWorld(int n, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> lat(10.95, 11.10), lon(76.90, 77.05);
    std::vector<Location> pts;
    for (int i = 0; i < n; ++i) pts.push_back({lat(rng), lon(rng)});
    World w;
    for (int i = 0; i < n; ++i) w.g.addNode("N" + std::to_string(i), pts[i]);
    w.g.buildKNearest(4, 1.3);
    w.m = w.g.allPairs();
    return w;
}

static RouteConfig cfg(int vehicles, int capacity) {
    RouteConfig c;
    c.vehicles = vehicles;
    c.capacity = capacity;
    c.speedKmh = 25;
    c.serviceMinutes = 5;
    c.startTime = START;
    return c;
}

static Shipment ship(int p, int d, int q, Minutes expiryOffset = 600) {
    Shipment s;
    s.pickupNode = p;
    s.deliveryNode = d;
    s.quantity = q;
    s.expiry = START + expiryOffset;
    s.pickupDeadline = START + expiryOffset;
    s.donorName = "D";
    s.ngoName = "N";
    return s;
}

// Checks every hard rule on a finished plan.
static void checkPlan(const RoutePlan& p, const RouteConfig& c) {
    std::vector<int> picks(p.shipments.size(), 0), drops(p.shipments.size(), 0);
    for (const auto& r : p.routes) {
        CHECK(r.stops.front().type == "depot");
        int load = 0;
        for (const auto& s : r.stops) {
            if (s.type == "pickup") { CHECK_EQ(drops[s.shipment], 0); ++picks[s.shipment]; load += s.quantity; }
            if (s.type == "delivery") { CHECK_EQ(picks[s.shipment], 1); ++drops[s.shipment]; load -= s.quantity; }
            CHECK(load <= c.capacity);
            CHECK(load >= 0);
            CHECK_EQ(s.loadAfter, load);
        }
        CHECK_EQ(load, 0);
        // arrival times never go backwards
        for (size_t i = 1; i < r.stops.size(); ++i) CHECK(r.stops[i].arrival >= r.stops[i - 1].arrival);
    }
    for (size_t i = 0; i < p.shipments.size(); ++i) {
        CHECK_EQ(picks[i], 1);
        CHECK_EQ(drops[i], 1);
    }
    CHECK(p.totalDistanceKm <= p.separateTripsKm + 1e-9);
}

// ======================== Nearest neighbour ================================
TEST(nn_visits_points_on_a_line_in_order) {
    // depot at 0, points at 1,2,3 km east (roughly) -> NN goes 1,2,3.
    World w = completeWorld({{11.0, 77.0}, {11.0, 77.0092}, {11.0, 77.0184}, {11.0, 77.0276}});
    RoutePlanner rp(w.g, w.m, 0);
    auto tour = rp.nearestNeighbourTour(0, {3, 1, 2});
    std::vector<int> expect{0, 1, 2, 3, 0};
    CHECK(tour == expect);
}

TEST(nn_empty_and_single) {
    World w = completeWorld({{11.0, 77.0}, {11.01, 77.0}});
    RoutePlanner rp(w.g, w.m, 0);
    CHECK((rp.nearestNeighbourTour(0, {}) == std::vector<int>{0, 0}));
    CHECK((rp.nearestNeighbourTour(0, {1}) == std::vector<int>{0, 1, 0}));
    CHECK_NEAR(rp.tourLength({0, 0}), 0.0, 1e-12);
}

// ============================== 2-opt ======================================
TEST(two_opt_uncrosses_a_square) {
    // Corners of a square; the order 0,2,1,3 crosses itself.
    World w = completeWorld({{11.00, 77.00}, {11.00, 77.02}, {11.02, 77.02}, {11.02, 77.00}});
    RoutePlanner rp(w.g, w.m, 0);
    std::vector<int> tour{0, 2, 1, 3, 0};
    double before = rp.tourLength(tour);
    int moves = rp.twoOptTour(tour);
    double after = rp.tourLength(tour);
    CHECK(moves >= 1);
    CHECK(after < before);
    double perimeter = w.m.dist[0][1] + w.m.dist[1][2] + w.m.dist[2][3] + w.m.dist[3][0];
    CHECK_NEAR(after, perimeter, 1e-9);
}

static double bruteForceTsp(const RoutePlanner& rp, int start, std::vector<int> nodes) {
    std::sort(nodes.begin(), nodes.end());
    double best = std::numeric_limits<double>::infinity();
    do {
        std::vector<int> t{start};
        t.insert(t.end(), nodes.begin(), nodes.end());
        t.push_back(start);
        best = std::min(best, rp.tourLength(t));
    } while (std::next_permutation(nodes.begin(), nodes.end()));
    return best;
}

TEST(two_opt_never_worse_than_nn_and_is_locally_optimal) {
    for (unsigned seed = 1; seed <= 25; ++seed) {
        World w = randomWorld(8, seed);
        RoutePlanner rp(w.g, w.m, 0);
        std::vector<int> nodes{1, 2, 3, 4, 5, 6, 7};
        auto tour = rp.nearestNeighbourTour(0, nodes);
        double nn = rp.tourLength(tour);
        rp.twoOptTour(tour);
        double opt2 = rp.tourLength(tour);
        CHECK(opt2 <= nn + 1e-9);
        CHECK(opt2 + 1e-9 >= bruteForceTsp(rp, 0, nodes));  // can't beat true optimum
        std::vector<int> again = tour;
        CHECK_EQ(rp.twoOptTour(again), 0);                 // no improving move left
    }
}

// ===================== Pickup & delivery planning ==========================
TEST(pdp_single_vehicle_respects_precedence_and_capacity) {
    World w = randomWorld(12, 4);
    RoutePlanner rp(w.g, w.m, 0);
    std::vector<Shipment> s{ship(1, 7, 40), ship(2, 8, 60), ship(3, 9, 30), ship(4, 10, 50), ship(5, 11, 20)};
    RouteConfig c = cfg(1, 100);
    RoutePlan p = rp.plan(s, c);
    CHECK_EQ(p.routes.size(), size_t(1));
    CHECK_EQ(p.routes[0].mealsDelivered, 200);
    CHECK_EQ(p.routes[0].stops.size(), size_t(2 * 5 + 2));
    CHECK(p.routes[0].stops.back().type == "depot");
    checkPlan(p, c);
}

TEST(pdp_large_shipment_is_split_by_capacity) {
    World w = randomWorld(6, 9);
    RoutePlanner rp(w.g, w.m, 0);
    RouteConfig c = cfg(2, 50);
    RoutePlan p = rp.plan({ship(1, 4, 130)}, c);
    CHECK_EQ(p.shipments.size(), size_t(3));  // 50 + 50 + 30
    int total = 0;
    for (const auto& r : p.routes) total += r.mealsDelivered;
    CHECK_EQ(total, 130);
    checkPlan(p, c);
}

TEST(pdp_multiple_vehicles_cover_all_shipments) {
    for (unsigned seed = 1; seed <= 15; ++seed) {
        World w = randomWorld(25, seed);
        RoutePlanner rp(w.g, w.m, 0);
        std::mt19937 rng(seed);
        std::vector<Shipment> s;
        for (int i = 0; i < 12; ++i) s.push_back(ship(1 + rng() % 12, 13 + rng() % 12, 10 + rng() % 90));
        for (int v : {1, 2, 3, 5}) {
            RouteConfig c = cfg(v, 120);
            RoutePlan p = rp.plan(s, c);
            CHECK_EQ(p.routes.size(), size_t(v));
            checkPlan(p, c);
            CHECK(p.distanceSavedKm >= -1e-9);
        }
    }
}

TEST(pdp_more_vehicles_than_shipments) {
    World w = randomWorld(6, 2);
    RoutePlanner rp(w.g, w.m, 0);
    RouteConfig c = cfg(4, 100);
    RoutePlan p = rp.plan({ship(1, 3, 20), ship(2, 4, 20)}, c);
    CHECK_EQ(p.routes.size(), size_t(4));
    int idle = 0;
    for (const auto& r : p.routes) if (r.stops.size() <= 2) ++idle;
    CHECK_EQ(idle, 2);
    checkPlan(p, c);
}

TEST(pdp_empty_input_and_invalid_config) {
    World w = randomWorld(4, 3);
    RoutePlanner rp(w.g, w.m, 0);
    RoutePlan p = rp.plan({}, cfg(2, 100));
    CHECK_NEAR(p.totalDistanceKm, 0.0, 1e-12);
    CHECK_EQ(p.lateStops, 0);
    CHECK_THROWS(rp.plan({}, cfg(0, 100)));
    CHECK_THROWS(rp.plan({}, cfg(2, 0)));
    RouteConfig slow = cfg(1, 10);
    slow.speedKmh = 0;
    CHECK_THROWS(rp.plan({}, slow));
    CHECK_THROWS(rp.plan({ship(1, 99, 5)}, cfg(1, 10)));
    CHECK_THROWS(RoutePlanner(w.g, w.m, 42));
}

TEST(pdp_flags_late_delivery) {
    // Food expires 5 minutes after departure; any real trip is late.
    World w = completeWorld({{11.0, 77.0}, {11.05, 77.0}, {11.10, 77.0}});
    RoutePlanner rp(w.g, w.m, 0);
    RoutePlan p = rp.plan({ship(1, 2, 10, 5)}, cfg(1, 50));
    CHECK(p.lateStops >= 1);
    bool lateDelivery = false;
    for (const auto& s : p.routes[0].stops) if (s.type == "delivery" && s.late) lateDelivery = true;
    CHECK(lateDelivery);
}

TEST(pdp_times_and_path_geometry) {
    World w = completeWorld({{11.0, 77.0}, {11.0, 77.05}, {11.0, 77.10}});
    RoutePlanner rp(w.g, w.m, 0);
    RouteConfig c = cfg(1, 50);
    RoutePlan p = rp.plan({ship(1, 2, 10)}, c);
    const auto& r = p.routes[0];
    // depot -> P1 -> P2 -> depot, duration = driving + 2 service stops
    double km = w.m.dist[0][1] + w.m.dist[1][2] + w.m.dist[2][0];
    CHECK_NEAR(r.distanceKm, km, 1e-9);
    CHECK_NEAR(r.durationMinutes, km / 25.0 * 60.0 + 2 * 5.0, 1e-6);
    CHECK(r.path.size() >= 4);
    CHECK_NEAR(r.path.front().first, 11.0, 1e-12);
    CHECK_NEAR(r.path.back().second, 77.0, 1e-12);
}

TEST(pdp_prioritises_on_time_pickup_over_distance) {
    // Depot at 0 km. Shipment A: 1 km east -> 2 km east, relaxed deadline.
    // Shipment B: 5 km west -> 6 km west, must be picked up within 14 min
    // (the direct drive takes 12 min). Nearest neighbour serves A first and
    // reaches B late; the planner must reorder to serve B first.
    const double kmDeg = 1.0 / (111.195 * std::cos(11.0 * 3.14159265358979 / 180.0));
    World w = completeWorld({{11.0, 77.0}, {11.0, 77.0 + kmDeg}, {11.0, 77.0 + 2 * kmDeg},
                             {11.0, 77.0 - 5 * kmDeg}, {11.0, 77.0 - 6 * kmDeg}});
    RoutePlanner rp(w.g, w.m, 0);
    Shipment a = ship(1, 2, 10, 600);
    Shipment b = ship(3, 4, 10, 600);
    b.pickupDeadline = START + 14;
    RouteConfig c = cfg(1, 100);
    c.speedKmh = 25;
    RoutePlan p = rp.plan({a, b}, c);
    CHECK_EQ(p.lateStops, 0);
    CHECK(p.routes[0].stops[1].label == "P3");  // first stop is B's pickup
    checkPlan(p, c);
}

TEST(pdp_same_place_pickups_share_service_time) {
    World w = completeWorld({{11.0, 77.0}, {11.0, 77.05}, {11.0, 77.10}});
    RoutePlanner rp(w.g, w.m, 0);
    RouteConfig c = cfg(1, 100);
    RoutePlan p = rp.plan({ship(1, 2, 10), ship(1, 2, 20)}, c);
    double km = w.m.dist[0][1] + w.m.dist[1][2] + w.m.dist[2][0];
    // two places visited -> exactly two service stops, not four
    CHECK_NEAR(p.routes[0].durationMinutes, km / 25.0 * 60.0 + 2 * 5.0, 1e-6);
    checkPlan(p, c);
}

int main() { return sap_test::runAll(); }
