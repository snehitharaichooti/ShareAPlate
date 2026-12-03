# 🍽️ ShareAPlate — Food Rescue & Donation Optimizer

ShareAPlate connects **food donors** (restaurants, hostels, hotels, caterers, events) with **NGOs and shelters**,
decides **who sends how much food to whom**, and plans **pickup-and-delivery routes** for a fleet of vehicles —
while respecting food type, quantities, storage capacity, NGO urgency, pickup deadlines and food expiry.

All optimisation algorithms are implemented **from scratch in C++17** and exposed through a REST API.
A **Streamlit** dashboard is the user interface. Storage is plain **JSON files**.

---

## Contents
1. [Features](#1-features)
2. [Technology stack](#2-technology-stack)
3. [Folder structure](#3-folder-structure)
4. [Installation (Windows)](#4-installation-windows)
5. [Installation (Linux / macOS)](#5-installation-linux--macos)
6. [Demo walkthrough](#6-demo-walkthrough)
7. [How it works — algorithms](#7-how-it-works--algorithms)
8. [Optimisation objective](#8-optimisation-objective)
9. [REST API documentation](#9-rest-api-documentation)
10. [Sample inputs and outputs](#10-sample-inputs-and-outputs)
11. [Time and space complexity](#11-time-and-space-complexity)
12. [Evaluation results](#12-evaluation-results)
13. [Testing](#13-testing)
14. [Assumptions and limitations](#14-assumptions-and-limitations)
15. [Troubleshooting](#15-troubleshooting)

---

## 1. Features

| Area | What you get |
|---|---|
| **Donor registration** | Name, location, Veg / Non-Veg, quantity (meals), expiry time, pickup deadline — fully validated |
| **NGO registration** | Name, location, required quantity, food preference (Veg / NonVeg / Any), storage capacity, urgency 1–5 |
| **Intelligent matching** | 4 algorithms run side by side: Naive baseline, Greedy (priority queue), Hopcroft-Karp, Min-Cost Flow (SPFA). Every match comes with a plain-English explanation; unmatched food gets a reason |
| **Route optimisation** | N vehicles, vehicle capacity, sweep clustering → nearest neighbour → 2-opt on a Dijkstra distance matrix; arrival times, distance, duration, late-stop warnings, routes drawn along graph paths |
| **Analytics** | Donors, NGOs, food available / donated / wasted, distance travelled and saved, matches, efficiency, and charts comparing naive vs optimised matching |
| **Configurable** | Sidebar sliders for all objective weights, greedy weights, vehicles, capacity, speed, max distance, service time, graph parameters |
| **Demo data** | One click loads a realistic Coimbatore scenario (12 donors, 10 NGOs) with times relative to *now* |

---

## 2. Technology stack

| Layer | Technology |
|---|---|
| Backend language | C++17 |
| HTTP server | [cpp-httplib](https://github.com/yhirose/cpp-httplib) v0.18.1 (single header, vendored) |
| JSON | [nlohmann/json](https://github.com/nlohmann/json) v3.11.3 (single header, vendored) |
| Build | CMake ≥ 3.14 |
| Unit tests | Small self-written test framework (`backend/tests/TestFramework.h`) — no download needed |
| Frontend | Python 3.9+, Streamlit, Requests, Pandas |
| Maps | Folium + streamlit-folium (OpenStreetMap tiles) |
| Charts | Plotly |
| Storage | JSON files in `data/` |

Both C++ libraries are **vendored** in `backend/third_party/`, so the backend builds offline.
No graph or optimisation library is used — every algorithm is written in this project.

---

## 3. Folder structure

```
ShareAPlate/
├── backend/
│   ├── include/                 C++ headers (one class per file)
│   │   ├── TimeUtil.h           ISO time <-> minutes (portable, no time-zone bugs)
│   │   ├── FoodType.h           Veg / NonVeg / Any + compatibility rule
│   │   ├── Location.h           lat/lon + validation
│   │   ├── Donor.h, NGO.h       data models (validate, toJson, fromJson)
│   │   ├── DataStore.h          JSON-file persistence (atomic writes, mutex)
│   │   ├── Geo.h                Haversine distance, travel time
│   │   ├── MinHeap.h            binary-heap priority queue (from scratch)
│   │   ├── Graph.h              k-nearest road graph, Dijkstra, all-pairs matrix
│   │   ├── Matching.h           shared matching types (context, allocation, result)
│   │   ├── Matcher.h            feasibility rules, Naive, Greedy, Hopcroft-Karp wrapper
│   │   ├── HopcroftKarp.h       maximum bipartite matching
│   │   ├── MinCostFlow.h        SPFA successive-shortest-path min-cost flow
│   │   ├── Optimizer.h          flow network for food + objective evaluation
│   │   ├── RoutePlanner.h       sweep + nearest neighbour + 2-opt, N vehicles
│   │   ├── Service.h            endpoint logic (testable without sockets)
│   │   └── Server.h             HTTP routes (cpp-httplib)
│   ├── src/                     matching .cpp files + main.cpp (server entry point)
│   ├── tests/                   unit tests (6 executables, 75 tests) + benchmark.cpp
│   ├── third_party/             httplib.h, json.hpp
│   └── CMakeLists.txt
├── frontend/
│   ├── app.py                   Streamlit dashboard (5 pages)
│   ├── api.py                   REST client + demo loader
│   └── requirements.txt
├── data/
│   ├── donors.json  ngos.json  matches.json  routes.json   (start empty: [])
│   └── demo/coimbatore_demo.json                          demo scenario
├── docs/
│   └── EVALUATION.md            benchmark results + complexity analysis
├── build_backend.bat / .sh      build + run tests
├── run_backend.bat   / .sh      start the API on port 8080
├── run_frontend.bat  / .sh      create venv (first time) + start Streamlit
├── README.md
└── .gitignore
```

---

## 4. Installation (Windows)

### 4.1 Prerequisites (one-time)

| Need | Recommended | Check |
|---|---|---|
| C++17 compiler + CMake | **Visual Studio 2022 Build Tools** (free) with the workload **"Desktop development with C++"** — this includes MSVC *and* CMake. | Open **"Developer PowerShell for VS 2022"** and run `cl` and `cmake --version` |
| Alternative compiler | MinGW-w64 (e.g. via MSYS2) + CMake from cmake.org | `g++ --version` (≥ 9) |
| Python | Python 3.9 – 3.13 from python.org (tick *"Add python.exe to PATH"*) | `python --version` |

### 4.2 Build the backend

Extract `ShareAPlate.zip`, open **Developer PowerShell for VS 2022** (or a normal terminal if CMake is on PATH), then:

```bat
cd path\to\ShareAPlate
build_backend.bat
```

`build_backend.bat` runs exactly these commands (you can also type them yourself):

```bat
cmake -S backend -B backend\build -DCMAKE_BUILD_TYPE=Release
cmake --build backend\build --config Release
cd backend\build
ctest -C Release --output-on-failure
cd ..\..
```

The first build takes about a minute (cpp-httplib is a big header). Expected ending: `100% tests passed, 0 tests failed out of 6` (6 test programs containing 75 tests).

**With MinGW instead of Visual Studio:**

```bat
build_backend.bat -G "MinGW Makefiles"
```

### 4.3 Start the backend (terminal 1)

```bat
run_backend.bat
```

which runs `backend\build\Release\shareaplate_server.exe --port 8080 --data data`
(MinGW puts the exe in `backend\build\` — the script finds either). You should see:

```
==============================================
 ShareAPlate backend
 Data directory : C:\...\ShareAPlate\data
 Donors / NGOs  : 0 / 0
 Listening on   : http://127.0.0.1:8080
 Press Ctrl+C to stop
==============================================
```

Leave this window open. Check it in a browser: <http://127.0.0.1:8080/health>.
If Windows Firewall asks, allowing *private networks* is enough (the server only listens on 127.0.0.1).

### 4.4 Start the frontend (terminal 2)

```bat
run_frontend.bat
```

The first run creates a virtual environment `.venv` and installs the packages; afterwards it starts immediately.
Manual equivalent:

```bat
python -m venv .venv
.venv\Scripts\activate
pip install -r frontend\requirements.txt
streamlit run frontend\app.py
```

Your browser opens <http://localhost:8501>.

---

## 5. Installation (Linux / macOS)

```bash
# prerequisites: g++ >= 9 or clang >= 10, cmake >= 3.14, python3 >= 3.9
./build_backend.sh          # configure, compile, run tests
./run_backend.sh            # terminal 1 — API on http://127.0.0.1:8080
./run_frontend.sh           # terminal 2 — UI on http://localhost:8501
```

Manual commands:

```bash
cmake -S backend -B backend/build -DCMAKE_BUILD_TYPE=Release
cmake --build backend/build -j
(cd backend/build && ctest --output-on-failure)
./backend/build/shareaplate_server --port 8080 --data data

python3 -m venv .venv && source .venv/bin/activate
pip install -r frontend/requirements.txt
streamlit run frontend/app.py
```

**Server options:** `--port <n>` (default 8080), `--host <ip>` (default 127.0.0.1), `--data <dir>`
(default: the first `data/` folder found in the current directory or up to four parent directories).
The frontend reads the API address from the environment variable `SHAREAPLATE_API`
(default `http://127.0.0.1:8080`) or from *Advanced → Backend URL* in the sidebar.

---

## 6. Demo walkthrough

1. Start backend and frontend (sections 4.3–4.4). The sidebar should show **✅ Backend connected**.
2. Sidebar → **Load demo**. This resets the data and registers 12 Coimbatore donors and 10 NGOs.
   Expiry and pickup times are set relative to *now*, so the scenario always contains:
   * fresh food with several hours of shelf life,
   * **Kalapatti Engineering Hostel** — 85 meals that expire in 55 min and must be picked up within 30 min
     (no vehicle can reach it in time from the depot → correctly rejected by the optimiser, but the naive
     baseline still sends it and it spoils),
   * **Ukkadam Bakery** — 30 meals that are already expired,
   * Non-veg food and Veg-only NGOs (compatibility matters),
   * slightly more NGO demand (1 200 meals) than fresh food (1 160), so urgency decides who is fed.
3. **1. Register Donor / 2. Register NGO** — see the tables and map; add your own entries with the forms.
4. **3. Run Matching** — keep *Min-Cost Flow* and click **Run matching**. Read the *Why* column and the notes.
5. **4. Route Map** — click **Generate routes**. Use the sidebar to change vehicles (default 4), capacity, speed.
   Try 2 vehicles: late stops appear and are highlighted in red.
6. **5. Analytics Dashboard** — all KPIs plus naive-vs-optimised charts.
7. Play with the sidebar weights, e.g. set *Wastage penalty* to 5 and re-run matching: the optimiser starts
   leaving far-away food undelivered because transporting it now costs more than wasting it.

**Demo results with default settings (measured):**

| Algorithm | Delivered | Wasted | Spoiled in transit | Efficiency | Meal·km | Objective cost |
|---|---:|---:|---:|---:|---:|---:|
| Naive | 1 075 | 85 | **85** | 92.7 % | 10 490 | 13 216 |
| Greedy | 1 075 | 85 | 0 | 92.7 % | 8 327 | 10 835 |
| Hopcroft-Karp | 740 | 420 | 0 | 63.8 % | 6 386 | 26 458 |
| **Min-Cost Flow** | **1 075** | 85 | 0 | 92.7 % | **6 659** | **9 255** |

Min-Cost Flow delivers the same number of meals as the naive approach with **37 % less transport effort**
(meal·km), no wasted trip with food that spoils, and the lowest objective cost.
Routing (4 vehicles × 250 meals): **192 km** instead of 364 km for separate trips (**172 km saved**), 0 late stops.

---

## 7. How it works — algorithms

### Pipeline

```
 donors + NGOs + depot
        │
        ▼
 ① Graph: k-nearest neighbours, edge = Haversine km × road factor 1.3
        │
        ▼
 ② Dijkstra from every node ──► all-pairs road-distance matrix (+ next-hop table for paths)
        │
        ├──────────────► ③ Feasibility rules  ──► Naive | ④ Greedy | ⑤ Hopcroft-Karp | ⑥ Min-Cost Flow
        │                                                                  │
        │                                                     chosen allocation (shipments)
        ▼                                                                  ▼
 ⑦ Route planner: sweep clustering → nearest neighbour → 2-opt → deadline guard → paths on the map
```

### ① Haversine distance (`Geo.cpp`)
Great-circle distance between two lat/lon points:
`a = sin²(Δφ/2) + cos φ1 · cos φ2 · sin²(Δλ/2)`, `d = 2R · atan2(√a, √(1−a))`, R = 6371.0088 km.

### ② Road graph + Dijkstra (`Graph.cpp`, `MinHeap.h`)
We have no road map data, so we build a **road-like graph**: each location is connected to its *k* = 4
nearest neighbours; edge weight = Haversine × **1.3** (a common urban circuity factor). If the graph splits
into islands they are joined by the shortest bridging edge, so every place is reachable.
**Dijkstra** (binary min-heap written from scratch, lazy deletion) then finds the shortest chain of hops.
Running it from every node gives the distance matrix used by matching and routing, and a *next-hop* table
so routes are drawn along graph edges. Dijkstra is correct here because every edge weight is ≥ 0.

### ③ Feasibility rules (`Matcher::checkPair`)
Donor *d* may serve NGO *n* only if **all** hold:
1. food type is compatible (Veg NGO ← Veg food; NonVeg NGO ← NonVeg food; Any ← both);
2. road distance ≤ *max distance* (default 25 km);
3. food is not already expired;
4. a vehicle reaches the donor in time: `now + dispatch time + drive(depot → donor) ≤ pickup deadline`;
5. food is still fresh on arrival: `pickup time + drive(donor → NGO) < expiry`.

Failed pairs keep the reason (e.g. *"Food would expire during the 31 min trip"*) for explanations.

### ④ Greedy with a priority queue (`Matcher::greedy`)
Every feasible pair gets a priority:

```
priority = wE · 1/(1 + hours of shelf life left on arrival)    ← perishable food first
         + wU · urgency/5                                        ← hungry NGOs first
         − wD · distance/maxDistance                             ← nearer is better
```

Pairs are pushed into the min-heap (ordered max-first). Pop the best pair, ship
`min(donor food left, NGO room left)`. After that either the donor is empty or the NGO is full,
so each pair is popped at most once. Fast and explainable, but **not guaranteed optimal** —
an early choice can block a better combination later.

### ⑤ Hopcroft-Karp bipartite matching (`HopcroftKarp.cpp`)
Donors on the left, NGOs on the right, an edge for each feasible pair. Finds the **maximum number
of one-to-one pairs**. Each phase: **BFS** from all free donors builds distance layers; **DFS**
follows only edges into the next layer to find vertex-disjoint *shortest augmenting paths* and flips
them. At most O(√V) phases. Useful when each pickup needs its own volunteer; limitation: one donor
can serve only one NGO, so large donations are only partly used (visible in the comparison).

### ⑥ Min-Cost Flow with SPFA (`MinCostFlow.cpp`, `Optimizer.cpp`)

```
          cap = donor qty              cap = min(qty, acceptable)               cap = NGO acceptable
SOURCE ──────────────► donor ────────────────────────────────────► NGO ──────────────────► SINK
                         │      cost/meal = travel·km + risk·1/(1+h) − urgency·u/5            ▲
                         └──────────────── waste edge: cost = wastage penalty ─────────────────┘
```

All fresh food must reach the sink — delivered, or through the *waste* edge. Successive shortest
paths: repeatedly find the cheapest source→sink path in the **residual graph** and push the bottleneck
amount. Each edge has a reverse edge with negative cost so later paths can undo earlier decisions.
**SPFA** (queue-based Bellman-Ford) is used instead of Dijkstra because reverse edges and the urgency
bonus have **negative costs**. The result is **provably optimal** for the objective in section 8; the
unit tests confirm this against brute force.

### ⑦ Vehicle route planning (`RoutePlanner.cpp`)
Each allocation is a shipment *"q meals from donor P to NGO D"* — a **pickup-and-delivery** problem.
1. **Split** shipments larger than the vehicle capacity.
2. **Sweep clustering:** sort shipments by the angle of the donor around the depot and cut the circle
   into N slices with about equal meals → one slice per vehicle.
3. **Nearest neighbour:** from the depot repeatedly go to the nearest *allowed* stop
   (a pickup only if it fits; a delivery only after its pickup).
4. **2-opt:** reverse a segment `[i..j]`; the distance change is `d(a,c)+d(b,e)−d(a,b)−d(c,e)`, O(1).
   Keep the change if the route stays valid and is better by *(late stops, km)* — punctuality first.
5. **Guards:** also try *serve one shipment at a time* in sweep order (never longer than separate
   trips, thanks to the triangle inequality) and in **earliest-pickup-deadline-first** order;
   each is 2-opt-improved, and the best candidate wins.
6. Compute arrival times (speed + service time per place) and flag **late** pickups/deliveries.

---

## 8. Optimisation objective

```
Total Cost =  Travel Cost                       = Σ meals × km × travel_cost_per_km
            + Wastage Penalty × Wasted Quantity  = wastage_penalty × meals not delivered
            + Expiry Risk Weight × Shelf-Life Risk = expiry_risk_weight × Σ meals × 1/(1 + hours left on arrival)
            − Urgency Weight × Urgency Bonus     = urgency_weight × Σ meals × urgency/5
```

* Min-Cost Flow **minimises** this exactly; the other algorithms are **scored** with the same formula
  (`evaluateObjective`) so the comparison is fair. Food spoiled in transit counts as wasted and its
  travel cost is still paid.
* The urgency term is an addition to the specification so that scarce food goes to the neediest NGOs;
  set its slider to 0 to use the specification's formula exactly.
* Defaults: travel 1/km, wastage 50, expiry risk 10, urgency 5 — all are sidebar sliders.

---

## 9. REST API documentation

Base URL `http://127.0.0.1:8080`. Every response is JSON:
success `{"ok": true, "data": ...}`, failure `{"ok": false, "error": "message"}`.

| Method | Endpoint | Body | Success | Errors |
|---|---|---|---|---|
| GET | `/health` | – | 200 `{"status":"ok",...}` | – |
| POST | `/donor` | donor object (below) | **201** stored donor with `id` | 400 validation |
| POST | `/ngo` | NGO object (below) | **201** stored NGO with `id` | 400 validation |
| GET | `/donors` | – | 200 array | – |
| GET | `/ngos` | – | 200 array | – |
| POST | `/match` | optional parameters | 200 match result | 400 no data / bad parameter |
| POST | `/route` | optional parameters | 200 route plan | 409 no match yet or data changed, 400 bad parameter |
| GET | `/stats` | – | 200 dashboard statistics | – |
| POST | `/reset` | – | 200 | – |
| any | unknown path | – | – | 404 |

**Donor fields** (all required): `name` (string), `lat` (−90..90), `lon` (−180..180),
`food_type` (`"Veg"` / `"NonVeg"`; also accepts "Vegetarian", "Non-Veg"), `quantity` (whole number > 0, meals),
`expiry_time`, `pickup_deadline` (`"YYYY-MM-DDTHH:MM"` local time; pickup deadline ≤ expiry).

**NGO fields** (all required): `name`, `lat`, `lon`, `required_quantity` (> 0), `food_preference`
(`"Veg"` / `"NonVeg"` / `"Any"`), `storage_capacity` (> 0), `urgency` (1..5).

**`/match` parameters** (all optional):

| Name | Default | Meaning |
|---|---|---|
| `algorithm` | `"min_cost_flow"` | which result to save: `min_cost_flow`, `greedy`, `hopcroft_karp`, `naive` (all 4 are computed for `comparison`) |
| `now` | current time | evaluation time `"YYYY-MM-DDTHH:MM"` |
| `speed_kmh` | 25 | average vehicle speed |
| `max_distance_km` | 25 | maximum donor→NGO road distance |
| `pickup_lead_minutes` | 10 | dispatch & loading time added to the depot→donor drive |
| `k_neighbours`, `road_factor` | 4, 1.3 | road-graph construction |
| `depot` | `{"lat":11.0168,"lon":76.9558}` | vehicle depot (Gandhipuram) |
| `weights` | see section 8 | `travel_cost_per_km`, `wastage_penalty`, `expiry_risk_weight`, `urgency_weight` |
| `greedy_weights` | 1, 1, 0.5 | `expiry`, `urgency`, `distance` |

Response: `algorithm`, `allocations[]` (donor, NGO, quantity, distance, travel minutes, shelf life on arrival,
spoiled, score, explanation, coordinates), `summary`, `objective`, `comparison[]` (one row per algorithm),
`notes[]`, `parameters`, `graph`, `feasible_pairs`, `runtime_ms`. Saved to `data/matches.json`.

**`/route` parameters** (all optional): `vehicles` (2, 1..50), `vehicle_capacity` (200 meals),
`speed_kmh` (from matching), `service_minutes` (5), `start_time` (matching time), `return_to_depot` (true),
`depot` (from matching). Response: `routes[]` (stops with arrival time, load, late flag; `path` of lat/lon
points; distance; duration; nearest-neighbour km; 2-opt moves) and `summary`. Saved to `data/routes.json`.

**`/stats`**: `total_donors`, `total_ngos`, `total_food_available`, `food_not_expired_now`, `veg_food`,
`nonveg_food`, `total_ngo_demand`, `total_food_donated`, `total_food_wasted`, `successful_matches`,
`matching_efficiency_pct`, `total_distance_km`, `distance_saved_km`, `separate_trips_km`,
`nearest_neighbour_km`, `late_stops`, `comparison`, `objective`, `has_match`, `has_routes`.

**Matching efficiency** = meals delivered ÷ min(fresh food available, total NGO demand) × 100 —
the share of the maximum that could possibly be delivered.

---

## 10. Sample inputs and outputs

### Register a donor
PowerShell:
```powershell
$body = '{"name":"RS Puram Veg Restaurant","lat":11.0089,"lon":76.9497,"food_type":"Veg","quantity":120,"expiry_time":"2026-11-03T23:00","pickup_deadline":"2026-11-03T20:30"}'
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:8080/donor -ContentType "application/json" -Body $body
```
bash:
```bash
curl -X POST http://127.0.0.1:8080/donor -H "Content-Type: application/json" \
  -d '{"name":"RS Puram Veg Restaurant","lat":11.0089,"lon":76.9497,"food_type":"Veg","quantity":120,"expiry_time":"2026-11-03T23:00","pickup_deadline":"2026-11-03T20:30"}'
```
Response (201):
```json
{"data":{"expiry_time":"2026-11-03T23:00","food_type":"Veg","id":13,"lat":11.0089,"lon":76.9497,
 "name":"RS Puram Veg Restaurant","pickup_deadline":"2026-11-03T20:30","quantity":120},"ok":true}
```

### Validation error
```json
POST /donor  {"name":"X", ..., "expiry_time":"2026-11-03T20:00", "pickup_deadline":"2026-11-03T21:00"}
→ 400 {"error":"Donor pickup_deadline cannot be after expiry_time","ok":false}

POST /ngo    {..., "urgency": 7}
→ 400 {"error":"NGO urgency must be between 1 and 5","ok":false}
```

### Match (demo data, defaults) — excerpt
```json
POST /match  {}
{
  "algorithm": "min_cost_flow",
  "allocations": [ {
      "donor_name": "RS Puram Veg Restaurant", "ngo_name": "Sundarapuram Women's Shelter",
      "quantity": 25, "distance_km": 7.92, "travel_minutes": 19.0, "shelf_life_at_delivery_min": 266,
      "spoiled": false,
      "explanation": "Cost/meal 4.76 = travel 7.92 + expiry risk 1.84 - urgency 5.00 (cheaper than wasting at 50)" },
    ... ],
  "summary": { "total_available": 1160, "total_delivered": 1075, "total_wasted": 85, "total_spoiled": 0,
               "total_expired_at_start": 30, "total_demand": 1200, "unmet_demand": 125,
               "matched_pairs": 18, "meal_km": 6659.5, "efficiency_pct": 92.67 },
  "objective": { "travel_cost": 6659.5, "wastage_cost": 4250.0, "expiry_risk_cost": 2445.6,
                 "urgency_bonus": 4100.0, "total_cost": 9255.0 },
  "notes": [
    "SPFA min-cost flow: 25 augmenting paths, 1160 meals routed (delivered or wasted).",
    "Kalapatti Engineering Hostel: 85 meals unallocated — no feasible NGO (nearest: Vehicle cannot reach donor before pickup deadline ...)",
    "Ukkadam Bakery (yesterday's batch): 30 meals already expired" ],
  "comparison": [ {"algorithm": "naive", "total_delivered": 1075, "total_spoiled": 85, ...}, ... ]
}
```

### Route — excerpt
```json
POST /route  {"vehicles": 4, "vehicle_capacity": 250}
{
  "summary": { "vehicles_used": 4, "shipments": 18, "total_distance_km": 192.0,
               "separate_trips_km": 364.2, "distance_saved_km": 172.2,
               "nearest_neighbour_km": 188.1, "late_stops": 0, "longest_route_minutes": 224.4 },
  "routes": [ { "vehicle_id": 1, "distance_km": 37.09, "duration_minutes": 134.0, "meals_delivered": 285,
                "stops": [ {"type":"depot", ...},
                           {"type":"pickup","label":"RS Puram Veg Restaurant","arrival":"2026-11-03T18:04",
                            "quantity":95,"load_after":95,"late":false,
                            "ngo_name":"Kuniyamuthur Migrant Workers Camp"}, ... ],
                "path": [[11.0168,76.9558], [11.0089,76.9497], ...] }, ... ]
}
```
(Exact numbers depend on the time you load the demo.)

---

## 11. Time and space complexity

Notation: **D** donors, **N** NGOs, **V** = D + N + 1 graph nodes, **E** graph edges (≈ k·V, k = 4),
**P** feasible donor–NGO pairs (≤ D·N), **S** shipments, **n** = 2S stops of one vehicle,
**A** augmenting paths found by min-cost flow.

| Algorithm / step | Time | Space |
|---|---|---|
| Haversine distance | O(1) | O(1) |
| Binary heap push / pop | O(log n) | O(n) |
| k-nearest graph construction | O(V² log k) (+ O(C·V²) to join C islands, rare) | O(V + E) |
| Dijkstra (one source) | O((V + E) log V) | O(V + E) |
| All-pairs distance matrix (V × Dijkstra) | O(V · (V + E) log V) = O(V² log V) for sparse graphs | O(V²) |
| Feasibility of all pairs | O(D · N) | O(P) |
| Naive baseline | O(D · N) | O(N) |
| Greedy (priority queue) | O(D · N + P log P) | O(P) |
| Hopcroft-Karp | O(P · √(D + N)) | O(D + N + P) |
| Min-cost flow (SPFA) | O(A · V′ · E′) worst case, V′ = D+N+2, E′ = P+2D+N; SPFA is near-linear on average | O(V′ + E′) |
| Sweep clustering | O(S log S) | O(S) |
| Nearest neighbour (pickup & delivery) | O(n²) per vehicle | O(n) |
| 2-opt pass | O(n²) candidate moves, O(1) distance check each, O(n) validity check for promising ones → O(n³) worst case per pass; passes bounded (≤ 200) | O(n) |
| Route path expansion | O(n · V) | O(n · V) |

Measured runtimes (see section 12): 100 donors × 80 NGOs take about 70 ms for the whole pipeline;
400 donors × 300 NGOs (701 graph nodes) about 2.3 s, most of it in route improvement because, with only
3 vehicles, almost every stop is late and the deadline-aware 2-opt then evaluates every move (O(n³) per pass).

---

## 12. Evaluation results

`backend/build/shareaplate_benchmark` generates reproducible random Coimbatore instances and measures runtime
and quality. Full output and discussion: **[docs/EVALUATION.md](docs/EVALUATION.md)**. Highlights (mean of 5 instances):

| Size (D×N) | Naive efficiency | Greedy | Min-Cost Flow | Meal·km naive → MCF | Spoiled (naive) |
|---|---:|---:|---:|---:|---:|
| 25 × 20 | 94.4 % | 95.3 % | **97.0 %** | 24 012 → **10 069** (−58 %) | 8 meals |
| 100 × 80 | 97.6 % | 99.9 % | **100 %** | 99 383 → **19 206** (−81 %) | 163 meals |
| 400 × 300 | 96.5 % | 100 % | **100 %** | 395 707 → **42 604** (−89 %) | 921 meals |

* Min-Cost Flow always has the **lowest objective cost** (checked in tests on 40 random instances and
  equal to brute force on 60 small instances).
* Routing saves **46–88 %** distance versus separate trips.

---

## 13. Testing

```bat
cd backend\build
ctest -C Release --output-on-failure        (Linux/macOS: ctest --output-on-failure)
```

| Test executable | Tests | Covers |
|---|---:|---|
| `test_models` | 13 | time parsing (midnight, leap day, invalid dates), food compatibility, donor/NGO validation, JSON round trip, empty datasets, corrupted JSON file |
| `test_graph` | 15 | **Haversine** known distances (London–Paris, 1° latitude, antipodes, date line), heap, **Dijkstra** (multi-hop beats direct edge, unreachable nodes, invalid input), k-NN connectivity, matrix symmetry + triangle inequality |
| `test_matching` | 15 | each feasibility rule incl. **expired food** and depot travel time, **Greedy** (urgency, expiry, distance, splitting, storage, **insufficient food**, empty data), Naive spoilage, **Hopcroft-Karp** vs an independent reference on 200 random graphs |
| `test_flow` | 13 | **Min-cost flow** (classic example, reverse-edge correction, negative costs, max-flow limit, invalid input), optimiser **= brute force optimum** on 60 random instances, never worse than Greedy/Naive/HK, wastage-penalty trade-off |
| `test_routes` | 13 | **Nearest neighbour** order, **2-opt** uncrosses a square, never worse than NN and never better than brute-force TSP, pickup-before-delivery, capacity, splitting, N vehicles, idle vehicles, late flags, deadline-first reordering, timing |
| `test_api` | 6 | full register → match → route → stats → reset pipeline, parameter validation, 409 cases, **real HTTP** requests against a running server |
| **Total** | **75** | |

Each test executable can also be run directly (e.g. `backend\build\Release\test_flow.exe`) to see every test name.

Benchmark: `backend\build\Release\shareaplate_benchmark.exe` (≈ 6 s).

---

## 14. Assumptions and limitations

* **Road distances are approximated.** No street map is used; the k-nearest graph with a 1.3 circuity factor
  imitates roads. Real routing would need OpenStreetMap data.
* **Average speed** (default 25 km/h) is constant; no live traffic.
* **Route planning is heuristic.** Nearest neighbour + 2-opt gives good routes quickly but is not guaranteed
  optimal (the vehicle routing problem is NP-hard). Late stops are **flagged, not forbidden**; add vehicles or
  reduce the service radius if they appear. The matching step checks each donor with a direct trip from the
  depot, while shared vehicle routes may take longer — that is why late stops can still appear with too few vehicles.
* **Units:** all quantities are meals (portions). Times are local wall-clock times without time zones.
* **Matching uses the current time** of the backend machine unless `now` is given.
* **Single user / small scale:** JSON-file storage with a mutex; up to 1 500 donors + NGOs.
* Demo names are fictional; coordinates are real Coimbatore neighbourhoods.

---

## 15. Troubleshooting

| Problem | Fix |
|---|---|
| `cmake` is not recognized | Use *Developer PowerShell for VS 2022*, or install CMake and tick "Add to PATH" |
| `No CMAKE_CXX_COMPILER could be found` | Install the VS workload "Desktop development with C++", or use MinGW with `-G "MinGW Makefiles"` |
| Sidebar shows **Backend offline** | Start `run_backend.bat` first and keep its window open; check <http://127.0.0.1:8080/health> |
| `Could not listen on 127.0.0.1:8080` | Port in use — run `run_backend.bat --port 8090` and set *Advanced → Backend URL* to `http://127.0.0.1:8090` |
| Map is blank | Map tiles load from the internet — check your connection |
| `streamlit` not found | Use `run_frontend.bat`, or activate `.venv` before `streamlit run` |
| "Data changed since matching" | You added/removed donors or NGOs after matching — run matching again |
| Everything is expired | Times are compared with the current clock — click **Load demo** again to refresh the demo times |
