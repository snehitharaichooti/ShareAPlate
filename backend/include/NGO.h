#pragma once
// ---------------------------------------------------------------------------
// NGO — a shelter, orphanage, old-age home or community kitchen receiving food.
//
// requiredQuantity : meals the NGO needs right now
// storageCapacity  : meals it can physically hold / serve before spoilage
// The NGO can usefully accept at most min(requiredQuantity, storageCapacity).
// urgency          : 1 (low) .. 5 (critical, e.g. no food for tonight)
// ---------------------------------------------------------------------------
#include <algorithm>
#include <string>

#include "FoodType.h"
#include "Location.h"
#include "json.hpp"

namespace sap {

class NGO {
public:
    int id = 0;
    std::string name;
    Location location;
    int requiredQuantity = 0;
    FoodPreference foodPreference = FoodPreference::Any;
    int storageCapacity = 0;
    int urgency = 1;

    int acceptableQuantity() const { return std::min(requiredQuantity, storageCapacity); }
    bool accepts(FoodType t) const { return isCompatible(t, foodPreference); }

    void validate() const;
    nlohmann::json toJson() const;
    static NGO fromJson(const nlohmann::json& j);
};

}  // namespace sap
