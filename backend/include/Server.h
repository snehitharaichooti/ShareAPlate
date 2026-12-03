#pragma once
// ---------------------------------------------------------------------------
// Server — binds the Service to HTTP routes using cpp-httplib.
//
// Every response is JSON:
//   success: {"ok": true,  "data": {...}}
//   failure: {"ok": false, "error": "human readable message"}
//
//   GET  /health   liveness check          POST /match  optimise matches
//   POST /donor    register a donor        POST /route  plan vehicle routes
//   POST /ngo      register an NGO         GET  /stats  dashboard numbers
//   GET  /donors   list donors             POST /reset  delete all data
//   GET  /ngos     list NGOs
// ---------------------------------------------------------------------------
#include "Service.h"

namespace httplib {
class Server;
}

namespace sap {

// Registers all routes on `srv`. The Service must outlive the server.
void registerRoutes(httplib::Server& srv, Service& service);

}  // namespace sap
