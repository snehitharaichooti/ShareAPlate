#include "FoodType.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace sap {

namespace {
// Lower-case and strip spaces, '-' and '_' so "Non-Veg", "non veg", "NonVeg" all match.
std::string normalise(const std::string& s) {
    std::string out;
    for (char c : s)
        if (!std::isspace(static_cast<unsigned char>(c)) && c != '-' && c != '_')
            out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
}  // namespace

std::string toString(FoodType t) { return t == FoodType::Veg ? "Veg" : "NonVeg"; }

std::string toString(FoodPreference p) {
    switch (p) {
        case FoodPreference::Veg: return "Veg";
        case FoodPreference::NonVeg: return "NonVeg";
        default: return "Any";
    }
}

FoodType parseFoodType(const std::string& s) {
    std::string n = normalise(s);
    if (n == "veg" || n == "vegetarian") return FoodType::Veg;
    if (n == "nonveg" || n == "nonvegetarian") return FoodType::NonVeg;
    throw std::invalid_argument("food_type must be 'Veg' or 'NonVeg', got '" + s + "'");
}

FoodPreference parseFoodPreference(const std::string& s) {
    std::string n = normalise(s);
    if (n == "veg" || n == "vegetarian") return FoodPreference::Veg;
    if (n == "nonveg" || n == "nonvegetarian") return FoodPreference::NonVeg;
    if (n == "any" || n == "both") return FoodPreference::Any;
    throw std::invalid_argument("food_preference must be 'Veg', 'NonVeg' or 'Any', got '" + s + "'");
}

bool isCompatible(FoodType food, FoodPreference pref) {
    if (pref == FoodPreference::Any) return true;
    return (food == FoodType::Veg && pref == FoodPreference::Veg) ||
           (food == FoodType::NonVeg && pref == FoodPreference::NonVeg);
}

}  // namespace sap
