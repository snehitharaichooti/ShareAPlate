#pragma once
// A geographic point in decimal degrees (WGS-84).
#include <string>

namespace sap {

struct Location {
    double lat = 0.0;  // -90  .. 90
    double lon = 0.0;  // -180 .. 180
};

// Throws std::invalid_argument if lat/lon are outside the valid range or NaN.
void validateLocation(const Location& loc, const std::string& who);

}  // namespace sap
