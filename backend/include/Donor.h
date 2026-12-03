#pragma once
// ---------------------------------------------------------------------------
// Donor — a restaurant, hostel, hotel, caterer or event that has surplus food.
//
// Units: quantity is in MEALS (one portion for one person).
// Times: ISO-8601 local strings, see TimeUtil.h.
//   expiry_time     -> food is unsafe to eat after this moment
//   pickup_deadline -> the donor can hand food over only until this moment
// ---------------------------------------------------------------------------
#include <string>

#include "FoodType.h"
#include "Location.h"
#include "TimeUtil.h"
#include "json.hpp"

namespace sap {

class Donor {
public:
    int id = 0;
    std::string name;
    Location location;
    FoodType foodType = FoodType::Veg;
    int quantity = 0;            // meals available
    std::string expiryTime;      // "YYYY-MM-DDTHH:MM"
    std::string pickupDeadline;  // "YYYY-MM-DDTHH:MM"

    Minutes expiryMinutes() const { return parseIsoMinutes(expiryTime); }
    Minutes pickupDeadlineMinutes() const { return parseIsoMinutes(pickupDeadline); }

    // Minutes of shelf life left at time `now` (negative if already expired).
    Minutes shelfLifeLeft(Minutes now) const { return expiryMinutes() - now; }
    bool isExpired(Minutes now) const { return shelfLifeLeft(now) <= 0; }

    // Throws std::invalid_argument describing the first problem found.
    void validate() const;

    nlohmann::json toJson() const;
    // Parses and validates. `id` in the JSON is optional (0 = not yet assigned).
    static Donor fromJson(const nlohmann::json& j);
};

}  // namespace sap
