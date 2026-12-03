#include "Geo.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sap {

namespace {
constexpr double kPi = 3.14159265358979323846;
double toRad(double deg) { return deg * kPi / 180.0; }
}  // namespace

double haversineKm(const Location& a, const Location& b) {
    const double phi1 = toRad(a.lat), phi2 = toRad(b.lat);
    const double dPhi = toRad(b.lat - a.lat);
    const double dLambda = toRad(b.lon - a.lon);
    const double s1 = std::sin(dPhi / 2.0), s2 = std::sin(dLambda / 2.0);
    double h = s1 * s1 + std::cos(phi1) * std::cos(phi2) * s2 * s2;
    h = std::min(1.0, std::max(0.0, h));  // guard rounding error before sqrt
    return kEarthRadiusKm * 2.0 * std::atan2(std::sqrt(h), std::sqrt(1.0 - h));
}

double travelMinutes(double km, double speedKmh) {
    if (!(speedKmh > 0.0)) throw std::invalid_argument("Vehicle speed must be greater than 0 km/h");
    if (km < 0.0) throw std::invalid_argument("Distance cannot be negative");
    return km / speedKmh * 60.0;
}

}  // namespace sap
