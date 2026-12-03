#include "DataStore.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace sap {

namespace fs = std::filesystem;
using nlohmann::json;

DataStore::DataStore(std::string dataDir) : dir_(std::move(dataDir)) {
    std::error_code ec;
    fs::create_directories(dir_, ec);
    if (ec) throw std::runtime_error("Cannot create data directory '" + dir_ + "': " + ec.message());
    // Make sure all four files exist so the frontend never sees a missing file.
    for (const char* f : {"donors.json", "ngos.json", "matches.json", "routes.json"})
        if (!fs::exists(path(f))) writeJsonFile(f, json::array());
}

std::string DataStore::path(const std::string& fileName) const {
    return (fs::path(dir_) / fileName).string();
}

json DataStore::readJsonFile(const std::string& fileName, const json& fallback) const {
    std::ifstream in(path(fileName));
    if (!in) return fallback;
    try {
        json j;
        in >> j;
        return j;
    } catch (const json::exception& e) {
        // A corrupted file should not crash the server: log it and use the fallback.
        std::cerr << "[DataStore] Warning: " << fileName << " is not valid JSON (" << e.what()
                  << "); treating as empty.\n";
        return fallback;
    }
}

void DataStore::writeJsonFile(const std::string& fileName, const json& doc) const {
    const std::string target = path(fileName);
    const std::string tmp = target + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot write " + tmp);
        out << doc.dump(2) << '\n';
        if (!out) throw std::runtime_error("Failed while writing " + tmp);
    }
    std::error_code ec;
    fs::rename(tmp, target, ec);  // atomic replace on POSIX
    if (ec) {                     // Windows may refuse to rename over an existing file
        fs::remove(target, ec);
        fs::rename(tmp, target, ec);
        if (ec) throw std::runtime_error("Cannot replace " + target + ": " + ec.message());
    }
}

std::vector<Donor> DataStore::loadDonors() const {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<Donor> out;
    json arr = readJsonFile("donors.json", json::array());
    if (!arr.is_array()) return out;
    for (const auto& item : arr) {
        try {
            out.push_back(Donor::fromJson(item));
        } catch (const std::exception& e) {
            std::cerr << "[DataStore] Skipping invalid donor record: " << e.what() << '\n';
        }
    }
    return out;
}

std::vector<NGO> DataStore::loadNgos() const {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<NGO> out;
    json arr = readJsonFile("ngos.json", json::array());
    if (!arr.is_array()) return out;
    for (const auto& item : arr) {
        try {
            out.push_back(NGO::fromJson(item));
        } catch (const std::exception& e) {
            std::cerr << "[DataStore] Skipping invalid NGO record: " << e.what() << '\n';
        }
    }
    return out;
}

void DataStore::saveDonors(const std::vector<Donor>& donors) {
    std::lock_guard<std::mutex> lock(mu_);
    json arr = json::array();
    for (const auto& d : donors) arr.push_back(d.toJson());
    writeJsonFile("donors.json", arr);
}

void DataStore::saveNgos(const std::vector<NGO>& ngos) {
    std::lock_guard<std::mutex> lock(mu_);
    json arr = json::array();
    for (const auto& n : ngos) arr.push_back(n.toJson());
    writeJsonFile("ngos.json", arr);
}

Donor DataStore::addDonor(Donor d) {
    d.validate();
    auto all = loadDonors();
    int maxId = 0;
    for (const auto& x : all) maxId = std::max(maxId, x.id);
    d.id = maxId + 1;
    all.push_back(d);
    saveDonors(all);
    return d;
}

NGO DataStore::addNgo(NGO n) {
    n.validate();
    auto all = loadNgos();
    int maxId = 0;
    for (const auto& x : all) maxId = std::max(maxId, x.id);
    n.id = maxId + 1;
    all.push_back(n);
    saveNgos(all);
    return n;
}

json DataStore::loadDocument(const std::string& fileName, const json& fallback) const {
    std::lock_guard<std::mutex> lock(mu_);
    return readJsonFile(fileName, fallback);
}

void DataStore::saveDocument(const std::string& fileName, const json& doc) {
    std::lock_guard<std::mutex> lock(mu_);
    writeJsonFile(fileName, doc);
}

void DataStore::reset() {
    std::lock_guard<std::mutex> lock(mu_);
    for (const char* f : {"donors.json", "ngos.json", "matches.json", "routes.json"})
        writeJsonFile(f, json::array());
}

}  // namespace sap
