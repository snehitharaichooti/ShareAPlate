// Phase 6 tests: Service logic + real HTTP requests against a running server.
#include <filesystem>
#include <thread>

#include "Server.h"
#include "Service.h"
#include "TestFramework.h"
#include "httplib.h"

using namespace sap;
using nlohmann::json;
namespace fs = std::filesystem;

static fs::path freshDir(const std::string& name) {
    fs::path dir = fs::temp_directory_path() / name;
    fs::remove_all(dir);
    return dir;
}

// Coimbatore-ish sample data. Times are relative to a fixed "now".
static const std::string NOW = "2026-11-03T18:00";

static void seed(Service& s) {
    s.addDonor({{"name", "Annapoorna RS Puram"}, {"lat", 11.0089}, {"lon", 76.9497}, {"food_type", "Veg"},
                {"quantity", 120}, {"expiry_time", "2026-11-03T23:00"}, {"pickup_deadline", "2026-11-03T21:00"}});
    s.addDonor({{"name", "PSG Hostel Mess"}, {"lat", 11.0247}, {"lon", 77.0028}, {"food_type", "Veg"},
                {"quantity", 80}, {"expiry_time", "2026-11-03T22:00"}, {"pickup_deadline", "2026-11-03T20:30"}});
    s.addDonor({{"name", "Hotel Junior Kuppanna"}, {"lat", 11.0062}, {"lon", 76.9628}, {"food_type", "NonVeg"},
                {"quantity", 60}, {"expiry_time", "2026-11-03T21:30"}, {"pickup_deadline", "2026-11-03T20:00"}});
    s.addDonor({{"name", "Old Banquet Leftovers"}, {"lat", 11.0300}, {"lon", 76.9400}, {"food_type", "Veg"},
                {"quantity", 40}, {"expiry_time", "2026-11-03T17:00"}, {"pickup_deadline", "2026-11-03T16:00"}});
    s.addNgo({{"name", "Ukkadam Shelter"}, {"lat", 10.9925}, {"lon", 76.9614}, {"required_quantity", 100},
              {"food_preference", "Any"}, {"storage_capacity", 120}, {"urgency", 5}});
    s.addNgo({{"name", "Peelamedu Orphanage"}, {"lat", 11.0258}, {"lon", 77.0157}, {"required_quantity", 70},
              {"food_preference", "Veg"}, {"storage_capacity", 60}, {"urgency", 4}});
    s.addNgo({{"name", "Saibaba Colony Elders Home"}, {"lat", 11.0236}, {"lon", 76.9447}, {"required_quantity", 50},
              {"food_preference", "Veg"}, {"storage_capacity", 80}, {"urgency", 2}});
}

// ============================ Service level ================================
TEST(service_register_and_list) {
    fs::path dir = freshDir("sap_api_list");
    DataStore store(dir.string());
    Service s(store);
    json d = s.addDonor({{"name", "A"}, {"lat", 11.0}, {"lon", 77.0}, {"food_type", "veg"}, {"quantity", 10},
                         {"expiry_time", "2026-11-03T23:00"}, {"pickup_deadline", "2026-11-03 22:00"}});
    CHECK_EQ(d["id"].get<int>(), 1);
    CHECK_EQ(d["pickup_deadline"].get<std::string>(), std::string("2026-11-03T22:00"));  // normalised
    CHECK_EQ(s.listDonors().size(), size_t(1));
    CHECK_EQ(s.listNgos().size(), size_t(0));
    CHECK_THROWS(s.addDonor({{"name", "bad"}}));
    CHECK_THROWS(s.addNgo({{"name", "N"}, {"lat", 11}, {"lon", 77}, {"required_quantity", 5},
                           {"food_preference", "Any"}, {"storage_capacity", 5}, {"urgency", 9}}));
    fs::remove_all(dir);
}

