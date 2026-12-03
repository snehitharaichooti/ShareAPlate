#include "RoutePlanner.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

#include "Geo.h"

namespace sap {

using nlohmann::json;

namespace {
constexpr double kEps = 1e-9;
constexpr double kPi = 3.14159265358979323846;
constexpr int kMaxTwoOptPasses = 200;  // safety bound; converges far sooner in practice
}  // namespace

void RouteConfig::validate() const {
    if (vehicles < 1) throw std::invalid_argument("vehicles must be at least 1");
    if (vehicles > 50) throw std::invalid_argument("vehicles must be at most 50");
    if (capacity < 1) throw std::invalid_argument("vehicle capacity must be at least 1 meal");
    if (!(speedKmh > 0)) throw std::invalid_argument("speed_kmh must be greater than 0");
    if (serviceMinutes < 0) throw std::invalid_argument("service_minutes cannot be negative");
}

// =============================== JSON ======================================

json VehicleRoute::toJson() const {
    json st = json::array();
    for (const auto& s : stops)
        st.push_back({{"type", s.type},
                      {"label", s.label},
                      {"lat", s.lat},
                      {"lon", s.lon},
                      {"quantity", s.quantity},
                      {"load_after", s.loadAfter},
                      {"arrival", formatIsoMinutes(s.arrival)},
                      {"late", s.late}});
    json p = json::array();
    for (const auto& [lat, lon] : path) p.push_back({lat, lon});
    return json{{"vehicle_id", vehicleId},
                {"stops", st},
                {"path", p},
                {"distance_km", distanceKm},
                {"duration_minutes", durationMinutes},
                {"nearest_neighbour_km", nearestNeighbourKm},
                {"two_opt_improvements", twoOptImprovements},
                {"meals_delivered", mealsDelivered},
                {"late_stops", lateStops}};
}

json RoutePlan::toJson() const {
    json rs = json::array();
    for (const auto& r : routes) rs.push_back(r.toJson());
    return json{{"routes", rs},
                {"summary",
                 {{"vehicles_used", std::count_if(routes.begin(), routes.end(),
                                                  [](const VehicleRoute& r) { return r.stops.size() > 2; })},
                  {"shipments", shipments.size()},
                  {"total_distance_km", totalDistanceKm},
                  {"nearest_neighbour_km", nearestNeighbourKm},
                  {"separate_trips_km", separateTripsKm},
                  {"distance_saved_km", distanceSavedKm},
                  {"late_stops", lateStops}}}};
}

// ============================ Construction =================================

RoutePlanner::RoutePlanner(const Graph& graph, const DistanceMatrix& matrix, int depotNode)
    : g_(graph), m_(matrix), depot_(depotNode) {
    if (static_cast<int>(m_.size()) != g_.nodeCount())
        throw std::invalid_argument("RoutePlanner: matrix size does not match graph");
    if (depotNode < 0 || depotNode >= g_.nodeCount()) throw std::out_of_range("RoutePlanner: bad depot node");
}

// ======================= Generic TSP helpers ===============================

double RoutePlanner::tourLength(const std::vector<int>& tour) const {
    double km = 0;
    for (size_t i = 1; i < tour.size(); ++i) km += d(tour[i - 1], tour[i]);
    return km;
}

std::vector<int> RoutePlanner::nearestNeighbourTour(int start, const std::vector<int>& nodes) const {
    std::vector<int> tour{start};
    std::vector<char> used(nodes.size(), 0);
    int cur = start;
    for (size_t step = 0; step < nodes.size(); ++step) {
        int best = -1;
        for (size_t i = 0; i < nodes.size(); ++i)
            if (!used[i] && (best < 0 || d(cur, nodes[i]) < d(cur, nodes[best]))) best = static_cast<int>(i);
        used[best] = 1;
        cur = nodes[best];
        tour.push_back(cur);
    }
    tour.push_back(start);
    return tour;
}

// Classic 2-opt on a closed tour: reversing tour[i..j] replaces edges
// (a,b) and (c,e) with (a,c) and (b,e), where a=tour[i-1], b=tour[i],
// c=tour[j], e=tour[j+1]. Gain is computed in O(1) for a symmetric matrix.
int RoutePlanner::twoOptTour(std::vector<int>& tour) const {
    int improvements = 0;
    const int n = static_cast<int>(tour.size());
    for (int pass = 0; pass < kMaxTwoOptPasses; ++pass) {
        bool improved = false;
        for (int i = 1; i < n - 2; ++i)
            for (int j = i + 1; j < n - 1; ++j) {
                int a = tour[i - 1], b = tour[i], c = tour[j], e = tour[j + 1];
                double delta = d(a, c) + d(b, e) - d(a, b) - d(c, e);
                if (delta < -kEps) {
                    std::reverse(tour.begin() + i, tour.begin() + j + 1);
                    ++improvements;
                    improved = true;
                }
            }
        if (!improved) break;
    }
    return improvements;
}

// ===================== Pickup-and-delivery routing =========================

int RoutePlanner::nodeOf(const StopRef& s, const std::vector<Shipment>& sh) const {
    return s.pickup ? sh[s.shipment].pickupNode : sh[s.shipment].deliveryNode;
}

// Validity (precedence + capacity), length and number of late stops of a
// stop sequence that starts at the depot (and ends there if configured).
RoutePlanner::Eval RoutePlanner::evaluate(const std::vector<StopRef>& seq, const std::vector<Shipment>& sh,
                                          const RouteConfig& cfg) const {
    Eval ev;
    std::vector<char> picked(sh.size(), 0);
    int load = 0, cur = depot_;
    double clock = static_cast<double>(cfg.startTime);
    for (const auto& s : seq) {
        int node = nodeOf(s, sh);
        double leg = d(cur, node);
        ev.km += leg;
        // Several pickups/drops at the same place share one service stop.
        if (node != cur) clock += travelMinutes(leg, cfg.speedKmh) + cfg.serviceMinutes;
        const Shipment& x = sh[s.shipment];
        if (s.pickup) {
            if (picked[s.shipment]) return ev;  // duplicate
            picked[s.shipment] = 1;
            load += x.quantity;
            if (load > cfg.capacity) return ev;  // over capacity
            if (clock - cfg.serviceMinutes > x.pickupDeadline + kEps) ++ev.late;
        } else {
            if (!picked[s.shipment]) return ev;  // delivery before pickup
            load -= x.quantity;
            if (clock - cfg.serviceMinutes >= x.expiry - kEps) ++ev.late;
        }
        cur = node;
    }
    if (cfg.returnToDepot) ev.km += d(cur, depot_);
    ev.valid = load == 0;
    return ev;
}

std::vector<RoutePlanner::StopRef> RoutePlanner::nearestNeighbourPdp(const std::vector<int>& ids,
                                                                     const std::vector<Shipment>& sh,
                                                                     const RouteConfig& cfg) const {
    // state: 0 = waiting for pickup, 1 = on board, 2 = delivered
    std::vector<int> state(sh.size(), 2);
    for (int id : ids) state[id] = 0;
    std::vector<StopRef> seq;
    int cur = depot_, load = 0;
    for (size_t step = 0; step < ids.size() * 2; ++step) {
        int bestId = -1;
        bool bestPickup = false;
        double bestKm = Graph::INF;
        for (int id : ids) {
            bool canPick = state[id] == 0 && load + sh[id].quantity <= cfg.capacity;
            bool canDrop = state[id] == 1;
            if (!canPick && !canDrop) continue;
            int node = canPick ? sh[id].pickupNode : sh[id].deliveryNode;
            if (d(cur, node) < bestKm - kEps) {
                bestKm = d(cur, node);
                bestId = id;
                bestPickup = canPick;
            }
        }
        // Cannot happen: each shipment <= capacity, so we can always deliver
        // what is on board or pick up when empty.
        if (bestId < 0) throw std::logic_error("nearestNeighbourPdp: no allowed stop");
        seq.push_back({bestId, bestPickup});
        if (bestPickup) { state[bestId] = 1; load += sh[bestId].quantity; }
        else { state[bestId] = 2; load -= sh[bestId].quantity; }
        cur = bestPickup ? sh[bestId].pickupNode : sh[bestId].deliveryNode;
    }
    return seq;
}

// 2-opt with constraints. The distance change of a reversal is computed in
// O(1); only improving moves pay the O(n) validity/lateness check.
int RoutePlanner::twoOptPdp(std::vector<StopRef>& seq, const std::vector<Shipment>& sh,
                            const RouteConfig& cfg) const {
    int improvements = 0;
    const int n = static_cast<int>(seq.size());
    if (n < 3) return 0;
    Eval current = evaluate(seq, sh, cfg);
    auto nodeAt = [&](int pos) -> int {
        if (pos < 0) return depot_;
        if (pos >= n) return cfg.returnToDepot ? depot_ : -1;
        return nodeOf(seq[pos], sh);
    };
    for (int pass = 0; pass < kMaxTwoOptPasses; ++pass) {
        bool improved = false;
        for (int i = 0; i < n - 1; ++i)
            for (int j = i + 1; j < n; ++j) {
                int a = nodeAt(i - 1), b = nodeAt(i), c = nodeAt(j), e = nodeAt(j + 1);
                double delta = d(a, c) - d(a, b);
                if (e >= 0) delta += d(b, e) - d(c, e);
                // Shorter moves are always worth checking; longer ones only
                // while some stop is late (they might fix the lateness).
                if (delta >= -kEps && current.late == 0) continue;
                std::reverse(seq.begin() + i, seq.begin() + j + 1);
                Eval cand = evaluate(seq, sh, cfg);
                bool better = cand.valid && (cand.late < current.late ||
                                             (cand.late == current.late && cand.km < current.km - kEps));
                if (better) {
                    current = cand;
                    ++improvements;
                    improved = true;
                } else {
                    std::reverse(seq.begin() + i, seq.begin() + j + 1);  // undo
                }
            }
        if (!improved) break;
    }
    return improvements;
}

// Sweep: sort by angle of the pickup point around the depot, then cut into
// `vehicles` consecutive groups with roughly equal total meals.
std::vector<std::vector<int>> RoutePlanner::sweepAssign(const std::vector<Shipment>& sh, int vehicles) const {
    std::vector<std::vector<int>> groups(vehicles);
    if (sh.empty()) return groups;
    const Location& dep = g_.location(depot_);
    std::vector<int> order(sh.size());
    std::iota(order.begin(), order.end(), 0);
    auto angle = [&](int i) {
        const Location& p = g_.location(sh[i].pickupNode);
        return std::atan2(p.lat - dep.lat, (p.lon - dep.lon) * std::cos(dep.lat * kPi / 180.0));
    };
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return angle(a) < angle(b); });

    // Start the sweep after the largest angular gap so no cluster is split
    // across the -180/180 degree seam.
    if (order.size() > 1) {
        size_t cut = 0;
        double bestGap = -1;
        for (size_t k = 0; k < order.size(); ++k) {
            double a1 = angle(order[k]), a2 = angle(order[(k + 1) % order.size()]);
            double gap = a2 - a1;
            if (gap <= 0) gap += 2 * kPi;
            if (gap > bestGap) { bestGap = gap; cut = (k + 1) % order.size(); }
        }
        std::rotate(order.begin(), order.begin() + cut, order.end());
    }

    long long total = 0;
    for (const auto& s : sh) total += s.quantity;
    int used = std::min<int>(vehicles, static_cast<int>(sh.size()));
    double target = static_cast<double>(total) / used;
    long long acc = 0;
    int v = 0;
    for (size_t k = 0; k < order.size(); ++k) {
        int remainingShip = static_cast<int>(order.size() - k);
        int remainingVeh = used - v;
        // Move to the next vehicle when this one reached its share, but never
        // leave a later vehicle without work.
        if (v < used - 1 && !groups[v].empty() &&
            (acc >= target * (v + 1) - kEps || remainingShip <= remainingVeh - 1))
            ++v;
        groups[v].push_back(order[k]);
        acc += sh[order[k]].quantity;
    }
    return groups;
}

