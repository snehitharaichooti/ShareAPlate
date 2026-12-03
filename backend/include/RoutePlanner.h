#pragma once
// ---------------------------------------------------------------------------
// RoutePlanner — pickup-and-delivery routes for N vehicles.
//
// INPUT
//   * Dijkstra all-pairs distance matrix over [depot, donors..., NGOs...]
//   * Shipments from the matcher: "carry q meals from donor node P to NGO
//     node D, before the food expires".
//
// STEPS
//   1. Split  : a shipment larger than vehicle capacity becomes several.
//   2. Assign : SWEEP clustering — sort shipments by the polar angle of the
//               donor around the depot and cut the circle into N slices of
//               roughly equal meals. Nearby shipments share a vehicle.
//   3. Build  : NEAREST NEIGHBOUR — from the depot, repeatedly drive to the
//               nearest stop that is allowed:
//                 - a pickup is allowed if the food fits (load + q <= cap)
//                 - a delivery is allowed only after its pickup
//   4. Improve: 2-OPT — for every pair of positions (i, j), reverse the stop
//               sequence between them. Keep the change if it stays valid
//               (pickup before delivery, capacity) and is better, comparing
//               (number of late stops, distance) in that order: being on
//               time matters more than saving kilometres. While no stop is
//               late, only reversals that shorten the route are evaluated.
//               Repeat until no change.
//   5. Guard  : also try "earliest pickup deadline first" (P D pairs sorted
//               by deadline, then 2-opt) and keep it if it has fewer late
//               stops. And evaluate "serve shipments one after another" (P1 D1 P2
//               D2 ...). With shortest-path distances (triangle inequality)
//               this is never longer than separate depot round trips, so the
//               final route is never longer than the one-trip-per-shipment
//               baseline -- unless a longer route is the only way to avoid a
//               late delivery (fewer late stops always wins).
//
// TIMING: depart depot at startTime, drive at speedKmh, spend serviceMinutes
// at every place visited (several pickups at one place share one stop). A pickup after its deadline or a delivery at/after expiry
// is flagged "late" so the UI can warn about it.
// ---------------------------------------------------------------------------
#include <functional>
#include <string>
#include <vector>

#include "Graph.h"
#include "TimeUtil.h"
#include "json.hpp"

namespace sap {

struct Shipment {
    int pickupNode = -1, deliveryNode = -1;  // indices in the Graph
    int quantity = 0;
    Minutes expiry = 0;
    Minutes pickupDeadline = 0;
    int donorId = 0, ngoId = 0;
    std::string donorName, ngoName;
};

struct RouteConfig {
    int vehicles = 2;
    int capacity = 200;           // meals per vehicle
    double speedKmh = 25.0;
    double serviceMinutes = 5.0;  // loading / unloading time per stop
    Minutes startTime = 0;
    bool returnToDepot = true;
    void validate() const;
};

struct RouteStop {
    std::string type;  // "depot", "pickup", "delivery"
    int node = -1;
    int shipment = -1;  // index into the (split) shipment list, -1 for depot
    std::string label;
    double lat = 0, lon = 0;
    int quantity = 0;
    int loadAfter = 0;
    Minutes arrival = 0;
    bool late = false;
};

struct VehicleRoute {
    int vehicleId = 0;
    std::vector<RouteStop> stops;
    std::vector<std::pair<double, double>> path;  // (lat, lon) along graph edges
    double distanceKm = 0;
    double durationMinutes = 0;
    double nearestNeighbourKm = 0;  // before 2-opt, for reporting
    int twoOptImprovements = 0;
    int mealsDelivered = 0;
    int lateStops = 0;
    nlohmann::json toJson() const;
};

struct RoutePlan {
    std::vector<VehicleRoute> routes;
    std::vector<Shipment> shipments;  // after splitting
    double totalDistanceKm = 0;
    double nearestNeighbourKm = 0;    // sum before 2-opt
    double separateTripsKm = 0;       // baseline: depot->P->D->depot per shipment
    double distanceSavedKm = 0;       // separateTripsKm - totalDistanceKm
    int lateStops = 0;
    nlohmann::json toJson() const;
};

class RoutePlanner {
public:
    RoutePlanner(const Graph& graph, const DistanceMatrix& matrix, int depotNode);

    RoutePlan plan(std::vector<Shipment> shipments, const RouteConfig& cfg) const;

    // ---- Generic TSP helpers (exposed for unit tests and explanations) ----
    // Tour starts at `start`, visits every node in `nodes`, returns to start.
    std::vector<int> nearestNeighbourTour(int start, const std::vector<int>& nodes) const;
    // Improves a closed tour [start, ..., start] in place; returns #improving moves.
    int twoOptTour(std::vector<int>& tour) const;
    double tourLength(const std::vector<int>& tour) const;

private:
    struct StopRef {
        int shipment;
        bool pickup;
    };
    struct Eval {
        bool valid = false;
        double km = 0;
        int late = 0;
    };

    int nodeOf(const StopRef& s, const std::vector<Shipment>& sh) const;
    Eval evaluate(const std::vector<StopRef>& seq, const std::vector<Shipment>& sh, const RouteConfig& cfg) const;
    std::vector<StopRef> nearestNeighbourPdp(const std::vector<int>& ids, const std::vector<Shipment>& sh,
                                             const RouteConfig& cfg) const;
    int twoOptPdp(std::vector<StopRef>& seq, const std::vector<Shipment>& sh, const RouteConfig& cfg) const;
    std::vector<std::vector<int>> sweepAssign(const std::vector<Shipment>& sh, int vehicles) const;
    VehicleRoute materialise(int vehicleId, const std::vector<StopRef>& seq, const std::vector<Shipment>& sh,
                             const RouteConfig& cfg) const;

    double d(int a, int b) const { return m_.dist[a][b]; }

    const Graph& g_;
    const DistanceMatrix& m_;
    int depot_;
};

}  // namespace sap
