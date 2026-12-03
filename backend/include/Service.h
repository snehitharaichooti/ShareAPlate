#pragma once
// ---------------------------------------------------------------------------
// Service — the application logic behind every REST endpoint.
//
// Kept separate from the HTTP layer (Server.cpp) so it can be unit-tested
// without opening sockets. Every method takes the parsed JSON request body
// and returns the JSON "data" payload, or throws:
//   ApiError(status, msg)    -> that HTTP status
//   std::invalid_argument    -> 400 Bad Request (validation)
//   anything else            -> 500 Internal Server Error
//
// PIPELINE used by /match and /route
//   donors + NGOs + depot ──► Graph (k-nearest, Haversine × road factor)
//                         ──► Dijkstra all-pairs distance matrix
//   /match : Matcher (naive, greedy, Hopcroft-Karp) + Min-Cost Flow
//            -> chosen result saved to data/matches.json
//   /route : allocations from matches.json -> RoutePlanner (NN + 2-opt)
//            -> saved to data/routes.json
// ---------------------------------------------------------------------------
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include "DataStore.h"
#include "Graph.h"
#include "json.hpp"

namespace sap {

struct ApiError : std::runtime_error {
    int status;
    ApiError(int s, const std::string& msg) : std::runtime_error(msg), status(s) {}
};

// Gandhipuram, Coimbatore — default vehicle depot.
constexpr double kDefaultDepotLat = 11.0168;
constexpr double kDefaultDepotLon = 76.9558;
constexpr int kMaxEntities = 1500;  // donors + NGOs; keeps all-pairs Dijkstra fast

class Service {
public:
    explicit Service(DataStore& store) : store_(store) {}

    nlohmann::json health() const;
    nlohmann::json addDonor(const nlohmann::json& body);
    nlohmann::json addNgo(const nlohmann::json& body);
    nlohmann::json listDonors() const;
    nlohmann::json listNgos() const;
    nlohmann::json match(const nlohmann::json& body);
    nlohmann::json route(const nlohmann::json& body);
    nlohmann::json stats() const;
    nlohmann::json reset();

private:
    struct Network {
        Graph graph;
        DistanceMatrix matrix;
        int depot = 0;
        std::vector<int> donorNode, ngoNode;  // graph node of each donor / NGO
    };
    static Network buildNetwork(const std::vector<Donor>& donors, const std::vector<NGO>& ngos,
                                const Location& depot, int k, double roadFactor);

    DataStore& store_;
    std::mutex runMu_;  // one optimisation run at a time
};

}  // namespace sap
