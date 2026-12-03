// Phase 4 tests: generic SPFA min-cost flow + food-distribution optimizer.
#include <algorithm>
#include <functional>
#include <limits>
#include <random>

#include "MinCostFlow.h"
#include "Optimizer.h"
#include "TestFramework.h"

using namespace sap;

static const Minutes NOW = parseIsoMinutes("2026-11-03T18:00");

static Donor donor(int id, FoodType t, int qty, const std::string& expiry) {
    Donor d;
    d.id = id;
    d.name = "D" + std::to_string(id);
    d.location = {11.0, 77.0};
    d.foodType = t;
    d.quantity = qty;
    d.expiryTime = d.pickupDeadline = expiry;
    return d;
}
static NGO ngo(int id, FoodPreference p, int need, int storage, int urgency) {
    NGO n;
    n.id = id;
    n.name = "N" + std::to_string(id);
    n.location = {11.0, 77.0};
    n.foodPreference = p;
    n.requiredQuantity = need;
    n.storageCapacity = storage;
    n.urgency = urgency;
    return n;
}
static MatchContext ctx(std::vector<Donor> ds, std::vector<NGO> ns, std::vector<std::vector<double>> km) {
    MatchContext c;
    c.donors = std::move(ds);
    c.ngos = std::move(ns);
    c.distKm = std::move(km);
    c.now = NOW;
    c.speedKmh = 30;
    c.maxDistanceKm = 20;
    c.pickupLeadMinutes = 15;
    return c;
}

// ======================= Generic MinCostFlow ===============================
TEST(mcf_classic_example) {
    // s=0, t=3. Two routes: 0-1-3 cost 1+1 cap 2 ; 0-2-3 cost 2+2 cap 2 ; 1-2 cost 1.
    MinCostFlow f(4);
    f.addEdge(0, 1, 2, 1); f.addEdge(1, 3, 2, 1);
    f.addEdge(0, 2, 2, 2); f.addEdge(2, 3, 2, 2);
    f.addEdge(1, 2, 1, 1);
    auto r = f.run(0, 3, 3);
    CHECK_EQ(r.flow, 3LL);
    CHECK_NEAR(r.cost, 2 * 2 + 1 * 4, 1e-9);  // two units cheap path, one unit expensive path
}

TEST(mcf_uses_reverse_edge_to_fix_greedy_choice) {
    // The cheapest first path (0-1-2-3) blocks a better overall solution;
    // the second augmentation must push flow back along 2->1.
    MinCostFlow f(4);
    f.addEdge(0, 1, 1, 1); f.addEdge(0, 2, 1, 5);
    f.addEdge(1, 2, 1, 1); f.addEdge(1, 3, 1, 5);
    f.addEdge(2, 3, 1, 1);
    auto r = f.run(0, 3, 2);
    CHECK_EQ(r.flow, 2LL);
    CHECK_NEAR(r.cost, 12.0, 1e-9);  // 0-1-3 (6) + 0-2-3 (6)
    CHECK_EQ(r.augmentations, 2);
}

TEST(mcf_handles_negative_costs) {
    MinCostFlow f(3);
    int a = f.addEdge(0, 1, 5, -3);
    f.addEdge(1, 2, 5, 1);
    int b = f.addEdge(0, 2, 5, 0);
    auto r = f.run(0, 2, 7);
    CHECK_EQ(r.flow, 7LL);
    CHECK_EQ(f.flowOn(a), 5LL);
    CHECK_EQ(f.flowOn(b), 2LL);
    CHECK_NEAR(r.cost, 5 * -2.0, 1e-9);
}

TEST(mcf_respects_max_flow_and_disconnection) {
    MinCostFlow f(4);
    f.addEdge(0, 1, 10, 1);
    f.addEdge(1, 2, 10, 1);
    auto r = f.run(0, 2, 4);
    CHECK_EQ(r.flow, 4LL);
    MinCostFlow g(4);
    g.addEdge(0, 1, 10, 1);
    auto r2 = g.run(0, 3, 10);  // sink unreachable
    CHECK_EQ(r2.flow, 0LL);
    CHECK_NEAR(r2.cost, 0.0, 1e-12);
}

TEST(mcf_invalid_input) {
    MinCostFlow f(3);
    CHECK_THROWS(f.addEdge(0, 5, 1, 1));
    CHECK_THROWS(f.addEdge(0, 1, -1, 1));
    CHECK_THROWS(f.addEdge(0, 1, 1, std::numeric_limits<double>::infinity()));
    CHECK_THROWS(f.run(0, 0, 1));
    CHECK_THROWS(f.run(0, 9, 1));
    CHECK_THROWS(f.flowOn(42));
    CHECK_THROWS(MinCostFlow(-2));
}

