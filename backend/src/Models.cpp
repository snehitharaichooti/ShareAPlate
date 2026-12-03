// Implementation of Location, Donor and NGO: validation + JSON conversion.
#include <cmath>
#include <stdexcept>

#include "Donor.h"
#include "NGO.h"

namespace sap {

using nlohmann::json;

void validateLocation(const Location& loc, const std::string& who) {
    if (std::isnan(loc.lat) || std::isnan(loc.lon))
        throw std::invalid_argument(who + ": latitude/longitude must be numbers");
    if (loc.lat < -90.0 || loc.lat > 90.0)
        throw std::invalid_argument(who + ": latitude must be between -90 and 90");
    if (loc.lon < -180.0 || loc.lon > 180.0)
        throw std::invalid_argument(who + ": longitude must be between -180 and 180");
}

namespace {

// Fetch a required field of the expected JSON type, with a readable error.
const json& requireField(const json& j, const char* key) {
    if (!j.is_object()) throw std::invalid_argument("Request body must be a JSON object");
    auto it = j.find(key);
    if (it == j.end() || it->is_null())
        throw std::invalid_argument(std::string("Missing required field '") + key + "'");
    return *it;
}

double requireNumber(const json& j, const char* key) {
    const json& v = requireField(j, key);
    if (!v.is_number()) throw std::invalid_argument(std::string("Field '") + key + "' must be a number");
    return v.get<double>();
}

int requireInt(const json& j, const char* key) {
    double d = requireNumber(j, key);
    if (std::floor(d) != d) throw std::invalid_argument(std::string("Field '") + key + "' must be a whole number");
    if (d > 1e9 || d < -1e9) throw std::invalid_argument(std::string("Field '") + key + "' is out of range");
    return static_cast<int>(d);
}

std::string requireString(const json& j, const char* key) {
    const json& v = requireField(j, key);
    if (!v.is_string()) throw std::invalid_argument(std::string("Field '") + key + "' must be a string");
    return v.get<std::string>();
}

int optionalId(const json& j) {
    if (j.contains("id") && j["id"].is_number_integer()) return j["id"].get<int>();
    return 0;
}

std::string trim(const std::string& s) {
    auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

}  // namespace

// ----------------------------- Donor ---------------------------------------

void Donor::validate() const {
    if (trim(name).empty()) throw std::invalid_argument("Donor name must not be empty");
    validateLocation(location, "Donor '" + name + "'");
    if (quantity <= 0) throw std::invalid_argument("Donor quantity must be greater than 0");
    if (!isValidIso(expiryTime))
        throw std::invalid_argument("Donor expiry_time must be YYYY-MM-DDTHH:MM, got '" + expiryTime + "'");
    if (!isValidIso(pickupDeadline))
        throw std::invalid_argument("Donor pickup_deadline must be YYYY-MM-DDTHH:MM, got '" + pickupDeadline + "'");
    if (pickupDeadlineMinutes() > expiryMinutes())
        throw std::invalid_argument("Donor pickup_deadline cannot be after expiry_time");
}

json Donor::toJson() const {
    return json{{"id", id},
                {"name", name},
                {"lat", location.lat},
                {"lon", location.lon},
                {"food_type", toString(foodType)},
                {"quantity", quantity},
                {"expiry_time", expiryTime},
                {"pickup_deadline", pickupDeadline}};
}

Donor Donor::fromJson(const json& j) {
    Donor d;
    d.id = optionalId(j);
    d.name = trim(requireString(j, "name"));
    d.location.lat = requireNumber(j, "lat");
    d.location.lon = requireNumber(j, "lon");
    d.foodType = parseFoodType(requireString(j, "food_type"));
    d.quantity = requireInt(j, "quantity");
    // Normalise "2026-11-03 20:30" -> "2026-11-03T20:30" so storage is consistent.
    d.expiryTime = trim(requireString(j, "expiry_time"));
    d.pickupDeadline = trim(requireString(j, "pickup_deadline"));
    if (isValidIso(d.expiryTime)) d.expiryTime = formatIsoMinutes(parseIsoMinutes(d.expiryTime));
    if (isValidIso(d.pickupDeadline)) d.pickupDeadline = formatIsoMinutes(parseIsoMinutes(d.pickupDeadline));
    d.validate();
    return d;
}

// ------------------------------ NGO ----------------------------------------

void NGO::validate() const {
    if (trim(name).empty()) throw std::invalid_argument("NGO name must not be empty");
    validateLocation(location, "NGO '" + name + "'");
    if (requiredQuantity <= 0) throw std::invalid_argument("NGO required_quantity must be greater than 0");
    if (storageCapacity <= 0) throw std::invalid_argument("NGO storage_capacity must be greater than 0");
    if (urgency < 1 || urgency > 5) throw std::invalid_argument("NGO urgency must be between 1 and 5");
}

json NGO::toJson() const {
    return json{{"id", id},
                {"name", name},
                {"lat", location.lat},
                {"lon", location.lon},
                {"required_quantity", requiredQuantity},
                {"food_preference", toString(foodPreference)},
                {"storage_capacity", storageCapacity},
                {"urgency", urgency}};
}

NGO NGO::fromJson(const json& j) {
    NGO n;
    n.id = optionalId(j);
    n.name = trim(requireString(j, "name"));
    n.location.lat = requireNumber(j, "lat");
    n.location.lon = requireNumber(j, "lon");
    n.requiredQuantity = requireInt(j, "required_quantity");
    n.foodPreference = parseFoodPreference(requireString(j, "food_preference"));
    n.storageCapacity = requireInt(j, "storage_capacity");
    n.urgency = requireInt(j, "urgency");
    n.validate();
    return n;
}

}  // namespace sap
