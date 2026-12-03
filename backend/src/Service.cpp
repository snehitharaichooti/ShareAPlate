#include "Service.h"

#include <chrono>
#include <cmath>
#include <map>

#include "Geo.h"
#include "Matcher.h"
#include "Optimizer.h"
#include "RoutePlanner.h"

namespace sap {

using nlohmann::json;

namespace {

// Reads an optional numeric parameter with range checking.
double param(const json& body, const char* key, double def, double lo, double hi) {
    if (!body.is_object() || !body.contains(key) || body[key].is_null()) return def;
    const json& v = body[key];
    if (!v.is_number()) throw std::invalid_argument(std::string("Parameter '") + key + "' must be a number");
    double x = v.get<double>();
    if (!(x >= lo && x <= hi))
        throw std::invalid_argument(std::string("Parameter '") + key + "' must be between " + std::to_string(lo) +
                                    " and " + std::to_string(hi));
    return x;
}

int intParam(const json& body, const char* key, int def, int lo, int hi) {
    double x = param(body, key, def, lo, hi);
    if (std::floor(x) != x) throw std::invalid_argument(std::string("Parameter '") + key + "' must be a whole number");
    return static_cast<int>(x);
}

Minutes timeParam(const json& body, const char* key, Minutes def) {
    if (!body.is_object() || !body.contains(key) || body[key].is_null()) return def;
    if (!body[key].is_string()) throw std::invalid_argument(std::string("Parameter '") + key + "' must be an ISO datetime string");
    return parseIsoMinutes(body[key].get<std::string>());
}

Location depotParam(const json& body) {
    Location d{kDefaultDepotLat, kDefaultDepotLon};
    if (body.is_object() && body.contains("depot") && body["depot"].is_object()) {
        d.lat = param(body["depot"], "lat", d.lat, -90, 90);
        d.lon = param(body["depot"], "lon", d.lon, -180, 180);
    }
    return d;
}

OptimizationWeights weightsParam(const json& body) {
    OptimizationWeights w;
    const json empty = json::object();
    const json& src = (body.is_object() && body.contains("weights") && body["weights"].is_object()) ? body["weights"] : empty;
    w.travelCostPerKm = param(src, "travel_cost_per_km", w.travelCostPerKm, 0, 1000);
    w.wastagePenalty = param(src, "wastage_penalty", w.wastagePenalty, 0, 100000);
    w.expiryRiskWeight = param(src, "expiry_risk_weight", w.expiryRiskWeight, 0, 100000);
    w.urgencyWeight = param(src, "urgency_weight", w.urgencyWeight, 0, 100000);
    return w;
}

GreedyWeights greedyWeightsParam(const json& body) {
    GreedyWeights g;
    const json empty = json::object();
    const json& src = (body.is_object() && body.contains("greedy_weights") && body["greedy_weights"].is_object())
                          ? body["greedy_weights"] : empty;
    g.expiry = param(src, "expiry", g.expiry, 0, 1000);
    g.urgency = param(src, "urgency", g.urgency, 0, 1000);
    g.distance = param(src, "distance", g.distance, 0, 1000);
    return g;
}

double efficiencyPct(int delivered, int available, int demand) {
    int possible = std::min(available, demand);
    return possible > 0 ? 100.0 * delivered / possible : 0.0;
}

}  // namespace

// ============================ Network ======================================

Service::Network Service::buildNetwork(const std::vector<Donor>& donors, const std::vector<NGO>& ngos,
                                       const Location& depot, int k, double roadFactor) {
    Network net;
    net.depot = net.graph.addNode("Depot", depot);
    for (const auto& d : donors) net.donorNode.push_back(net.graph.addNode(d.name, d.location));
    for (const auto& n : ngos) net.ngoNode.push_back(net.graph.addNode(n.name, n.location));
    net.graph.buildKNearest(k, roadFactor);
    net.matrix = net.graph.allPairs();
    return net;
}

// ============================ Simple endpoints =============================

json Service::health() const { return json{{"status", "ok"}, {"service", "ShareAPlate"}, {"data_dir", store_.dataDir()}}; }

json Service::addDonor(const json& body) {
    if (store_.loadDonors().size() + store_.loadNgos().size() >= static_cast<size_t>(kMaxEntities))
        throw ApiError(400, "Too many records (limit " + std::to_string(kMaxEntities) + ")");
    return store_.addDonor(Donor::fromJson(body)).toJson();
}

json Service::addNgo(const json& body) {
    if (store_.loadDonors().size() + store_.loadNgos().size() >= static_cast<size_t>(kMaxEntities))
        throw ApiError(400, "Too many records (limit " + std::to_string(kMaxEntities) + ")");
    return store_.addNgo(NGO::fromJson(body)).toJson();
}

json Service::listDonors() const {
    json arr = json::array();
    for (const auto& d : store_.loadDonors()) arr.push_back(d.toJson());
    return arr;
}

json Service::listNgos() const {
    json arr = json::array();
    for (const auto& n : store_.loadNgos()) arr.push_back(n.toJson());
    return arr;
}

json Service::reset() {
    std::lock_guard<std::mutex> lock(runMu_);
    store_.reset();
    return json{{"message", "All donors, NGOs, matches and routes were deleted"}};
}

// ================================ /match ===================================

json Service::match(const json& body) {
    std::lock_guard<std::mutex> lock(runMu_);
    auto t0 = std::chrono::steady_clock::now();

    std::vector<Donor> donors = store_.loadDonors();
    std::vector<NGO> ngos = store_.loadNgos();
    if (donors.empty()) throw ApiError(400, "No donors registered — add donors or load demo data first");
    if (ngos.empty()) throw ApiError(400, "No NGOs registered — add NGOs or load demo data first");

    const std::string algorithm = body.is_object() && body.contains("algorithm") && body["algorithm"].is_string()
                                      ? body["algorithm"].get<std::string>() : "min_cost_flow";
    if (algorithm != "min_cost_flow" && algorithm != "greedy" && algorithm != "hopcroft_karp" && algorithm != "naive")
        throw std::invalid_argument("algorithm must be one of: min_cost_flow, greedy, hopcroft_karp, naive");

    const Location depot = depotParam(body);
    const int k = intParam(body, "k_neighbours", 4, 1, 50);
    const double roadFactor = param(body, "road_factor", 1.3, 1.0, 3.0);
    OptimizationWeights w = weightsParam(body);
    GreedyWeights gw = greedyWeightsParam(body);

    Network net = buildNetwork(donors, ngos, depot, k, roadFactor);

    MatchContext ctx;
    ctx.donors = donors;
    ctx.ngos = ngos;
    ctx.now = timeParam(body, "now", nowMinutes());
    ctx.speedKmh = param(body, "speed_kmh", 25.0, 1, 200);
    ctx.maxDistanceKm = param(body, "max_distance_km", 25.0, 0.1, 1000);
    ctx.pickupLeadMinutes = param(body, "pickup_lead_minutes", 10.0, 0, 1440);
    for (size_t d = 0; d < donors.size(); ++d) ctx.depotKm.push_back(net.matrix.dist[net.depot][net.donorNode[d]]);
    ctx.distKm.assign(donors.size(), std::vector<double>(ngos.size()));
    for (size_t d = 0; d < donors.size(); ++d)
        for (size_t n = 0; n < ngos.size(); ++n) ctx.distKm[d][n] = net.matrix.dist[net.donorNode[d]][net.ngoNode[n]];

    Matcher matcher(ctx);
    std::map<std::string, MatchResult> results;
    results["naive"] = matcher.naive();
    results["greedy"] = matcher.greedy(gw);
    results["hopcroft_karp"] = matcher.hopcroftKarp();
    results["min_cost_flow"] = optimizeMinCostFlow(matcher, w);

    // Comparison table for the dashboard charts.
    json comparison = json::array();
    for (const char* name : {"naive", "greedy", "hopcroft_karp", "min_cost_flow"}) {
        const MatchResult& r = results[name];
        json row = r.toJson()["summary"];
        row["algorithm"] = name;
        row["objective"] = evaluateObjective(matcher, r, w).toJson();
        row["efficiency_pct"] = efficiencyPct(r.totalDelivered, r.totalAvailable, r.totalDemand);
        comparison.push_back(row);
    }

    const MatchResult& chosen = results[algorithm];
    json out = chosen.toJson();
    // Add coordinates so the frontend can draw donor->NGO lines directly.
    for (auto& a : out["allocations"]) {
        for (const auto& d : donors)
            if (d.id == a["donor_id"]) { a["donor_lat"] = d.location.lat; a["donor_lon"] = d.location.lon; a["food_type"] = toString(d.foodType); }
        for (const auto& n : ngos)
            if (n.id == a["ngo_id"]) { a["ngo_lat"] = n.location.lat; a["ngo_lon"] = n.location.lon; a["ngo_urgency"] = n.urgency; }
    }
    // Feasible-edge count is useful context for the explanation panel.
    out["feasible_pairs"] = matcher.feasiblePairs().size();
    out["objective"] = evaluateObjective(matcher, chosen, w).toJson();
    out["summary"]["efficiency_pct"] = efficiencyPct(chosen.totalDelivered, chosen.totalAvailable, chosen.totalDemand);
    out["comparison"] = comparison;
    out["parameters"] = {{"now", formatIsoMinutes(ctx.now)},
                         {"speed_kmh", ctx.speedKmh},
                         {"max_distance_km", ctx.maxDistanceKm},
                         {"pickup_lead_minutes", ctx.pickupLeadMinutes},
                         {"k_neighbours", k},
                         {"road_factor", roadFactor},
                         {"depot", {{"lat", depot.lat}, {"lon", depot.lon}}},
                         {"weights",
                          {{"travel_cost_per_km", w.travelCostPerKm},
                           {"wastage_penalty", w.wastagePenalty},
                           {"expiry_risk_weight", w.expiryRiskWeight},
                           {"urgency_weight", w.urgencyWeight}}},
                         {"greedy_weights", {{"expiry", gw.expiry}, {"urgency", gw.urgency}, {"distance", gw.distance}}}};
    out["graph"] = {{"nodes", net.graph.nodeCount()}, {"edges", net.graph.edgeCount()}};
    out["runtime_ms"] =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    store_.saveDocument("matches.json", out);
    store_.saveDocument("routes.json", json::array());  // old routes no longer match these allocations
    return out;
}

// ================================ /route ===================================

json Service::route(const json& body) {
    std::lock_guard<std::mutex> lock(runMu_);
    auto t0 = std::chrono::steady_clock::now();

    json matches = store_.loadDocument("matches.json", json::array());
    if (!matches.is_object() || !matches.contains("allocations"))
        throw ApiError(409, "No matching result found — run /match before /route");

    std::vector<Donor> donors = store_.loadDonors();
    std::vector<NGO> ngos = store_.loadNgos();
    const json& params = matches["parameters"];

    // Depot/graph settings default to the ones used for matching.
    json depotSrc = body.is_object() && body.contains("depot") ? body : json{{"depot", params.value("depot", json::object())}};
    const Location depot = depotParam(depotSrc);
    const int k = intParam(params, "k_neighbours", 4, 1, 50);
    const double roadFactor = param(params, "road_factor", 1.3, 1.0, 3.0);

    RouteConfig cfg;
    cfg.vehicles = intParam(body, "vehicles", 2, 1, 50);
    cfg.capacity = intParam(body, "vehicle_capacity", 200, 1, 100000);
    cfg.speedKmh = param(body, "speed_kmh", params.value("speed_kmh", 25.0), 1, 200);
    cfg.serviceMinutes = param(body, "service_minutes", 5.0, 0, 240);
    cfg.returnToDepot = !(body.is_object() && body.contains("return_to_depot") && body["return_to_depot"].is_boolean() &&
                          !body["return_to_depot"].get<bool>());
    Minutes matchNow = parseIsoMinutes(params.value("now", formatIsoMinutes(nowMinutes())));
    cfg.startTime = timeParam(body, "start_time", matchNow);

    Network net = buildNetwork(donors, ngos, depot, k, roadFactor);
    std::map<int, int> donorIdx, ngoIdx;
    for (size_t i = 0; i < donors.size(); ++i) donorIdx[donors[i].id] = static_cast<int>(i);
    for (size_t i = 0; i < ngos.size(); ++i) ngoIdx[ngos[i].id] = static_cast<int>(i);

    std::vector<Shipment> shipments;
    for (const auto& a : matches["allocations"]) {
        if (a.value("spoiled", false)) continue;  // naive baseline's spoiled food is not routed
        int did = a.value("donor_id", 0), nid = a.value("ngo_id", 0);
        if (!donorIdx.count(did) || !ngoIdx.count(nid))
            throw ApiError(409, "Data changed since matching (donor/NGO missing) — run /match again");
        const Donor& d = donors[donorIdx[did]];
        const NGO& n = ngos[ngoIdx[nid]];
        Shipment s;
        s.pickupNode = net.donorNode[donorIdx[did]];
        s.deliveryNode = net.ngoNode[ngoIdx[nid]];
        s.quantity = a.value("quantity", 0);
        s.expiry = d.expiryMinutes();
        s.pickupDeadline = d.pickupDeadlineMinutes();
        s.donorId = did;
        s.ngoId = nid;
        s.donorName = d.name;
        s.ngoName = n.name;
        shipments.push_back(s);
    }

    RoutePlanner planner(net.graph, net.matrix, net.depot);
    RoutePlan plan = planner.plan(shipments, cfg);

    json out = plan.toJson();
    // Attach shipment names to stops for readable tables.
    for (size_t v = 0; v < plan.routes.size(); ++v) {
        for (size_t i = 0; i < plan.routes[v].stops.size(); ++i) {
            const RouteStop& src = plan.routes[v].stops[i];
            if (src.shipment < 0) continue;
            json& st = out["routes"][v]["stops"][i];
            st["donor_name"] = plan.shipments[src.shipment].donorName;
            st["ngo_name"] = plan.shipments[src.shipment].ngoName;
        }
    }
    out["algorithm"] = matches.value("algorithm", "");
    out["parameters"] = {{"vehicles", cfg.vehicles},
                         {"vehicle_capacity", cfg.capacity},
                         {"speed_kmh", cfg.speedKmh},
                         {"service_minutes", cfg.serviceMinutes},
                         {"return_to_depot", cfg.returnToDepot},
                         {"start_time", formatIsoMinutes(cfg.startTime)},
                         {"depot", {{"lat", depot.lat}, {"lon", depot.lon}}}};
    out["summary"]["total_duration_minutes"] = 0.0;
    out["summary"]["longest_route_minutes"] = 0.0;
    for (const auto& r : plan.routes) {
        out["summary"]["total_duration_minutes"] = out["summary"]["total_duration_minutes"].get<double>() + r.durationMinutes;
        out["summary"]["longest_route_minutes"] =
            std::max(out["summary"]["longest_route_minutes"].get<double>(), r.durationMinutes);
    }
    out["runtime_ms"] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    store_.saveDocument("routes.json", out);
    return out;
}

// ================================ /stats ===================================

json Service::stats() const {
    std::vector<Donor> donors = store_.loadDonors();
    std::vector<NGO> ngos = store_.loadNgos();
    Minutes now = nowMinutes();

    int totalFood = 0, freshFood = 0, totalDemand = 0, vegFood = 0, nonVegFood = 0;
    for (const auto& d : donors) {
        totalFood += d.quantity;
        if (!d.isExpired(now)) freshFood += d.quantity;
        (d.foodType == FoodType::Veg ? vegFood : nonVegFood) += d.quantity;
    }
    for (const auto& n : ngos) totalDemand += n.acceptableQuantity();

    json out = {{"total_donors", donors.size()},
                {"total_ngos", ngos.size()},
                {"total_food_available", totalFood},
                {"food_not_expired_now", freshFood},
                {"veg_food", vegFood},
                {"nonveg_food", nonVegFood},
                {"total_ngo_demand", totalDemand},
                {"has_match", false},
                {"has_routes", false},
                {"total_food_donated", 0},
                {"total_food_wasted", 0},
                {"successful_matches", 0},
                {"matching_efficiency_pct", 0.0},
                {"total_distance_km", 0.0},
                {"distance_saved_km", 0.0},
                {"comparison", json::array()}};

    json m = store_.loadDocument("matches.json", json::array());
    if (m.is_object() && m.contains("summary")) {
        const json& s = m["summary"];
        out["has_match"] = true;
        out["algorithm"] = m.value("algorithm", "");
        out["matched_at"] = m["parameters"].value("now", "");
        out["total_food_donated"] = s.value("total_delivered", 0);
        out["total_food_wasted"] = s.value("total_wasted", 0) + s.value("total_expired_at_start", 0);
        out["food_expired_before_matching"] = s.value("total_expired_at_start", 0);
        out["successful_matches"] = s.value("matched_pairs", 0);
        out["matching_efficiency_pct"] = s.value("efficiency_pct", 0.0);
        out["unmet_demand"] = s.value("unmet_demand", 0);
        out["direct_distance_km"] = s.value("total_distance_km", 0.0);
        out["comparison"] = m.value("comparison", json::array());
        out["objective"] = m.value("objective", json::object());
    }
    json r = store_.loadDocument("routes.json", json::array());
    if (r.is_object() && r.contains("summary")) {
        out["has_routes"] = true;
        out["total_distance_km"] = r["summary"].value("total_distance_km", 0.0);
        out["distance_saved_km"] = r["summary"].value("distance_saved_km", 0.0);
        out["separate_trips_km"] = r["summary"].value("separate_trips_km", 0.0);
        out["nearest_neighbour_km"] = r["summary"].value("nearest_neighbour_km", 0.0);
        out["vehicles_used"] = r["summary"].value("vehicles_used", 0);
        out["late_stops"] = r["summary"].value("late_stops", 0);
    }
    return out;
}

}  // namespace sap