TEST(service_match_on_empty_data_is_a_clear_error) {
    fs::path dir = freshDir("sap_api_empty");
    DataStore store(dir.string());
    Service s(store);
    bool got400 = false;
    try { s.match(json::object()); } catch (const ApiError& e) { got400 = e.status == 400; }
    CHECK(got400);
    bool got409 = false;
    try { s.route(json::object()); } catch (const ApiError& e) { got409 = e.status == 409; }
    CHECK(got409);
    json st = s.stats();
    CHECK_EQ(st["total_donors"].get<int>(), 0);
    CHECK(!st["has_match"].get<bool>());
    fs::remove_all(dir);
}

TEST(service_full_pipeline_match_route_stats) {
    fs::path dir = freshDir("sap_api_pipeline");
    DataStore store(dir.string());
    Service s(store);
    seed(s);

    json m = s.match({{"now", NOW}, {"algorithm", "min_cost_flow"}});
    CHECK_EQ(m["algorithm"].get<std::string>(), std::string("min_cost_flow"));
    CHECK_EQ(m["comparison"].size(), size_t(4));
    CHECK_EQ(m["summary"]["total_expired_at_start"].get<int>(), 40);  // old banquet food
    CHECK(m["summary"]["total_delivered"].get<int>() > 0);
    CHECK(!m["allocations"].empty());
    CHECK(m["allocations"][0].contains("donor_lat"));
    // MCF objective is the lowest of all four.
    double mcf = 0, others = 1e18;
    for (const auto& row : m["comparison"]) {
        double t = row["objective"]["total_cost"].get<double>();
        if (row["algorithm"] == "min_cost_flow") mcf = t; else others = std::min(others, t);
    }
    CHECK(mcf <= others + 1e-6);
    CHECK(fs::exists(dir / "matches.json"));

    json r = s.route({{"vehicles", 2}, {"vehicle_capacity", 150}});
    CHECK_EQ(r["routes"].size(), size_t(2));
    int delivered = 0;
    for (const auto& v : r["routes"]) delivered += v["meals_delivered"].get<int>();
    CHECK_EQ(delivered, m["summary"]["total_delivered"].get<int>());
    CHECK(r["summary"]["distance_saved_km"].get<double>() >= -1e-9);
    CHECK(r["routes"][0]["path"].size() >= 1);

    json st = s.stats();
    CHECK_EQ(st["total_donors"].get<int>(), 4);
    CHECK_EQ(st["total_ngos"].get<int>(), 3);
    CHECK_EQ(st["total_food_available"].get<int>(), 300);
    CHECK(st["has_match"].get<bool>());
    CHECK(st["has_routes"].get<bool>());
    CHECK_EQ(st["total_food_donated"].get<int>(), m["summary"]["total_delivered"].get<int>());
    CHECK(st["matching_efficiency_pct"].get<double>() > 0);

    // Re-matching clears stale routes.
    s.match({{"now", NOW}, {"algorithm", "greedy"}});
    CHECK(!s.stats()["has_routes"].get<bool>());

    s.reset();
    CHECK_EQ(s.stats()["total_donors"].get<int>(), 0);
    fs::remove_all(dir);
}

TEST(service_parameter_validation) {
    fs::path dir = freshDir("sap_api_params");
    DataStore store(dir.string());
    Service s(store);
    seed(s);
    CHECK_THROWS(s.match({{"algorithm", "magic"}}));
    CHECK_THROWS(s.match({{"speed_kmh", -5}}));
    CHECK_THROWS(s.match({{"k_neighbours", 2.5}}));
    CHECK_THROWS(s.match({{"now", "yesterday"}}));
    CHECK_THROWS(s.match({{"weights", {{"wastage_penalty", -1}}}}));
    CHECK_THROWS(s.match({{"depot", {{"lat", 200}}}}));
    s.match({{"now", NOW}});
    CHECK_THROWS(s.route({{"vehicles", 0}}));
    CHECK_THROWS(s.route({{"vehicle_capacity", "lots"}}));
    fs::remove_all(dir);
}

