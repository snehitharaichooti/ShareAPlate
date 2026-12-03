#pragma once
// ---------------------------------------------------------------------------
// Geo — great-circle (Haversine) distance and travel-time estimates.
//
// Haversine formula, for two points (φ1,λ1) and (φ2,λ2) in radians:
//     a = sin²(Δφ/2) + cos φ1 · cos φ2 · sin²(Δλ/2)
//     c = 2 · atan2(√a, √(1−a))
//     d = R · c                (R = mean Earth radius = 6371.0088 km)
// It is the straight "as the crow flies" distance over the Earth's surface.
// ---------------------------------------------------------------------------
#include "Location.h"

namespace sap {

constexpr double kEarthRadiusKm = 6371.0088;

// Great-circle distance in kilometres.
double haversineKm(const Location& a, const Location& b);

// Minutes needed to drive `km` at `speedKmh`. Throws if speed <= 0.
double travelMinutes(double km, double speedKmh);

}  // namespace sap
