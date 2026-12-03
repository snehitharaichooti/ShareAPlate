// ShareAPlate backend — REST API server.
//
// Usage: shareaplate_server [--port 8080] [--host 127.0.0.1] [--data <dir>]
//
// If --data is not given, the server looks for the project's data/ folder in
// the current directory and up to three parent directories, so it works when
// started from backend/, backend/build/ or backend/build/Release/ (Windows).
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#include "DataStore.h"
#include "Server.h"
#include "Service.h"
#include "httplib.h"

namespace fs = std::filesystem;

static std::string findDataDir() {
    fs::path p = fs::current_path();
    for (int up = 0; up <= 4; ++up) {
        if (fs::exists(p / "data" / "donors.json")) return (p / "data").string();
        if (!p.has_parent_path() || p.parent_path() == p) break;
        p = p.parent_path();
    }
    return (fs::current_path() / "data").string();  // will be created
}

int main(int argc, char** argv) {
    int port = 8080;
    std::string host = "127.0.0.1";
    std::string dataDir;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) { std::cerr << "Missing value after " << a << '\n'; std::exit(2); }
            return argv[++i];
        };
        if (a == "--port") port = std::stoi(next());
        else if (a == "--host") host = next();
        else if (a == "--data") dataDir = next();
        else if (a == "--help" || a == "-h") {
            std::cout << "Usage: shareaplate_server [--port 8080] [--host 127.0.0.1] [--data <dir>]\n";
            return 0;
        } else {
            std::cerr << "Unknown argument: " << a << '\n';
            return 2;
        }
    }
    if (dataDir.empty()) dataDir = findDataDir();

    try {
        sap::DataStore store(dataDir);
        sap::Service service(store);
        httplib::Server srv;
        sap::registerRoutes(srv, service);

        std::cout << "==============================================\n"
                  << " ShareAPlate backend\n"
                  << " Data directory : " << fs::absolute(dataDir).string() << '\n'
                  << " Donors / NGOs  : " << store.loadDonors().size() << " / " << store.loadNgos().size() << '\n'
                  << " Listening on   : http://" << host << ":" << port << '\n'
                  << " Press Ctrl+C to stop\n"
                  << "==============================================" << std::endl;
        if (!srv.listen(host, port)) {
            std::cerr << "Could not listen on " << host << ":" << port << " (port in use?)\n";
            return 1;
        }
    } catch (const std::exception& e) {
        std::cerr << "Fatal: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