VehicleRoute RoutePlanner::materialise(int vehicleId, const std::vector<StopRef>& seq,
                                       const std::vector<Shipment>& sh, const RouteConfig& cfg) const {
    VehicleRoute r;
    r.vehicleId = vehicleId;
    auto addStop = [&](const std::string& type, int node, int shipment, int qty, int load, double clock, bool late) {
        RouteStop s;
        s.type = type;
        s.node = node;
        s.shipment = shipment;
        s.label = g_.label(node);
        s.lat = g_.location(node).lat;
        s.lon = g_.location(node).lon;
        s.quantity = qty;
        s.loadAfter = load;
        s.arrival = static_cast<Minutes>(std::llround(clock));
        s.late = late;
        r.stops.push_back(s);
    };
    auto appendPath = [&](int from, int to) {
        auto p = Graph::matrixPath(m_, from, to);
        for (size_t i = (r.path.empty() ? 0 : 1); i < p.size(); ++i)
            r.path.push_back({g_.location(p[i]).lat, g_.location(p[i]).lon});
    };

    double clock = static_cast<double>(cfg.startTime);
    int load = 0, cur = depot_;
    bool pendingService = false;
    addStop("depot", depot_, -1, 0, 0, clock, false);
    r.path.push_back({g_.location(depot_).lat, g_.location(depot_).lon});
    for (const auto& s : seq) {
        int node = nodeOf(s, sh);
        double leg = d(cur, node);
        if (node != cur) {
            if (pendingService) clock += cfg.serviceMinutes;  // finish work at the previous place
            appendPath(cur, node);
            clock += travelMinutes(leg, cfg.speedKmh);
        }
        pendingService = true;
        r.distanceKm += leg;
        const Shipment& x = sh[s.shipment];
        bool late;
        if (s.pickup) {
            load += x.quantity;
            late = clock > x.pickupDeadline + kEps;
            addStop("pickup", node, s.shipment, x.quantity, load, clock, late);
        } else {
            load -= x.quantity;
            late = clock >= x.expiry - kEps;
            r.mealsDelivered += x.quantity;
            addStop("delivery", node, s.shipment, x.quantity, load, clock, late);
        }
        if (late) ++r.lateStops;
        cur = node;
    }
    if (pendingService) clock += cfg.serviceMinutes;
    if (cfg.returnToDepot) {
        double leg = d(cur, depot_);
        appendPath(cur, depot_);
        r.distanceKm += leg;
        clock += travelMinutes(leg, cfg.speedKmh);
        addStop("depot", depot_, -1, 0, load, clock, false);
    }
    r.durationMinutes = clock - static_cast<double>(cfg.startTime);
    return r;
}

