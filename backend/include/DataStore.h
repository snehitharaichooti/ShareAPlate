#pragma once
// ---------------------------------------------------------------------------
// DataStore — the project's only persistence layer: plain JSON files.
//
//   data/donors.json   array of Donor objects
//   data/ngos.json     array of NGO objects
//   data/matches.json  last matching result (written by /match)
//   data/routes.json   last routing result  (written by /route)
//
// Writes go to "<file>.tmp" first and are then renamed over the original,
// so a crash mid-write never leaves a half-written file behind.
// A mutex makes the store safe for the multi-threaded HTTP server.
// ---------------------------------------------------------------------------
#include <mutex>
#include <string>
#include <vector>

#include "Donor.h"
#include "NGO.h"
#include "json.hpp"

namespace sap {

class DataStore {
public:
    explicit DataStore(std::string dataDir);

    std::vector<Donor> loadDonors() const;
    std::vector<NGO> loadNgos() const;

    // Assigns the next free id, saves, and returns the stored object.
    Donor addDonor(Donor d);
    NGO addNgo(NGO n);

    void saveDonors(const std::vector<Donor>& donors);
    void saveNgos(const std::vector<NGO>& ngos);

    // Arbitrary JSON documents (matches.json, routes.json).
    nlohmann::json loadDocument(const std::string& fileName, const nlohmann::json& fallback) const;
    void saveDocument(const std::string& fileName, const nlohmann::json& doc);

    // Empties every data file.
    void reset();

    const std::string& dataDir() const { return dir_; }

private:
    std::string path(const std::string& fileName) const;
    nlohmann::json readJsonFile(const std::string& fileName, const nlohmann::json& fallback) const;
    void writeJsonFile(const std::string& fileName, const nlohmann::json& doc) const;

    std::string dir_;
    mutable std::mutex mu_;
};

}  // namespace sap