// ===================== Brute-force reference ===============================
// Enumerates every integer allocation x[d][n] for tiny instances and returns
// the optimal objective. Independent of the flow code.
static double bruteForceBest(const Matcher& m, const OptimizationWeights& w) {
    const auto& c = m.context();
    int D = (int)c.donors.size(), N = (int)c.ngos.size();
    std::vector<std::pair<int, int>> cells;
    for (int d = 0; d < D; ++d)
        for (int n = 0; n < N; ++n)
            if (m.checkPair(d, n).ok) cells.push_back({d, n});
    std::vector<int> x(cells.size(), 0);
    double best = std::numeric_limits<double>::infinity();
    std::function<void(size_t)> rec = [&](size_t i) {
        if (i == cells.size()) {
            std::vector<int> sent(D, 0), got(N, 0);
            for (size_t k = 0; k < cells.size(); ++k) { sent[cells[k].first] += x[k]; got[cells[k].second] += x[k]; }
            for (int d = 0; d < D; ++d) if (sent[d] > c.donors[d].quantity) return;
            for (int n = 0; n < N; ++n) if (got[n] > c.ngos[n].acceptableQuantity()) return;
            MatchResult r;
            for (size_t k = 0; k < cells.size(); ++k) {
                if (!x[k]) continue;
                Feasibility f = m.checkPair(cells[k].first, cells[k].second);
                Allocation a;
                a.donorIndex = cells[k].first; a.ngoIndex = cells[k].second; a.quantity = x[k];
                a.distanceKm = f.distanceKm; a.shelfLifeAtDelivery = f.shelfLifeAtDelivery;
                r.allocations.push_back(a);
            }
            r.computeTotals(c);
            best = std::min(best, evaluateObjective(m, r, w).total);
            return;
        }
        int cap = std::min(c.donors[cells[i].first].quantity, c.ngos[cells[i].second].acceptableQuantity());
        for (int q = 0; q <= cap; ++q) { x[i] = q; rec(i + 1); }
    };
    rec(0);
    return best;
}

TEST(optimizer_matches_brute_force_on_random_tiny_instances) {
    std::mt19937 rng(99);
    const char* expiries[] = {"2026-11-03T18:20", "2026-11-03T19:00", "2026-11-03T21:00", "2026-11-04T02:00"};
    for (int trial = 0; trial < 60; ++trial) {
        std::vector<Donor> ds;
        std::vector<NGO> ns;
        for (int d = 0; d < 2; ++d)
            ds.push_back(donor(d + 1, rng() % 2 ? FoodType::Veg : FoodType::NonVeg, 1 + rng() % 4, expiries[rng() % 4]));
        for (int n = 0; n < 2; ++n)
            ns.push_back(ngo(n + 1, (FoodPreference)(rng() % 3), 1 + rng() % 4, 1 + rng() % 4, 1 + rng() % 5));
        std::vector<std::vector<double>> km(2, std::vector<double>(2));
        for (auto& row : km) for (auto& v : row) v = 0.5 + (rng() % 220) / 10.0;
        OptimizationWeights w;
        w.travelCostPerKm = 1.0 + rng() % 3;
        w.wastagePenalty = 5.0 + rng() % 40;
        w.expiryRiskWeight = rng() % 15;
        w.urgencyWeight = rng() % 10;
        Matcher m(ctx(ds, ns, km));
        MatchResult r = optimizeMinCostFlow(m, w);
        CHECK_NEAR(evaluateObjective(m, r, w).total, bruteForceBest(m, w), 1e-6);
    }
}

// ===================== Optimizer behaviour =================================
TEST(optimizer_respects_quantities_and_storage) {
    Matcher m(ctx({donor(1, FoodType::Veg, 100, "2026-11-03T23:00"), donor(2, FoodType::Veg, 50, "2026-11-03T23:00")},
                  {ngo(1, FoodPreference::Any, 120, 70, 3), ngo(2, FoodPreference::Veg, 40, 100, 3)},
                  {{3, 6}, {4, 2}}));
    MatchResult r = optimizeMinCostFlow(m, {});
    std::vector<int> sent(2, 0), got(2, 0);
    for (const auto& a : r.allocations) { sent[a.donorIndex] += a.quantity; got[a.ngoIndex] += a.quantity; }
    CHECK(sent[0] <= 100 && sent[1] <= 50);
    CHECK(got[0] <= 70 && got[1] <= 40);  // storage 70 caps NGO 1
    CHECK_EQ(r.totalDelivered, 110);       // all demand met
    CHECK_EQ(r.totalWasted, 40);
}