RoutePlan RoutePlanner::plan(std::vector<Shipment> input, const RouteConfig& cfg) const {
    cfg.validate();
    RoutePlan plan;

    // ---- 1. Split shipments that exceed vehicle capacity ----
    for (const auto& s : input) {
        if (s.quantity <= 0) continue;
        if (s.pickupNode < 0 || s.pickupNode >= g_.nodeCount() || s.deliveryNode < 0 ||
            s.deliveryNode >= g_.nodeCount())
            throw std::out_of_range("Shipment refers to an unknown graph node");
        int left = s.quantity;
        while (left > 0) {
            Shipment part = s;
            part.quantity = std::min(left, cfg.capacity);
            left -= part.quantity;
            plan.shipments.push_back(part);
        }
    }
    const auto& sh = plan.shipments;
    for (const auto& s : sh)
        plan.separateTripsKm += d(depot_, s.pickupNode) + d(s.pickupNode, s.deliveryNode) +
                                (cfg.returnToDepot ? d(s.deliveryNode, depot_) : 0.0);

    // ---- 2. Assign to vehicles ----
    auto groups = sweepAssign(sh, cfg.vehicles);

    for (int v = 0; v < cfg.vehicles; ++v) {
        const auto& ids = groups[v];
        if (ids.empty()) {
            VehicleRoute idle = materialise(v + 1, {}, sh, cfg);
            plan.routes.push_back(idle);
            continue;
        }
        // ---- 3. Nearest neighbour ----
        std::vector<StopRef> seq = nearestNeighbourPdp(ids, sh, cfg);
        Eval nn = evaluate(seq, sh, cfg);
        // ---- 4. 2-opt ----
        int improvements = twoOptPdp(seq, sh, cfg);
        Eval best = evaluate(seq, sh, cfg);
        // ---- 5. Guards: one-shipment-at-a-time orders (P1 D1 P2 D2 ...) ----
        //   (a) in sweep order          -> never longer than separate trips
        //   (b) earliest pickup deadline first (EDF) -> helps urgent food
        // Each is improved with 2-opt; the best by (late stops, km) wins.
        auto serialOf = [&](std::vector<int> order) {
            std::vector<StopRef> v;
            for (int id : order) { v.push_back({id, true}); v.push_back({id, false}); }
            return v;
        };
        std::vector<int> edf = ids;
        std::stable_sort(edf.begin(), edf.end(),
                         [&](int a, int b) { return sh[a].pickupDeadline < sh[b].pickupDeadline; });
        for (const auto& order : {ids, edf}) {
            std::vector<StopRef> cand = serialOf(order);
            int moves = twoOptPdp(cand, sh, cfg);
            Eval ce = evaluate(cand, sh, cfg);
            if (ce.late < best.late || (ce.late == best.late && ce.km < best.km - kEps)) {
                seq = cand;
                best = ce;
                improvements = moves;
            }
        }
        VehicleRoute r = materialise(v + 1, seq, sh, cfg);
        r.nearestNeighbourKm = nn.km;
        r.twoOptImprovements = improvements;
        plan.routes.push_back(r);
    }

    for (const auto& r : plan.routes) {
        plan.totalDistanceKm += r.distanceKm;
        plan.nearestNeighbourKm += r.stops.size() > 2 ? r.nearestNeighbourKm : 0.0;
        plan.lateStops += r.lateStops;
    }
    plan.distanceSavedKm = plan.separateTripsKm - plan.totalDistanceKm;
    return plan;
}

}  // namespace sap
