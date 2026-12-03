#pragma once
// ---------------------------------------------------------------------------
// Optimizer — turns food distribution into a min-cost flow problem and
// evaluates the project's objective for ANY matching result.
//
// OBJECTIVE (all costs are per MEAL):
//   Total Cost = Travel Cost
//              + Wastage Penalty   × Wasted Quantity
//              + Expiry Risk Weight × Shelf-Life Risk
//              − Urgency Weight    × Urgency Bonus
//
//   travel cost of a meal sent d->n  = travelCostPerKm × distanceKm
//   shelf-life risk of that meal     = 1 / (1 + hours left on arrival)   (0..1]
//   urgency bonus of that meal       = urgency / 5                        (0.2..1]
//
// So the per-meal edge cost is
//   cost(d,n) = travel·km + expiryRisk·risk − urgency·(urgency/5)
// which is the specification's "distance + expiry_penalty × expiry_urgency"
// plus an urgency term so that, when food is scarce, hungrier NGOs win.
//
// FLOW NETWORK
//
//            cap = qty_d                  cap = acceptable_n
//   SOURCE ─────────────► donor d ─────────────────► NGO n ─────────► SINK
//                            │   cap = min(qty, acc)            ▲
//                            │   cost = cost(d,n)  [feasible]   │
//                            └──────────────────────────────────┘
//                               "waste" edge: cap = qty_d,
//                               cost = wastagePenalty
//
// Every available meal must reach the sink, either delivered to an NGO or
// through the waste edge. Min-cost flow therefore delivers a meal exactly
// when doing so is cheaper than the wastage penalty, and chooses WHERE to
// send it by distance, risk and urgency, while respecting donor quantity,
// NGO requirement and NGO storage capacity.
// ---------------------------------------------------------------------------
#include "Matcher.h"
#include "json.hpp"

namespace sap {

struct OptimizationWeights {
    double travelCostPerKm = 1.0;
    double wastagePenalty = 50.0;
    double expiryRiskWeight = 10.0;
    double urgencyWeight = 5.0;
    void validate() const;  // all weights must be >= 0
};

struct ObjectiveBreakdown {
    double travelCost = 0;
    double wastageCost = 0;
    double expiryRiskCost = 0;
    double urgencyBonus = 0;  // subtracted
    double total = 0;
    nlohmann::json toJson() const;
};

// 1 / (1 + hoursLeft). Treats non-positive shelf life as maximum risk 1.
double shelfLifeRisk(Minutes shelfLifeAtDelivery);

// Per-meal cost of sending food along a feasible pair.
double perMealCost(const Feasibility& f, const NGO& ngo, const OptimizationWeights& w);

// Evaluates the objective for any MatchResult (naive, greedy, HK, MCF).
// Spoiled shipments count as waste and still pay their travel cost.
ObjectiveBreakdown evaluateObjective(const Matcher& m, const MatchResult& r, const OptimizationWeights& w);

// Builds the network above and solves it with SPFA min-cost flow.
MatchResult optimizeMinCostFlow(const Matcher& m, const OptimizationWeights& w);

}  // namespace sap
