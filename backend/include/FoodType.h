#pragma once
// ---------------------------------------------------------------------------
// Food categories and NGO preferences.
//
// Compatibility rule (used by every matching algorithm):
//   NGO preference "Veg"    accepts Veg food only
//   NGO preference "NonVeg" accepts NonVeg food only
//   NGO preference "Any"    accepts both
// ---------------------------------------------------------------------------
#include <string>

namespace sap {

enum class FoodType { Veg, NonVeg };
enum class FoodPreference { Veg, NonVeg, Any };

std::string toString(FoodType t);
std::string toString(FoodPreference p);

// Accept a few spellings ("veg", "Vegetarian", "non-veg", "NonVeg", ...).
// Throw std::invalid_argument for anything else.
FoodType parseFoodType(const std::string& s);
FoodPreference parseFoodPreference(const std::string& s);

bool isCompatible(FoodType food, FoodPreference pref);

}  // namespace sap
