// Phase 1 tests: time parsing, food compatibility, model validation, JSON storage.
#include <filesystem>
#include <fstream>

#include "DataStore.h"
#include "TestFramework.h"

using namespace sap;
using nlohmann::json;

static json sampleDonorJson() {
    return json{{"name", "Annapoorna Gowrishankar"}, {"lat", 11.0168}, {"lon", 76.9558},
                {"food_type", "Veg"},              {"quantity", 120},
                {"expiry_time", "2026-11-03T23:00"}, {"pickup_deadline", "2026-11-03T21:30"}};
}

static json sampleNgoJson() {
    return json{{"name", "Coimbatore Old Age Home"}, {"lat", 11.0045}, {"lon", 76.9616},
                {"required_quantity", 80},           {"food_preference", "Any"},
                {"storage_capacity", 60},            {"urgency", 4}};
}

// ---------------- TimeUtil ----------------
TEST(time_parse_and_format_roundtrip) {
    Minutes m = parseIsoMinutes("2026-11-03T21:30");
    CHECK_EQ(formatIsoMinutes(m), std::string("2026-11-03T21:30"));
    CHECK_EQ(parseIsoMinutes("1970-01-01T00:00"), Minutes(0));
    CHECK_EQ(parseIsoMinutes("1970-01-02T01:01"), Minutes(1440 + 61));
}

TEST(time_accepts_space_and_seconds) {
    CHECK_EQ(parseIsoMinutes("2026-11-03 21:30"), parseIsoMinutes("2026-11-03T21:30"));
    CHECK_EQ(parseIsoMinutes("2026-11-03T21:30:45"), parseIsoMinutes("2026-11-03T21:30"));
}

TEST(time_difference_across_midnight_and_leap_day) {
    CHECK_EQ(parseIsoMinutes("2026-11-04T01:00") - parseIsoMinutes("2026-11-03T23:00"), Minutes(120));
    CHECK_EQ(parseIsoMinutes("2028-03-01T00:00") - parseIsoMinutes("2028-02-28T00:00"), Minutes(2 * 1440));
}

TEST(time_rejects_invalid) {
    CHECK_THROWS(parseIsoMinutes(""));
    CHECK_THROWS(parseIsoMinutes("tomorrow"));
    CHECK_THROWS(parseIsoMinutes("2026-13-01T10:00"));
    CHECK_THROWS(parseIsoMinutes("2026-02-30T10:00"));
    CHECK_THROWS(parseIsoMinutes("2026-11-03T24:00"));
    CHECK(!isValidIso("2026/11/03 10:00"));
}

// ---------------- FoodType ----------------
TEST(food_type_parsing_is_lenient_but_strict_on_unknown) {
    CHECK(parseFoodType("veg") == FoodType::Veg);
    CHECK(parseFoodType("Vegetarian") == FoodType::Veg);
    CHECK(parseFoodType("Non-Veg") == FoodType::NonVeg);
    CHECK(parseFoodType("non vegetarian") == FoodType::NonVeg);
    CHECK_THROWS(parseFoodType("vegan"));
    CHECK(parseFoodPreference("any") == FoodPreference::Any);
    CHECK_THROWS(parseFoodPreference("halal"));
}

TEST(food_compatibility_rules) {
    CHECK(isCompatible(FoodType::Veg, FoodPreference::Veg));
    CHECK(isCompatible(FoodType::Veg, FoodPreference::Any));
    CHECK(isCompatible(FoodType::NonVeg, FoodPreference::Any));
    CHECK(isCompatible(FoodType::NonVeg, FoodPreference::NonVeg));
    CHECK(!isCompatible(FoodType::NonVeg, FoodPreference::Veg));
    CHECK(!isCompatible(FoodType::Veg, FoodPreference::NonVeg));
}

// ---------------- Donor ----------------
TEST(donor_from_json_valid) {
    Donor d = Donor::fromJson(sampleDonorJson());
    CHECK_EQ(d.name, std::string("Annapoorna Gowrishankar"));
    CHECK_EQ(d.quantity, 120);
    CHECK(d.foodType == FoodType::Veg);
    Minutes now = parseIsoMinutes("2026-11-03T20:00");
    CHECK_EQ(d.shelfLifeLeft(now), Minutes(180));
    CHECK(!d.isExpired(now));
    CHECK(d.isExpired(parseIsoMinutes("2026-11-03T23:00")));
}

