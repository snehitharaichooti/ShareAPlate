#include "Optimizer.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

#include "MinCostFlow.h"

namespace sap {

using nlohmann::json;

void OptimizationWeights::validate() const {
    for (double v : {travelCostPerKm, wastagePenalty, expiryRiskWeight, urgencyWeight})
        if (!(v >= 0) || !std::isfinite(v)) throw std::invalid_argument("Optimization weights must be finite and >= 0");
}

json ObjectiveBreakdown::toJson() const {
    return json{{"travel_cost", travelCost},
                {"wastage_cost", wastageCost},
                {"expiry_risk_cost", expiryRiskCost},
                {"urgency_bonus", urgencyBonus},
                {"total_cost", total}};
}

double shelfLifeRisk(Minutes shelfLifeAtDelivery) {
    if (shelfLifeAtDelivery <= 0) return 1.0;
    return 1.0 / (1.0 + static_cast<double>(shelfLifeAtDelivery) / 60.0);
}

double perMealCost(const Feasibility& f, const NGO& ngo, const OptimizationWeights& w) {
    return w.travelCostPerKm * f.distanceKm + w.expiryRiskWeight * shelfLifeRisk(f.shelfLifeAtDelivery) -
           w.urgencyWeight * (ngo.urgency / 5.0);
}

ObjectiveBreakdown evaluateObjective(const Matcher& m, const MatchResult& r, const OptimizationWeights& w) {
    const auto& ctx = m.context();
    ObjectiveBreakdown b;
    for (const auto& a : r.allocations) {
        b.travelCost += w.travelCostPerKm * a.distanceKm * a.quantity;
        if (a.spoiled) continue;  // no risk/urgency credit: the food was never usable
        b.expiryRiskCost += w.expiryRiskWeight * shelfLifeRisk(a.shelfLifeAtDelivery) * a.quantity;
        b.urgencyBonus += w.urgencyWeight * (ctx.ngos[a.ngoIndex].urgency / 5.0) * a.quantity;
    }
    b.wastageCost = w.wastagePenalty * r.totalWasted;
    b.total = b.travelCost + b.wastageCost + b.expiryRiskCost - b.urgencyBonus;
    return b;
}

MatchResult optimizeMinCostFlow(const Matcher& m, const OptimizationWeights& w) {
    w.validate();
    const auto& ctx = m.context();
    const int D = static_cast<int>(ctx.donors.size());
    const int N = static_cast<int>(ctx.ngos.size());
    // Node numbering: 0 = source, 1..D = donors, D+1..D+N = NGOs, D+N+1 = sink.
    const int S = 0, T = D + N + 1;
    auto donorNode = [](int d) { return 1 + d; };
    auto ngoNode = [D](int n) { return 1 + D + n; };

    MinCostFlow mcf(D + N + 2);
    long long supply = 0;
    for (int d = 0; d < D; ++d) {
        if (ctx.donors[d].isExpired(ctx.now)) continue;  // expired food never enters the network
        mcf.addEdge(S, donorNode(d), ctx.donors[d].quantity, 0.0);
        mcf.addEdge(donorNode(d), T, ctx.donors[d].quantity, w.wastagePenalty);  // waste edge
        supply += ctx.donors[d].quantity;
    }
    for (int n = 0; n < N; ++n) mcf.addEdge(ngoNode(n), T, ctx.ngos[n].acceptableQuantity(), 0.0);

    struct PairEdge {
        int d, n, edgeId;
        Feasibility f;
        double cost;
    };
    std::vector<PairEdge> pairEdges;
    for (auto [d, n] : m.feasiblePairs()) {
        Feasibility f = m.checkPair(d, n);
        double c = perMealCost(f, ctx.ngos[n], w);
        long long cap = std::min(ctx.donors[d].quantity, ctx.ngos[n].acceptableQuantity());
        int id = mcf.addEdge(donorNode(d), ngoNode(n), cap, c);
        pairEdges.push_back({d, n, id, f, c});
    }

    MinCostFlow::Result fr = mcf.run(S, T, supply);

    MatchResult r;
    r.algorithm = "min_cost_flow";
    for (const auto& pe : pairEdges) {
        long long q = mcf.flowOn(pe.edgeId);
        if (q <= 0) continue;
        Allocation a;
        a.donorIndex = pe.d;
        a.ngoIndex = pe.n;
        a.donorId = ctx.donors[pe.d].id;
        a.ngoId = ctx.ngos[pe.n].id;
        a.donorName = ctx.donors[pe.d].name;
        a.ngoName = ctx.ngos[pe.n].name;
        a.quantity = static_cast<int>(q);
        a.distanceKm = pe.f.distanceKm;
        a.travelMinutes = pe.f.travelMinutes;
        a.shelfLifeAtDelivery = pe.f.shelfLifeAtDelivery;
        a.score = pe.cost;
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "Cost/meal %.2f = travel %.2f + expiry risk %.2f - urgency %.2f (cheaper than wasting at %.0f)",
                      pe.cost, w.travelCostPerKm * pe.f.distanceKm,
                      w.expiryRiskWeight * shelfLifeRisk(pe.f.shelfLifeAtDelivery),
                      w.urgencyWeight * ctx.ngos[pe.n].urgency / 5.0, w.wastagePenalty);
        a.explanation = buf;
        r.allocations.push_back(a);
    }
    r.computeTotals(ctx);
    r.notes.push_back("SPFA min-cost flow: " + std::to_string(fr.augmentations) + " augmenting paths, " +
                      std::to_string(fr.flow) + " meals routed (delivered or wasted).");
    m.addUnmatchedNotes(r);
    return r;
}

}  // namespace sap