TEST(optimizer_insufficient_food_goes_to_urgent_ngo) {
    Matcher m(ctx({donor(1, FoodType::Veg, 30, "2026-11-03T23:00")},
                  {ngo(1, FoodPreference::Any, 30, 30, 1), ngo(2, FoodPreference::Any, 30, 30, 5)},
                  {{5, 5}}));
    MatchResult r = optimizeMinCostFlow(m, {});
    CHECK_EQ(r.allocations.size(), size_t(1));
    CHECK_EQ(r.allocations[0].ngoId, 2);
    CHECK_EQ(r.unmetDemand, 30);
}

TEST(optimizer_wastes_when_delivery_costs_more_than_penalty) {
    // 15 km at 1/km = 15 per meal > wastage penalty 10 -> cheaper to not deliver.
    Matcher m(ctx({donor(1, FoodType::Veg, 20, "2026-11-04T06:00")}, {ngo(1, FoodPreference::Any, 20, 20, 1)}, {{15}}));
    OptimizationWeights w;
    w.wastagePenalty = 10;
    w.urgencyWeight = 0;
    w.expiryRiskWeight = 0;
    CHECK_EQ(optimizeMinCostFlow(m, w).totalDelivered, 0);
    w.wastagePenalty = 50;
    CHECK_EQ(optimizeMinCostFlow(m, w).totalDelivered, 20);
}

TEST(optimizer_sends_perishable_food_to_nearer_ngo) {
    // Two donors, two NGOs. D1 expires soon, D2 lasts. Optimal: D1 -> near NGO.
    Matcher m(ctx({donor(1, FoodType::Veg, 10, "2026-11-03T19:00"), donor(2, FoodType::Veg, 10, "2026-11-04T06:00")},
                  {ngo(1, FoodPreference::Any, 10, 10, 3), ngo(2, FoodPreference::Any, 10, 10, 3)},
                  {{2, 9}, {2, 9}}));
    MatchResult r = optimizeMinCostFlow(m, {});
    CHECK_EQ(r.totalDelivered, 20);
    for (const auto& a : r.allocations)
        if (a.donorId == 1) CHECK_EQ(a.ngoId, 1);
}

TEST(optimizer_beats_or_equals_greedy_and_naive) {
    std::mt19937 rng(7);
    const char* expiries[] = {"2026-11-03T18:30", "2026-11-03T19:30", "2026-11-03T22:00", "2026-11-04T04:00"};
    for (int trial = 0; trial < 40; ++trial) {
        std::vector<Donor> ds;
        std::vector<NGO> ns;
        int D = 2 + rng() % 6, N = 2 + rng() % 6;
        for (int d = 0; d < D; ++d)
            ds.push_back(donor(d + 1, rng() % 3 ? FoodType::Veg : FoodType::NonVeg, 10 + rng() % 90, expiries[rng() % 4]));
        for (int n = 0; n < N; ++n)
            ns.push_back(ngo(n + 1, (FoodPreference)(rng() % 3), 10 + rng() % 80, 10 + rng() % 80, 1 + rng() % 5));
        std::vector<std::vector<double>> km(D, std::vector<double>(N));
        for (auto& row : km) for (auto& v : row) v = 0.5 + (rng() % 250) / 10.0;
        Matcher m(ctx(ds, ns, km));
        OptimizationWeights w;
        double opt = evaluateObjective(m, optimizeMinCostFlow(m, w), w).total;
        CHECK(opt <= evaluateObjective(m, m.greedy(), w).total + 1e-6);
        CHECK(opt <= evaluateObjective(m, m.naive(), w).total + 1e-6);
        CHECK(opt <= evaluateObjective(m, m.hopcroftKarp(), w).total + 1e-6);
    }
}

TEST(optimizer_empty_expired_and_bad_weights) {
    Matcher empty(ctx({}, {}, {}));
    MatchResult r = optimizeMinCostFlow(empty, {});
    CHECK(r.allocations.empty());
    Matcher expired(ctx({donor(1, FoodType::Veg, 25, "2026-11-03T12:00")}, {ngo(1, FoodPreference::Any, 25, 25, 5)}, {{1}}));
    MatchResult r2 = optimizeMinCostFlow(expired, {});
    CHECK_EQ(r2.totalDelivered, 0);
    CHECK_EQ(r2.totalExpiredAtStart, 25);
    OptimizationWeights bad;
    bad.wastagePenalty = -1;
    CHECK_THROWS(optimizeMinCostFlow(empty, bad));
}

TEST(shelf_life_risk_values) {
    CHECK_NEAR(shelfLifeRisk(0), 1.0, 1e-12);
    CHECK_NEAR(shelfLifeRisk(-30), 1.0, 1e-12);
    CHECK_NEAR(shelfLifeRisk(60), 0.5, 1e-12);
    CHECK_NEAR(shelfLifeRisk(180), 0.25, 1e-12);
}

int main() { return sap_test::runAll(); }
