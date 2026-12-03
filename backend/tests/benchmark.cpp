// ---------------------------------------------------------------------------
// ShareAPlate benchmark — runtime scaling and solution quality.
//
// Generates random Coimbatore-area instances of growing size (same random
// seeds every run, so results are reproducible), runs the full pipeline and
// prints Markdown tables:
//   1. Runtime of each stage (ms, averaged over seeds)
//   2. Quality: Naive vs Greedy vs Hopcroft-Karp vs Min-Cost Flow
//   3. Routing: separate trips vs nearest neighbour vs NN + 2-opt
//
// Build target: shareaplate_benchmark   (not part of ctest; run manually)
// ---------------------------------------------------------------------------
#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "Graph.h"
#include "Matcher.h"
#include "Optimizer.h"
#include "RoutePlanner.h"

using namespace sap;
using Clock = std::chrono::steady_clock;

static double msSince(Clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

struct Instance {
    std::vector<Donor> donors;
    std::vector<NGO> ngos;
};

static const Minutes NOW = parseIsoMinutes("2026-11-03T18:00");

static Instance makeInstance(int D, int N, unsigned seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> lat(10.93, 11.10), lon(76.88, 77.07);
    std::uniform_int_distribution<int> qty(20, 200), life(40, 420), urg(1, 5);
    Instance in;
    for (int i = 0; i < D; ++i) {
        Donor d;
        d.id = i + 1;
        d.name = "Donor" + std::to_string(i + 1);
        d.location = {lat(rng), lon(rng)};
        d.foodType = (rng() % 3 == 0) ? FoodType::NonVeg : FoodType::Veg;
        d.quantity = qty(rng);
        int l = life(rng);
        d.expiryTime = formatIsoMinutes(NOW + l);
        d.pickupDeadline = formatIsoMinutes(NOW + l / 2);
        in.donors.push_back(d);
    }
    for (int i = 0; i < N; ++i) {
        NGO n;
        n.id = i + 1;
        n.name = "NGO" + std::to_string(i + 1);
        n.location = {lat(rng), lon(rng)};
        n.foodPreference = static_cast<FoodPreference>(rng() % 3);
        n.requiredQuantity = qty(rng);
        n.storageCapacity = qty(rng) + 20;
        n.urgency = urg(rng);
        in.ngos.push_back(n);
    }
    return in;
}

int main() {
    const std::vector<std::pair<int, int>> sizes = {{10, 8}, {25, 20}, {50, 40}, {100, 80}, {200, 160}, {400, 300}};
    const int seeds = 5;
    const char* algos[] = {"naive", "greedy", "hopcroft_karp", "min_cost_flow"};

    std::printf("## 1. Runtime (ms, mean of %d random instances)\n\n", seeds);
    std::printf("| Donors | NGOs | Graph nodes | Graph edges | k-NN graph + all-pairs Dijkstra | Greedy | Hopcroft-Karp | Min-Cost Flow (SPFA) | Routing (3 vehicles) |\n");
    std::printf("|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n");

    struct Q { double delivered = 0, wasted = 0, spoiled = 0, mealKm = 0, eff = 0, cost = 0; };
    std::vector<std::vector<Q>> quality(sizes.size(), std::vector<Q>(4));
    std::vector<double> sepKm(sizes.size()), nnKm(sizes.size()), optKm(sizes.size()), late(sizes.size()), stops(sizes.size());

    for (size_t si = 0; si < sizes.size(); ++si) {
        auto [D, N] = sizes[si];
        double tGraph = 0, tGreedy = 0, tHk = 0, tMcf = 0, tRoute = 0;
        size_t nodes = 0, edges = 0;
        for (int s = 0; s < seeds; ++s) {
            Instance in = makeInstance(D, N, 1000u * static_cast<unsigned>(si) + static_cast<unsigned>(s));

            auto t0 = Clock::now();
            Graph g;
            int depot = g.addNode("Depot", {11.0168, 76.9558});
            std::vector<int> dn, nn;
            for (const auto& d : in.donors) dn.push_back(g.addNode(d.name, d.location));
            for (const auto& n : in.ngos) nn.push_back(g.addNode(n.name, n.location));
            g.buildKNearest(4, 1.3);
            DistanceMatrix m = g.allPairs();
            tGraph += msSince(t0);
            nodes = static_cast<size_t>(g.nodeCount());
            edges = g.edgeCount();

            MatchContext ctx;
            ctx.donors = in.donors;
            ctx.ngos = in.ngos;
            ctx.now = NOW;
            ctx.distKm.assign(D, std::vector<double>(N));
            for (int d = 0; d < D; ++d)
                for (int n = 0; n < N; ++n) ctx.distKm[d][n] = m.dist[dn[d]][nn[n]];
            Matcher matcher(ctx);
            OptimizationWeights w;

            MatchResult res[4];
            res[0] = matcher.naive();
            t0 = Clock::now(); res[1] = matcher.greedy(); tGreedy += msSince(t0);
            t0 = Clock::now(); res[2] = matcher.hopcroftKarp(); tHk += msSince(t0);
            t0 = Clock::now(); res[3] = optimizeMinCostFlow(matcher, w); tMcf += msSince(t0);

            for (int a = 0; a < 4; ++a) {
                Q& q = quality[si][a];
                q.delivered += res[a].totalDelivered;
                q.wasted += res[a].totalWasted;
                q.spoiled += res[a].totalSpoiled;
                q.mealKm += res[a].mealKm;
                int possible = std::min(res[a].totalAvailable, res[a].totalDemand);
                q.eff += possible > 0 ? 100.0 * res[a].totalDelivered / possible : 0;
                q.cost += evaluateObjective(matcher, res[a], w).total;
            }

            std::vector<Shipment> ships;
            for (const auto& a : res[3].allocations) {
                Shipment sh;
                sh.pickupNode = dn[a.donorIndex];
                sh.deliveryNode = nn[a.ngoIndex];
                sh.quantity = a.quantity;
                sh.expiry = in.donors[a.donorIndex].expiryMinutes();
                sh.pickupDeadline = in.donors[a.donorIndex].pickupDeadlineMinutes();
                ships.push_back(sh);
            }
            RouteConfig cfg;
            cfg.vehicles = 3;
            cfg.capacity = 250;
            cfg.startTime = NOW;
            t0 = Clock::now();
            RoutePlan plan = RoutePlanner(g, m, depot).plan(ships, cfg);
            tRoute += msSince(t0);
            sepKm[si] += plan.separateTripsKm;
            nnKm[si] += plan.nearestNeighbourKm;
            optKm[si] += plan.totalDistanceKm;
            late[si] += plan.lateStops;
            stops[si] += 2.0 * plan.shipments.size();
        }
        std::printf("| %d | %d | %zu | %zu | %.2f | %.2f | %.2f | %.2f | %.2f |\n", D, N, nodes, edges, tGraph / seeds,
                    tGreedy / seeds, tHk / seeds, tMcf / seeds, tRoute / seeds);
        std::fflush(stdout);
    }

    std::printf("\n## 2. Matching quality (mean of %d instances per size)\n\n", seeds);
    std::printf("| Donors×NGOs | Algorithm | Delivered | Wasted | Spoiled in transit | Efficiency %% | Meal·km | Objective cost |\n");
    std::printf("|---|---|---:|---:|---:|---:|---:|---:|\n");
    for (size_t si = 0; si < sizes.size(); ++si)
        for (int a = 0; a < 4; ++a) {
            const Q& q = quality[si][a];
            std::printf("| %d×%d | %s | %.0f | %.0f | %.0f | %.1f | %.0f | %.0f |\n", sizes[si].first, sizes[si].second,
                        algos[a], q.delivered / seeds, q.wasted / seeds, q.spoiled / seeds, q.eff / seeds,
                        q.mealKm / seeds, q.cost / seeds);
        }

    std::printf("\n## 3. Routing distance for the Min-Cost Flow shipments (km, 3 vehicles × 250 meals)\n\n");
    std::printf("| Donors×NGOs | Separate trip per shipment | Nearest neighbour | NN + 2-opt (final) | Saved vs separate | Change vs NN | Late stops / total stops |\n");
    std::printf("|---|---:|---:|---:|---:|---:|---:|\n");
    for (size_t si = 0; si < sizes.size(); ++si) {
        double s = sepKm[si] / seeds, n = nnKm[si] / seeds, o = optKm[si] / seeds;
        std::printf("| %d×%d | %.1f | %.1f | %.1f | %.1f%% | %+.1f%% | %.1f / %.0f |\n", sizes[si].first, sizes[si].second, s,
                    n, o, s > 0 ? 100.0 * (s - o) / s : 0.0, n > 0 ? 100.0 * (o - n) / n : 0.0, late[si] / seeds,
                    stops[si] / seeds);
    }
    return 0;
}
