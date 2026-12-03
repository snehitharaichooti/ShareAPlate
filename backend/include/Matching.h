#pragma once
// ---------------------------------------------------------------------------
// Shared types for all matching algorithms (Greedy, Hopcroft-Karp, Naive,
// and Min-Cost Flow in Phase 4).
// ---------------------------------------------------------------------------
#include <string>
#include <vector>

#include "Donor.h"
#include "NGO.h"
#include "TimeUtil.h"
#include "json.hpp"

namespace sap {

// Everything a matcher needs to know about the world.
struct MatchContext {
    std::vector<Donor> donors;
    std::vector<NGO> ngos;
    // distKm[d][n] = road distance (km) from donor d to NGO n, normally taken
    // from the Dijkstra distance matrix. Must be donors.size() x ngos.size().
    std::vector<std::vector<double>> distKm;

    Minutes now = 0;                // "current time" for expiry checks
    double speedKmh = 25.0;         // average urban vehicle speed
    double maxDistanceKm = 25.0;    // pairs farther apart are never matched
    double pickupLeadMinutes = 10;  // dispatch + loading time before driving
    // Optional: road km from the vehicle depot to each donor (from Dijkstra).
    // When given, a vehicle reaches donor d at now + lead + travel(depotKm[d]).
    // Empty = vehicles are assumed to be at the donor already.
    std::vector<double> depotKm;

    void validate() const;  // throws std::invalid_argument on inconsistent input
};

// Result of checking whether donor d may serve NGO n.
struct Feasibility {
    bool ok = false;
    std::string reason;             // human-readable explanation
    double distanceKm = 0;
    double travelMinutes = 0;
    Minutes pickupTime = 0;         // now + lead + depot->donor travel
    Minutes deliveryTime = 0;       // pickupTime + travel
    Minutes shelfLifeAtDelivery = 0;// expiry - deliveryTime (minutes)
};

// One shipment of food from one donor to one NGO.
struct Allocation {
    int donorIndex = -1, ngoIndex = -1;
    int donorId = 0, ngoId = 0;
    std::string donorName, ngoName;
    int quantity = 0;               // meals
    double distanceKm = 0;
    double travelMinutes = 0;
    Minutes shelfLifeAtDelivery = 0;
    bool spoiled = false;           // only the naive baseline can produce this
    double score = 0;               // algorithm-specific priority / cost
    std::string explanation;
};

struct MatchResult {
    std::string algorithm;
    std::vector<Allocation> allocations;

    int totalAvailable = 0;     // sum of donor quantities that are not already expired
    int totalExpiredAtStart = 0;// food that was already expired before matching
    int totalDelivered = 0;     // meals that arrive fresh
    int totalSpoiled = 0;       // meals delivered after expiry (naive only)
    int totalWasted = 0;        // available - delivered (left over or spoiled)
    int totalDemand = 0;        // sum of NGO acceptable quantities
    int unmetDemand = 0;
    double totalDistanceKm = 0; // sum of distances over all shipments
    double mealKm = 0;          // sum of quantity x distance
    int matchedPairs = 0;       // number of allocations that delivered fresh food
    std::vector<std::string> notes;

    // Fills the totals from `allocations` + context. Call after allocating.
    void computeTotals(const MatchContext& ctx);
    nlohmann::json toJson() const;
};

}  // namespace sap
