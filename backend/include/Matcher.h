#pragma once
// ---------------------------------------------------------------------------
// Matcher — decides which donor sends how much food to which NGO.
//
// FEASIBILITY (shared by all algorithms). Donor d may serve NGO n only if:
//   1. Food type is compatible with the NGO's preference.
//   2. Road distance d->n  <=  maxDistanceKm.
//   3. The food is not already expired at `now`.
//   4. A vehicle can reach the donor before its pickup deadline:
//        pickupTime = now + pickupLeadMinutes + travel(depot -> donor)
//                   <= pickupDeadline
//   5. The food is still fresh on arrival:
//        deliveryTime = pickupTime + travelMinutes(distance)  <  expiryTime
//
// ALGORITHMS
//   naive()        Baseline: first-come-first-served in registration order,
//                  only checks food type, room and the service radius;
//                  ignores urgency, expiry and nearness. Used for comparison.
//   greedy()       Priority-queue greedy (see below).
//   hopcroftKarp() Maximum number of one-to-one donor<->NGO pairs.
//   (Min-Cost Flow is in MinCostFlow.h, Phase 4.)
//
// GREEDY PRIORITY of a feasible pair (higher = served first):
//   expiryScore   = 1 / (1 + hoursOfShelfLifeLeftAtDelivery)   in (0, 1]
//   urgencyScore  = ngo.urgency / 5                              in [0.2, 1]
//   distanceScore = distanceKm / maxDistanceKm                   in [0, 1]
//   priority = wExpiry·expiryScore + wUrgency·urgencyScore − wDistance·distanceScore
// Food about to expire and hungry NGOs come first; among similar pairs the
// nearer one wins. Each popped pair ships min(donor left, NGO room left).
// ---------------------------------------------------------------------------
#include <vector>

#include "Matching.h"

namespace sap {

struct GreedyWeights {
    double expiry = 1.0;
    double urgency = 1.0;
    double distance = 0.5;
};

class Matcher {
public:
    explicit Matcher(MatchContext ctx);

    const MatchContext& context() const { return ctx_; }

    Feasibility checkPair(int donorIndex, int ngoIndex) const;
    // All feasible (donor, ngo) index pairs.
    std::vector<std::pair<int, int>> feasiblePairs() const;

    MatchResult naive() const;
    MatchResult greedy(const GreedyWeights& w = {}) const;
    MatchResult hopcroftKarp() const;

    // Appends a note for every donor whose food was not (fully) delivered,
    // explaining why (expired, no feasible NGO, or all NGOs full).
    void addUnmatchedNotes(MatchResult& r) const;

    // Greedy priority formula, exposed for testing/explanations.
    static double greedyPriority(const Feasibility& f, const NGO& ngo, double maxDistanceKm,
                                 const GreedyWeights& w);

private:
    Allocation makeAllocation(int d, int n, int qty, const Feasibility& f) const;

    MatchContext ctx_;
};

}  // namespace sap
