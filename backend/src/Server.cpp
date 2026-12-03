#include "Server.h"

#include <functional>
#include <iostream>

#include "httplib.h"

namespace sap {

using nlohmann::json;

namespace {

void sendJson(httplib::Response& res, int status, const json& body) {
    res.status = status;
    res.set_content(body.dump(), "application/json");
}

json parseBody(const httplib::Request& req) {
    if (req.body.empty()) return json::object();
    return json::parse(req.body);  // throws json::parse_error -> 400
}

// Wraps a handler with uniform JSON success/error responses and logging.
httplib::Server::Handler wrap(std::function<json(const json&)> fn, int okStatus = 200) {
    return [fn, okStatus](const httplib::Request& req, httplib::Response& res) {
        try {
            json data = fn(parseBody(req));
            sendJson(res, okStatus, json{{"ok", true}, {"data", data}});
        } catch (const json::parse_error& e) {
            sendJson(res, 400, json{{"ok", false}, {"error", std::string("Request body is not valid JSON: ") + e.what()}});
        } catch (const ApiError& e) {
            sendJson(res, e.status, json{{"ok", false}, {"error", e.what()}});
        } catch (const std::invalid_argument& e) {
            sendJson(res, 400, json{{"ok", false}, {"error", e.what()}});
        } catch (const std::out_of_range& e) {
            sendJson(res, 400, json{{"ok", false}, {"error", e.what()}});
        } catch (const std::exception& e) {
            std::cerr << "[server] internal error on " << req.method << " " << req.path << ": " << e.what() << '\n';
            sendJson(res, 500, json{{"ok", false}, {"error", std::string("Internal server error: ") + e.what()}});
        }
    };
}

}  // namespace

void registerRoutes(httplib::Server& srv, Service& s) {
    // Allow browser-based clients (Streamlit itself calls from Python, so this is optional).
    srv.set_default_headers({{"Access-Control-Allow-Origin", "*"},
                             {"Access-Control-Allow-Headers", "Content-Type"},
                             {"Access-Control-Allow-Methods", "GET, POST, OPTIONS"}});
    srv.Options(R"(.*)", [](const httplib::Request&, httplib::Response& res) { res.status = 204; });

    srv.Get("/health", wrap([&s](const json&) { return s.health(); }));
    srv.Get("/", wrap([&s](const json&) { return s.health(); }));
    srv.Post("/donor", wrap([&s](const json& b) { return s.addDonor(b); }, 201));
    srv.Post("/ngo", wrap([&s](const json& b) { return s.addNgo(b); }, 201));
    srv.Get("/donors", wrap([&s](const json&) { return s.listDonors(); }));
    srv.Get("/ngos", wrap([&s](const json&) { return s.listNgos(); }));
    srv.Post("/match", wrap([&s](const json& b) { return s.match(b); }));
    srv.Post("/route", wrap([&s](const json& b) { return s.route(b); }));
    srv.Get("/stats", wrap([&s](const json&) { return s.stats(); }));
    srv.Post("/reset", wrap([&s](const json&) { return s.reset(); }));

    srv.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
        if (res.status == 404)
            sendJson(res, 404, json{{"ok", false}, {"error", "Unknown endpoint " + req.method + " " + req.path}});
    });
    srv.set_logger([](const httplib::Request& req, const httplib::Response& res) {
        std::cout << req.method << " " << req.path << " -> " << res.status << std::endl;
    });
    srv.set_payload_max_length(1024 * 1024);  // 1 MB request limit
}

}  // namespace sap
