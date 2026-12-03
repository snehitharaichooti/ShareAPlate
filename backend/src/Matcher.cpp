#include "Matcher.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "Geo.h"
#include "HopcroftKarp.h"
#include "MinHeap.h"

namespace sap {

using nlohmann::json;

namespace {
std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), f, v);
    return buf;
}
std::string hoursText(Minutes m) { return fmt("%.1f h", static_cast<double>(m) / 60.0); }
}  // namespace

// ============================ MatchContext ================================

void MatchContext::validate() const {
    if (distKm.size() != donors.size())
        throw std::invalid_argument("Distance matrix must have one row per donor");
    for (const auto& row : distKm)
        if (row.size() != ngos.size())
            throw std::invalid_argument("Distance matrix must have one column per NGO");
    if (!(speedKmh > 0)) throw std::invalid_argument("speed_kmh must be greater than 0");
    if (!(maxDistanceKm > 0)) throw std::invalid_argument("max_distance_km must be greater than 0");
    if (pickupLeadMinutes < 0) throw std::invalid_argument("pickup_lead_minutes cannot be negative");
    if (!depotKm.empty() && depotKm.size() != donors.size())
        throw std::invalid_argument("depotKm must have one entry per donor (or be empty)");
}

// ============================ MatchResult =================================

void MatchResult::computeTotals(const MatchContext& ctx) {
    totalAvailable = totalExpiredAtStart = totalDelivered = totalSpoiled = 0;
    totalDemand = 0;
    totalDistanceKm = mealKm = 0;
    matchedPairs = 0;
    for (const auto& d : ctx.donors) {
        if (d.isExpired(ctx.now)) totalExpiredAtStart += d.quantity;
        else totalAvailable += d.quantity;
    }
    for (const auto& n : ctx.ngos) totalDemand += n.acceptableQuantity();
    for (const auto& a : allocations) {
        totalDistanceKm += a.distanceKm;
        mealKm += a.quantity * a.distanceKm;
        if (a.spoiled) totalSpoiled += a.quantity;
        else { totalDelivered += a.quantity; ++matchedPairs; }
    }
    totalWasted = totalAvailable - totalDelivered;
    unmetDemand = std::max(0, totalDemand - totalDelivered);
}

json MatchResult::toJson() const {
    json allocs = json::array();
    for (const auto& a : allocations)
        allocs.push_back({{"donor_id", a.donorId},
                          {"ngo_id", a.ngoId},
                          {"donor_name", a.donorName},
                          {"ngo_name", a.ngoName},
                          {"quantity", a.quantity},
                          {"distance_km", a.distanceKm},
                          {"travel_minutes", a.travelMinutes},
                          {"shelf_life_at_delivery_min", a.shelfLifeAtDelivery},
                          {"spoiled", a.spoiled},
                          {"score", a.score},
                          {"explanation", a.explanation}});
    return json{{"algorithm", algorithm},
                {"allocations", allocs},
                {"summary",
                 {{"total_available", totalAvailable},
                  {"total_expired_at_start", totalExpiredAtStart},
                  {"total_delivered", totalDelivered},
                  {"total_spoiled", totalSpoiled},
                  {"total_wasted", totalWasted},
                  {"total_demand", totalDemand},
                  {"unmet_demand", unmetDemand},
                  {"total_distance_km", totalDistanceKm},
                  {"meal_km", mealKm},
                  {"matched_pairs", matchedPairs}}},
                {"notes", notes}};
}

// ============================== Matcher ===================================

Matcher::Matcher(MatchContext ctx) : ctx_(std::move(ctx)) { ctx_.validate(); }

Feasibility Matcher::checkPair(int d, int n) const {
    if (d < 0 || d >= static_cast<int>(ctx_.donors.size()) || n < 0 || n >= static_cast<int>(ctx_.ngos.size()))
        throw std::out_of_range("checkPair: index out of range");
    const Donor& donor = ctx_.donors[d];
    const NGO& ngo = ctx_.ngos[n];
    Feasibility f;
    f.distanceKm = ctx_.distKm[d][n];
    f.travelMinutes = std::isfinite(f.distanceKm) ? travelMinutes(f.distanceKm, ctx_.speedKmh) : 1e18;
    double reachMinutes = ctx_.pickupLeadMinutes;
    if (!ctx_.depotKm.empty()) {
        double km = ctx_.depotKm[d];
        reachMinutes += std::isfinite(km) ? travelMinutes(km, ctx_.speedKmh) : 1e9;
    }
    f.pickupTime = ctx_.now + static_cast<Minutes>(std::ceil(reachMinutes));
    f.deliveryTime = f.pickupTime + static_cast<Minutes>(std::ceil(f.travelMinutes));
    f.shelfLifeAtDelivery = donor.expiryMinutes() - f.deliveryTime;

    if (!ngo.accepts(donor.foodType)) {
        f.reason = ngo.name + " accepts " + toString(ngo.foodPreference) + " food only, donor has " +
                   toString(donor.foodType);
    } else if (!std::isfinite(f.distanceKm)) {
        f.reason = "No route between donor and NGO";
    } else if (f.distanceKm > ctx_.maxDistanceKm) {
        f.reason = fmt("Distance %.1f km exceeds limit ", f.distanceKm) + fmt("%.1f km", ctx_.maxDistanceKm);
    } else if (donor.isExpired(ctx_.now)) {
        f.reason = "Food already expired at " + donor.expiryTime;
    } else if (f.pickupTime > donor.pickupDeadlineMinutes()) {
        f.reason = "Vehicle cannot reach donor before pickup deadline " + donor.pickupDeadline;
    } else if (f.shelfLifeAtDelivery <= 0) {
        f.reason = "Food would expire during the " + fmt("%.0f min", f.travelMinutes) + " trip";
    } else {
        f.ok = true;
        f.reason = "Feasible";
    }
    return f;
}

