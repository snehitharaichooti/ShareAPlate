// Phase 3 tests: feasibility rules, Greedy, Naive baseline, Hopcroft-Karp.
#include <algorithm>
#include <functional>
#include <random>

#include "HopcroftKarp.h"
#include "Matcher.h"
#include "TestFramework.h"

using namespace sap;

static const Minutes NOW = parseIsoMinutes("2026-11-03T18:00");

static Donor donor(int id, const std::string& name, FoodType t, int qty, const std::string& expiry,
                   const std::string& deadline = "") {
    Donor d;
    d.id = id;
    d.name = name;
    d.location = {11.0, 77.0};
    d.foodType = t;
    d.quantity = qty;
    d.expiryTime = expiry;
    d.pickupDeadline = deadline.empty() ? expiry : deadline;
    return d;
}

static NGO ngo(int id, const std::string& name, FoodPreference p, int need, int storage, int urgency) {
    NGO n;
    n.id = id;
    n.name = name;
    n.location = {11.0, 77.0};
    n.foodPreference = p;
    n.requiredQuantity = need;
    n.storageCapacity = storage;
    n.urgency = urgency;
    return n;
}

static MatchContext ctxWith(std::vector<Donor> ds, std::vector<NGO> ns, double km = 5.0) {
    MatchContext c;
    c.donors = std::move(ds);
    c.ngos = std::move(ns);
    c.distKm.assign(c.donors.size(), std::vector<double>(c.ngos.size(), km));
    c.now = NOW;
    c.speedKmh = 30.0;        // 5 km -> 10 min
    c.maxDistanceKm = 20.0;
    c.pickupLeadMinutes = 15;
    return c;
}

// Conservation laws every valid matching must obey.
static void checkConservation(const MatchContext& c, const MatchResult& r) {
    std::vector<int> sent(c.donors.size(), 0), got(c.ngos.size(), 0);
    for (const auto& a : r.allocations) {
        CHECK(a.quantity > 0);
        sent[a.donorIndex] += a.quantity;
        got[a.ngoIndex] += a.quantity;
        CHECK(c.ngos[a.ngoIndex].accepts(c.donors[a.donorIndex].foodType));
    }
    for (size_t d = 0; d < c.donors.size(); ++d) CHECK(sent[d] <= c.donors[d].quantity);
    for (size_t n = 0; n < c.ngos.size(); ++n) CHECK(got[n] <= c.ngos[n].acceptableQuantity());
    CHECK_EQ(r.totalDelivered + r.totalWasted, r.totalAvailable);
}

// ======================= Feasibility rules ================================
TEST(feasibility_each_rule) {
    auto c = ctxWith({donor(1, "Fresh", FoodType::Veg, 50, "2026-11-03T22:00"),
                      donor(2, "Expired", FoodType::Veg, 50, "2026-11-03T17:00"),
                      donor(3, "LateDeadline", FoodType::Veg, 50, "2026-11-03T22:00", "2026-11-03T18:05"),
                      donor(4, "ShortLife", FoodType::Veg, 50, "2026-11-03T18:20"),
                      donor(5, "Meat", FoodType::NonVeg, 50, "2026-11-03T22:00")},
                     {ngo(1, "VegHome", FoodPreference::Veg, 100, 100, 3)});
    Matcher m(c);
    CHECK(m.checkPair(0, 0).ok);
    CHECK(!m.checkPair(1, 0).ok);  // already expired
    CHECK(!m.checkPair(2, 0).ok);  // 18:00 + 15 lead = 18:15 > deadline 18:05
    CHECK(!m.checkPair(3, 0).ok);  // arrives 18:25, expires 18:20
    CHECK(!m.checkPair(4, 0).ok);  // NonVeg -> Veg-only NGO
    CHECK(m.checkPair(4, 0).reason.find("Veg") != std::string::npos);
    CHECK_EQ(m.checkPair(0, 0).deliveryTime, NOW + 15 + 10);
    CHECK_THROWS(m.checkPair(9, 0));
}

TEST(feasibility_distance_limit) {
    auto c = ctxWith({donor(1, "Far", FoodType::Veg, 50, "2026-11-04T06:00")},
                     {ngo(1, "Any", FoodPreference::Any, 100, 100, 3)}, 25.0);
    Matcher m(c);
    CHECK(!m.checkPair(0, 0).ok);
    CHECK(m.checkPair(0, 0).reason.find("exceeds") != std::string::npos);
}

TEST(context_validation) {
    auto c = ctxWith({donor(1, "A", FoodType::Veg, 10, "2026-11-03T22:00")},
                     {ngo(1, "B", FoodPreference::Any, 10, 10, 1)});
    c.distKm = {};  // wrong shape
    CHECK_THROWS(Matcher{c});
    auto c2 = ctxWith({}, {});
    c2.speedKmh = 0;
    CHECK_THROWS(Matcher{c2});
}