TEST(service_route_detects_changed_data) {
    fs::path dir = freshDir("sap_api_changed");
    DataStore store(dir.string());
    Service s(store);
    seed(s);
    s.match({{"now", NOW}});
    store.saveDonors({});  // donors vanish after matching
    bool got409 = false;
    try { s.route(json::object()); } catch (const ApiError& e) { got409 = e.status == 409; }
    CHECK(got409);
    fs::remove_all(dir);
}

// ============================ Real HTTP ====================================
TEST(http_end_to_end) {
    fs::path dir = freshDir("sap_api_http");
    DataStore store(dir.string());
    Service service(store);
    httplib::Server srv;
    registerRoutes(srv, service);
    srv.set_logger([](const httplib::Request&, const httplib::Response&) {});  // keep test output clean
    int port = srv.bind_to_any_port("127.0.0.1");
    CHECK(port > 0);
    std::thread th([&] { srv.listen_after_bind(); });
    srv.wait_until_ready();

    httplib::Client cli("127.0.0.1", port);
    cli.set_read_timeout(30, 0);

    auto health = cli.Get("/health");
    CHECK(health && health->status == 200);

    auto created = cli.Post("/donor",
                            json{{"name", "Test Donor"}, {"lat", 11.0}, {"lon", 76.96}, {"food_type", "Veg"},
                                 {"quantity", 50}, {"expiry_time", "2026-11-03T23:00"},
                                 {"pickup_deadline", "2026-11-03T21:00"}}.dump(), "application/json");
    CHECK(created && created->status == 201);
    CHECK(json::parse(created->body)["ok"].get<bool>());

    auto badJson = cli.Post("/donor", "{not json", "application/json");
    CHECK(badJson && badJson->status == 400);
    CHECK(!json::parse(badJson->body)["ok"].get<bool>());

    auto invalid = cli.Post("/ngo", json{{"name", "X"}}.dump(), "application/json");
    CHECK(invalid && invalid->status == 400);
    CHECK(json::parse(invalid->body)["error"].get<std::string>().find("Missing") != std::string::npos);

    auto ngo = cli.Post("/ngo",
                        json{{"name", "Test NGO"}, {"lat", 11.01}, {"lon", 76.97}, {"required_quantity", 40},
                             {"food_preference", "Any"}, {"storage_capacity", 40}, {"urgency", 3}}.dump(),
                        "application/json");
    CHECK(ngo && ngo->status == 201);

    auto donors = cli.Get("/donors");
    CHECK(donors && json::parse(donors->body)["data"].size() == 1);
    auto ngos = cli.Get("/ngos");
    CHECK(ngos && json::parse(ngos->body)["data"].size() == 1);

    auto earlyRoute = cli.Post("/route", "{}", "application/json");
    CHECK(earlyRoute && earlyRoute->status == 409);

    auto match = cli.Post("/match", json{{"now", NOW}}.dump(), "application/json");
    CHECK(match && match->status == 200);
    CHECK_EQ(json::parse(match->body)["data"]["summary"]["total_delivered"].get<int>(), 40);

    auto route = cli.Post("/route", json{{"vehicles", 1}}.dump(), "application/json");
    CHECK(route && route->status == 200);

    auto stats = cli.Get("/stats");
    CHECK(stats && stats->status == 200);
    CHECK_EQ(json::parse(stats->body)["data"]["total_food_donated"].get<int>(), 40);

    auto notFound = cli.Get("/nope");
    CHECK(notFound && notFound->status == 404);

    auto reset = cli.Post("/reset", "", "application/json");
    CHECK(reset && reset->status == 200);
    auto after = cli.Get("/donors");
    CHECK(after && json::parse(after->body)["data"].empty());

    srv.stop();
    th.join();
    fs::remove_all(dir);
}

int main() { return sap_test::runAll(); }