std::vector<std::pair<int, int>> Matcher::feasiblePairs() const {
    std::vector<std::pair<int, int>> out;
    for (int d = 0; d < static_cast<int>(ctx_.donors.size()); ++d)
        for (int n = 0; n < static_cast<int>(ctx_.ngos.size()); ++n)
            if (checkPair(d, n).ok) out.push_back({d, n});
    return out;
}

Allocation Matcher::makeAllocation(int d, int n, int qty, const Feasibility& f) const {
    Allocation a;
    a.donorIndex = d;
    a.ngoIndex = n;
    a.donorId = ctx_.donors[d].id;
    a.ngoId = ctx_.ngos[n].id;
    a.donorName = ctx_.donors[d].name;
    a.ngoName = ctx_.ngos[n].name;
    a.quantity = qty;
    a.distanceKm = f.distanceKm;
    a.travelMinutes = f.travelMinutes;
    a.shelfLifeAtDelivery = f.shelfLifeAtDelivery;
    return a;
}

void Matcher::addUnmatchedNotes(MatchResult& r) const {
    std::vector<int> sent(ctx_.donors.size(), 0);
    for (const auto& a : r.allocations)
        if (!a.spoiled) sent[a.donorIndex] += a.quantity;
    for (int d = 0; d < static_cast<int>(ctx_.donors.size()); ++d) {
        const Donor& donor = ctx_.donors[d];
        int left = donor.quantity - sent[d];
        if (left <= 0) continue;
        if (donor.isExpired(ctx_.now)) {
            r.notes.push_back(donor.name + ": " + std::to_string(donor.quantity) + " meals already expired");
            continue;
        }
        // Explain using the "closest" reason among all NGOs.
        std::string why = "all compatible NGOs are full";
        bool anyFeasible = false;
        for (int n = 0; n < static_cast<int>(ctx_.ngos.size()); ++n)
            if (checkPair(d, n).ok) anyFeasible = true;
        if (!anyFeasible) {
            why = ctx_.ngos.empty() ? "no NGOs registered" : "no feasible NGO";
            if (!ctx_.ngos.empty()) {
                // Pick the nearest NGO's reason as the most informative one.
                int best = 0;
                for (int n = 1; n < static_cast<int>(ctx_.ngos.size()); ++n)
                    if (ctx_.distKm[d][n] < ctx_.distKm[d][best]) best = n;
                why += " (nearest: " + checkPair(d, best).reason + ")";
            }
        }
        r.notes.push_back(donor.name + ": " + std::to_string(left) + " meals unallocated — " + why);
    }
}

// ------------------------------- Naive -------------------------------------
// Donors in registration order; each fills NGOs in registration order if the
// food type is compatible, the NGO has room and it lies inside the service
// radius (maxDistanceKm). Distance, urgency and expiry
// are ignored while deciding; afterwards, shipments that arrive after expiry
// are marked "spoiled" so the comparison with the optimised methods is fair.
MatchResult Matcher::naive() const {
    MatchResult r;
    r.algorithm = "naive";
    std::vector<int> room(ctx_.ngos.size());
    for (size_t n = 0; n < ctx_.ngos.size(); ++n) room[n] = ctx_.ngos[n].acceptableQuantity();

    for (int d = 0; d < static_cast<int>(ctx_.donors.size()); ++d) {
        const Donor& donor = ctx_.donors[d];
        if (donor.isExpired(ctx_.now)) continue;  // nobody ships food already known to be bad
        int left = donor.quantity;
        for (int n = 0; n < static_cast<int>(ctx_.ngos.size()) && left > 0; ++n) {
            if (room[n] == 0 || !ctx_.ngos[n].accepts(donor.foodType)) continue;
            Feasibility f = checkPair(d, n);
            // Vehicles never leave the service radius, even in the baseline.
            if (!std::isfinite(f.distanceKm) || f.distanceKm > ctx_.maxDistanceKm) continue;
            int q = std::min(left, room[n]);
            Allocation a = makeAllocation(d, n, q, f);
            a.spoiled = f.shelfLifeAtDelivery <= 0 || f.pickupTime > donor.pickupDeadlineMinutes();
            a.explanation = a.spoiled ? "First-come-first-served; food arrives unusable (" + f.reason + ")"
                                      : "First-come-first-served; first NGO in list with room";
            r.allocations.push_back(a);
            left -= q;
            room[n] -= q;
        }
    }
    r.computeTotals(ctx_);
    r.notes.push_back("Baseline: first NGO in list within the service radius; ignores urgency, expiry and how near the NGO is.");
    return r;
}