// ============================== Greedy =====================================
TEST(greedy_serves_most_urgent_ngo_first_when_food_is_short) {
    auto c = ctxWith({donor(1, "Hotel", FoodType::Veg, 60, "2026-11-03T22:00")},
                     {ngo(1, "LowUrgency", FoodPreference::Any, 60, 60, 1),
                      ngo(2, "Critical", FoodPreference::Any, 60, 60, 5)});
    MatchResult r = Matcher(c).greedy();
    CHECK_EQ(r.allocations.size(), size_t(1));
    CHECK_EQ(r.allocations[0].ngoId, 2);
    CHECK_EQ(r.totalDelivered, 60);
    CHECK_EQ(r.unmetDemand, 60);  // insufficient food: low-urgency NGO gets nothing
    checkConservation(c, r);
}

TEST(greedy_ships_perishable_food_first) {
    // One NGO with room for 50; two donors. The one expiring sooner must win.
    auto c = ctxWith({donor(1, "LastsAllNight", FoodType::Veg, 50, "2026-11-04T06:00"),
                      donor(2, "ExpiresSoon", FoodType::Veg, 50, "2026-11-03T19:00")},
                     {ngo(1, "Shelter", FoodPreference::Any, 50, 50, 3)});
    MatchResult r = Matcher(c).greedy();
    CHECK_EQ(r.allocations.size(), size_t(1));
    CHECK_EQ(r.allocations[0].donorId, 2);
    CHECK_EQ(r.totalWasted, 50);
    checkConservation(c, r);
}

TEST(greedy_prefers_nearer_ngo_when_otherwise_equal) {
    auto c = ctxWith({donor(1, "Mess", FoodType::Veg, 40, "2026-11-03T22:00")},
                     {ngo(1, "Far", FoodPreference::Any, 40, 40, 3), ngo(2, "Near", FoodPreference::Any, 40, 40, 3)});
    c.distKm = {{12.0, 2.0}};
    MatchResult r = Matcher(c).greedy();
    CHECK_EQ(r.allocations.size(), size_t(1));
    CHECK_EQ(r.allocations[0].ngoId, 2);
}

TEST(greedy_splits_a_large_donation_and_respects_storage) {
    auto c = ctxWith({donor(1, "Wedding", FoodType::Veg, 300, "2026-11-03T23:00")},
                     {ngo(1, "A", FoodPreference::Veg, 200, 80, 4),   // storage limits it to 80
                      ngo(2, "B", FoodPreference::Any, 100, 150, 2)});
    MatchResult r = Matcher(c).greedy();
    CHECK_EQ(r.totalDelivered, 180);
    CHECK_EQ(r.totalWasted, 120);
    checkConservation(c, r);
}

TEST(greedy_priority_formula) {
    Feasibility f;
    f.distanceKm = 10;
    f.shelfLifeAtDelivery = 60;  // 1 hour -> expiryScore 0.5
    NGO n = ngo(1, "X", FoodPreference::Any, 10, 10, 5);
    CHECK_NEAR(Matcher::greedyPriority(f, n, 20.0, GreedyWeights{1, 1, 0.5}), 0.5 + 1.0 - 0.25, 1e-12);
    CHECK_NEAR(Matcher::greedyPriority(f, n, 20.0, GreedyWeights{0, 0, 1}), -0.5, 1e-12);
}

TEST(greedy_empty_and_all_expired) {
    auto empty = ctxWith({}, {});
    MatchResult r = Matcher(empty).greedy();
    CHECK(r.allocations.empty());
    CHECK_EQ(r.totalAvailable, 0);

    auto expired = ctxWith({donor(1, "Old", FoodType::Veg, 30, "2026-11-03T12:00")},
                           {ngo(1, "N", FoodPreference::Any, 30, 30, 5)});
    MatchResult r2 = Matcher(expired).greedy();
    CHECK(r2.allocations.empty());
    CHECK_EQ(r2.totalExpiredAtStart, 30);
    CHECK_EQ(r2.totalAvailable, 0);
    CHECK(!r2.notes.empty());

    auto noNgo = ctxWith({donor(1, "Lonely", FoodType::Veg, 30, "2026-11-03T22:00")}, {});
    MatchResult r3 = Matcher(noNgo).greedy();
    CHECK_EQ(r3.totalWasted, 30);
    CHECK(r3.notes.size() == 1 && r3.notes[0].find("no NGOs") != std::string::npos);
}

// ============================== Naive ======================================
TEST(naive_ignores_expiry_and_spoils_food) {
    // Naive sends the short-life donor to the first NGO in the list, which is
    // far away -> spoils. Greedy routes it to the near NGO instead.
    auto c = ctxWith({donor(1, "Canteen", FoodType::Veg, 40, "2026-11-03T18:40")},
                     {ngo(1, "FarFirst", FoodPreference::Any, 40, 40, 3),
                      ngo(2, "Near", FoodPreference::Any, 40, 40, 3)});
    c.distKm = {{15.0, 2.0}};  // 15 km = 30 min -> arrives 18:45, too late
    MatchResult naive = Matcher(c).naive();
    MatchResult greedy = Matcher(c).greedy();
    CHECK_EQ(naive.totalSpoiled, 40);
    CHECK_EQ(naive.totalDelivered, 0);
    CHECK_EQ(greedy.totalDelivered, 40);
    checkConservation(c, naive);
}