TEST(donor_json_roundtrip) {
    Donor d = Donor::fromJson(sampleDonorJson());
    d.id = 7;
    Donor e = Donor::fromJson(d.toJson());
    CHECK_EQ(e.id, 7);
    CHECK_EQ(e.expiryTime, d.expiryTime);
    CHECK_NEAR(e.location.lat, d.location.lat, 1e-12);
}

TEST(donor_validation_errors) {
    auto bad = [](const char* key, json value) {
        json j = sampleDonorJson();
        j[key] = value;
        return j;
    };
    CHECK_THROWS(Donor::fromJson(bad("name", "   ")));
    CHECK_THROWS(Donor::fromJson(bad("quantity", 0)));
    CHECK_THROWS(Donor::fromJson(bad("quantity", -5)));
    CHECK_THROWS(Donor::fromJson(bad("quantity", 2.5)));
    CHECK_THROWS(Donor::fromJson(bad("quantity", "100")));
    CHECK_THROWS(Donor::fromJson(bad("lat", 95.0)));
    CHECK_THROWS(Donor::fromJson(bad("lon", -200.0)));
    CHECK_THROWS(Donor::fromJson(bad("food_type", "vegan")));
    CHECK_THROWS(Donor::fromJson(bad("expiry_time", "soon")));
    // Pickup after expiry is nonsensical.
    CHECK_THROWS(Donor::fromJson(bad("pickup_deadline", "2026-11-04T01:00")));
    json missing = sampleDonorJson();
    missing.erase("lat");
    CHECK_THROWS(Donor::fromJson(missing));
    CHECK_THROWS(Donor::fromJson(json::array()));
}

// ---------------- NGO ----------------
TEST(ngo_from_json_and_acceptable_quantity) {
    NGO n = NGO::fromJson(sampleNgoJson());
    CHECK_EQ(n.acceptableQuantity(), 60);  // limited by storage, not requirement
    CHECK(n.accepts(FoodType::NonVeg));
    CHECK_EQ(n.urgency, 4);
}

TEST(ngo_validation_errors) {
    auto bad = [](const char* key, json value) {
        json j = sampleNgoJson();
        j[key] = value;
        return j;
    };
    CHECK_THROWS(NGO::fromJson(bad("urgency", 0)));
    CHECK_THROWS(NGO::fromJson(bad("urgency", 6)));
    CHECK_THROWS(NGO::fromJson(bad("required_quantity", 0)));
    CHECK_THROWS(NGO::fromJson(bad("storage_capacity", -1)));
    CHECK_THROWS(NGO::fromJson(bad("food_preference", "vegan")));
}

// ---------------- DataStore ----------------
TEST(datastore_add_load_reset) {
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() / "shareaplate_test_store";
    fs::remove_all(dir);
    DataStore store(dir.string());

    CHECK_EQ(store.loadDonors().size(), size_t(0));  // empty dataset
    Donor a = store.addDonor(Donor::fromJson(sampleDonorJson()));
    Donor b = store.addDonor(Donor::fromJson(sampleDonorJson()));
    CHECK_EQ(a.id, 1);
    CHECK_EQ(b.id, 2);
    NGO n = store.addNgo(NGO::fromJson(sampleNgoJson()));
    CHECK_EQ(n.id, 1);

    // A fresh store over the same directory sees the persisted data.
    DataStore reopened(dir.string());
    CHECK_EQ(reopened.loadDonors().size(), size_t(2));
    CHECK_EQ(reopened.loadNgos().size(), size_t(1));

    reopened.reset();
    CHECK_EQ(reopened.loadDonors().size(), size_t(0));
    CHECK_EQ(reopened.loadNgos().size(), size_t(0));
    fs::remove_all(dir);
}

TEST(datastore_survives_corrupted_file) {
    namespace fs = std::filesystem;
    fs::path dir = fs::temp_directory_path() / "shareaplate_test_corrupt";
    fs::remove_all(dir);
    fs::create_directories(dir);
    { std::ofstream(dir / "donors.json") << "{ this is not json"; }
    DataStore store(dir.string());
    CHECK_EQ(store.loadDonors().size(), size_t(0));  // no crash, treated as empty
    fs::remove_all(dir);
}

int main() { return sap_test::runAll(); }