// ------------------------------- Greedy ------------------------------------
double Matcher::greedyPriority(const Feasibility& f, const NGO& ngo, double maxDistanceKm,
                               const GreedyWeights& w) {
    double hoursLeft = std::max(0.0, static_cast<double>(f.shelfLifeAtDelivery) / 60.0);
    double expiryScore = 1.0 / (1.0 + hoursLeft);
    double urgencyScore = ngo.urgency / 5.0;
    double distanceScore = f.distanceKm / maxDistanceKm;
    return w.expiry * expiryScore + w.urgency * urgencyScore - w.distance * distanceScore;
}

MatchResult Matcher::greedy(const GreedyWeights& w) const {
    MatchResult r;
    r.algorithm = "greedy";

    struct Candidate {
        double priority;
        int d, n;
        Feasibility f;
    };
    // Max-heap on priority; ties broken by shorter distance.
    auto before = [](const Candidate& a, const Candidate& b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.f.distanceKm < b.f.distanceKm;
    };
    MinHeap<Candidate, decltype(before)> pq(before);

    for (auto [d, n] : feasiblePairs()) {
        Feasibility f = checkPair(d, n);
        pq.push({greedyPriority(f, ctx_.ngos[n], ctx_.maxDistanceKm, w), d, n, f});
    }

    std::vector<int> left(ctx_.donors.size()), room(ctx_.ngos.size());
    for (size_t d = 0; d < ctx_.donors.size(); ++d) left[d] = ctx_.donors[d].quantity;
    for (size_t n = 0; n < ctx_.ngos.size(); ++n) room[n] = ctx_.ngos[n].acceptableQuantity();

    // Each pair is popped once: after shipping min(left, room), either the
    // donor is empty or the NGO is full, so the pair can never be used again.
    while (!pq.empty()) {
        Candidate c = pq.pop();
        int q = std::min(left[c.d], room[c.n]);
        if (q <= 0) continue;
        Allocation a = makeAllocation(c.d, c.n, q, c.f);
        a.score = c.priority;
        a.explanation = "Priority " + fmt("%.3f", c.priority) + ": urgency " +
                        std::to_string(ctx_.ngos[c.n].urgency) + "/5, " + hoursText(c.f.shelfLifeAtDelivery) +
                        " shelf life on arrival, " + fmt("%.1f km", c.f.distanceKm);
        r.allocations.push_back(a);
        left[c.d] -= q;
        room[c.n] -= q;
    }
    r.computeTotals(ctx_);
    addUnmatchedNotes(r);
    return r;
}

// ---------------------------- Hopcroft-Karp --------------------------------
// One-to-one matching: each donor is assigned to at most one NGO and each NGO
// receives from at most one donor. Maximises the NUMBER of NGOs served, which
// is useful when every pickup needs its own vehicle/volunteer. Each matched
// pair ships min(donor quantity, NGO acceptable quantity).
MatchResult Matcher::hopcroftKarp() const {
    MatchResult r;
    r.algorithm = "hopcroft_karp";
    HopcroftKarp hk(static_cast<int>(ctx_.donors.size()), static_cast<int>(ctx_.ngos.size()));
    for (auto [d, n] : feasiblePairs()) hk.addEdge(d, n);
    int size = hk.maxMatching();
    for (auto [d, n] : hk.pairs()) {
        Feasibility f = checkPair(d, n);
        int q = std::min(ctx_.donors[d].quantity, ctx_.ngos[n].acceptableQuantity());
        Allocation a = makeAllocation(d, n, q, f);
        a.explanation = "Maximum one-to-one matching (" + std::to_string(size) + " pairs); " +
                        fmt("%.1f km", f.distanceKm) + ", " + hoursText(f.shelfLifeAtDelivery) +
                        " shelf life on arrival";
        r.allocations.push_back(a);
    }
    r.computeTotals(ctx_);
    r.notes.push_back("Hopcroft-Karp found " + std::to_string(size) + " donor-NGO pairs in " +
                      std::to_string(hk.phases()) + " BFS phases (each donor and NGO used at most once).");
    addUnmatchedNotes(r);
    return r;
}

}  // namespace sap