// ========================== Hopcroft-Karp ==================================
// Simple O(V·E) Kuhn's algorithm as an independent reference.
static int kuhnReference(int nL, int nR, const std::vector<std::vector<int>>& adj) {
    std::vector<int> mR(nR, -1);
    int res = 0;
    for (int u = 0; u < nL; ++u) {
        std::vector<char> seen(nR, 0);
        std::function<bool(int)> tryK = [&](int x) {
            for (int v : adj[x]) {
                if (seen[v]) continue;
                seen[v] = 1;
                if (mR[v] == -1 || tryK(mR[v])) { mR[v] = x; return true; }
            }
            return false;
        };
        if (tryK(u)) ++res;
    }
    return res;
}

TEST(hk_textbook_example_needs_augmenting_path) {
    // L0-R0, L0-R1, L1-R0, L2-R1, L2-R2 ; a naive first-fit would block.
    HopcroftKarp hk(3, 3);
    hk.addEdge(0, 0); hk.addEdge(0, 1); hk.addEdge(1, 0); hk.addEdge(2, 1); hk.addEdge(2, 2);
    CHECK_EQ(hk.maxMatching(), 3);
    // Matching is consistent in both directions.
    for (auto [l, r] : hk.pairs()) CHECK_EQ(hk.matchOfRight()[r], l);
}

TEST(hk_star_and_empty_graphs) {
    HopcroftKarp star(5, 1);
    for (int i = 0; i < 5; ++i) star.addEdge(i, 0);
    CHECK_EQ(star.maxMatching(), 1);
    HopcroftKarp none(4, 4);
    CHECK_EQ(none.maxMatching(), 0);
    HopcroftKarp zero(0, 0);
    CHECK_EQ(zero.maxMatching(), 0);
    CHECK_THROWS(none.addEdge(4, 0));
    CHECK_THROWS(HopcroftKarp(-1, 2));
}

TEST(hk_matches_reference_on_random_graphs) {
    std::mt19937 rng(2026);
    for (int trial = 0; trial < 200; ++trial) {
        int nL = rng() % 12, nR = rng() % 12;
        std::vector<std::vector<int>> adj(nL);
        HopcroftKarp hk(nL, nR);
        for (int u = 0; u < nL; ++u)
            for (int v = 0; v < nR; ++v)
                if (rng() % 100 < 25) { adj[u].push_back(v); hk.addEdge(u, v); }
        CHECK_EQ(hk.maxMatching(), kuhnReference(nL, nR, adj));
    }
}

TEST(hk_matcher_uses_only_feasible_edges) {
    auto c = ctxWith({donor(1, "VegD", FoodType::Veg, 30, "2026-11-03T22:00"),
                      donor(2, "MeatD", FoodType::NonVeg, 30, "2026-11-03T22:00"),
                      donor(3, "ExpiredD", FoodType::Veg, 30, "2026-11-03T10:00")},
                     {ngo(1, "VegOnly", FoodPreference::Veg, 20, 20, 3),
                      ngo(2, "AnyFood", FoodPreference::Any, 50, 50, 3),
                      ngo(3, "AlsoVeg", FoodPreference::Veg, 20, 20, 3)});
    Matcher m(c);
    MatchResult r = m.hopcroftKarp();
    // Meat can only go to AnyFood, so Veg must go to a Veg NGO: 2 pairs max.
    CHECK_EQ(r.matchedPairs, 2);
    for (const auto& a : r.allocations) CHECK(m.checkPair(a.donorIndex, a.ngoIndex).ok);
    checkConservation(c, r);
}

TEST(feasibility_uses_depot_to_donor_travel_time) {
    auto c = ctxWith({donor(1, "FarFromDepot", FoodType::Veg, 30, "2026-11-03T22:00", "2026-11-03T18:40"),
                      donor(2, "NearDepot", FoodType::Veg, 30, "2026-11-03T22:00", "2026-11-03T18:40")},
                     {ngo(1, "N", FoodPreference::Any, 60, 60, 3)});
    c.pickupLeadMinutes = 10;
    c.depotKm = {20.0, 2.0};  // 20 km at 30 km/h = 40 min -> 18:50 > 18:40 deadline
    Matcher m(c);
    CHECK(!m.checkPair(0, 0).ok);
    CHECK(m.checkPair(0, 0).reason.find("pickup deadline") != std::string::npos);
    CHECK(m.checkPair(1, 0).ok);
    CHECK_EQ(m.checkPair(1, 0).pickupTime, NOW + 10 + 4);
    c.depotKm = {1.0};  // wrong size
    CHECK_THROWS(Matcher{c});
}

int main() { return sap_test::runAll(); }
