# ShareAPlate — Evaluation & Complexity Analysis

All numbers below were produced by `shareaplate_benchmark` (source: `backend/tests/benchmark.cpp`),
compiled in Release mode with GCC 13 on a Linux cloud container (x86-64).
Your timings on Windows will differ in absolute terms but should show the same growth pattern.
Re-run it any time:

```
backend\build\Release\shareaplate_benchmark.exe        (Windows, Visual Studio build)
./backend/build/shareaplate_benchmark                  (Linux / macOS / MinGW)
```

**Instances.** Donors and NGOs are placed uniformly at random in a 19 km × 21 km box around Coimbatore
(fixed seeds, so results are reproducible). Donors: 20–200 meals, ⅓ non-veg, expiry 40–420 min,
pickup deadline at half the shelf life. NGOs: need 20–200 meals, storage 40–220, random preference
(Veg/NonVeg/Any) and urgency 1–5. Default weights (travel 1/km, wastage 50, expiry risk 10, urgency 5),
25 km/h, 25 km service radius. Each row is the mean of 5 instances.

## 1. Runtime (ms, mean of 5 random instances)

| Donors | NGOs | Graph nodes | Graph edges | k-NN graph + all-pairs Dijkstra | Greedy | Hopcroft-Karp | Min-Cost Flow (SPFA) | Routing (3 vehicles) |
|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 10 | 8 | 19 | 46 | 0.07 | 0.17 | 0.13 | 0.19 | 0.09 |
| 25 | 20 | 46 | 119 | 0.34 | 0.79 | 0.61 | 0.91 | 0.72 |
| 50 | 40 | 91 | 215 | 1.33 | 2.92 | 2.22 | 3.73 | 4.56 |
| 100 | 80 | 181 | 457 | 5.40 | 11.15 | 8.41 | 16.22 | 26.44 |
| 200 | 160 | 361 | 874 | 23.19 | 45.62 | 34.17 | 85.43 | 192.39 |
| 400 | 300 | 701 | 1722 | 96.41 | 179.86 | 125.04 | 520.19 | 1395.37 |

## 2. Matching quality (mean of 5 instances per size)

| Donors×NGOs | Algorithm | Delivered | Wasted | Spoiled in transit | Efficiency % | Meal·km | Objective cost |
|---|---|---:|---:|---:|---:|---:|---:|
| 10×8 | naive | 663 | 441 | 4 | 89.2 | 9298 | 31323 |
| 10×8 | greedy | 655 | 449 | 0 | 88.3 | 6195 | 28945 |
| 10×8 | hopcroft_karp | 524 | 580 | 0 | 71.4 | 7338 | 36296 |
| 10×8 | min_cost_flow | 667 | 437 | 0 | 89.8 | 5211 | 26841 |
| 25×20 | naive | 1712 | 1128 | 8 | 94.4 | 24012 | 80795 |
| 25×20 | greedy | 1733 | 1107 | 0 | 95.3 | 15061 | 72024 |
| 25×20 | hopcroft_karp | 1352 | 1489 | 0 | 74.5 | 19176 | 94048 |
| 25×20 | min_cost_flow | 1764 | 1077 | 0 | 97.0 | 10069 | 63397 |
| 50×40 | naive | 3368 | 2246 | 76 | 97.1 | 51448 | 163775 |
| 50×40 | greedy | 3413 | 2201 | 0 | 98.4 | 24667 | 136141 |
| 50×40 | hopcroft_karp | 2657 | 2956 | 0 | 76.8 | 39149 | 187463 |
| 50×40 | min_cost_flow | 3453 | 2161 | 0 | 99.5 | 14485 | 119445 |
| 100×80 | naive | 6656 | 4428 | 163 | 97.6 | 99383 | 321333 |
| 100×80 | greedy | 6811 | 4273 | 0 | 99.9 | 42535 | 260984 |
| 100×80 | hopcroft_karp | 5399 | 5685 | 0 | 79.2 | 78797 | 364029 |
| 100×80 | min_cost_flow | 6819 | 4266 | 0 | 100.0 | 19206 | 228321 |
| 200×160 | naive | 13937 | 7922 | 488 | 96.6 | 218057 | 616195 |
| 200×160 | greedy | 14414 | 7445 | 0 | 99.9 | 80470 | 462875 |
| 200×160 | hopcroft_karp | 11270 | 10589 | 0 | 78.2 | 165290 | 698329 |
| 200×160 | min_cost_flow | 14426 | 7434 | 0 | 100.0 | 32192 | 393575 |
| 400×300 | naive | 25281 | 18743 | 921 | 96.5 | 395707 | 1335040 |
| 400×300 | greedy | 26202 | 17822 | 0 | 100.0 | 138538 | 1052963 |
| 400×300 | hopcroft_karp | 21110 | 22915 | 0 | 80.6 | 308931 | 1458548 |
| 400×300 | min_cost_flow | 26202 | 17822 | 0 | 100.0 | 42604 | 908860 |

## 3. Routing distance for the Min-Cost Flow shipments (km, 3 vehicles × 250 meals)

| Donors×NGOs | Separate trip per shipment | Nearest neighbour | NN + 2-opt (final) | Saved vs separate | Change vs NN | Late stops / total stops |
|---|---:|---:|---:|---:|---:|---:|
| 10×8 | 349.8 | 195.6 | 189.3 | 45.9% | -3.2% | 1.4 / 24 |
| 25×20 | 922.7 | 307.8 | 310.2 | 66.4% | +0.8% | 16.0 / 62 |
| 50×40 | 2054.2 | 466.9 | 466.2 | 77.3% | -0.1% | 64.2 / 132 |
| 100×80 | 3887.4 | 663.3 | 648.6 | 83.3% | -2.2% | 181.0 / 264 |
| 200×160 | 8344.4 | 1236.8 | 1224.8 | 85.3% | -1.0% | 470.4 / 554 |
| 400×300 | 14563.4 | 1769.0 | 1751.6 | 88.0% | -1.0% | 907.0 / 1007 |

## 4. Interpretation

**Runtime.** Building the graph and running Dijkstra from every node grows roughly as O(V² log V)
(×4.2 for each doubling of size, as expected from V²). Min-Cost Flow is the most expensive matcher
(about 0.5 s at 400 × 300) because every SPFA search scans the residual network, but it is still
interactive. Hopcroft-Karp and Greedy are dominated by checking all D·N pairs. Routing is fast while
routes are on time; in the large rows almost every stop is late (only 3 vehicles), so the deadline-aware
2-opt evaluates every move instead of only distance-reducing ones (O(n³) per pass) and takes 1.4 s at
400 × 300. The whole pipeline stays below about 2.3 s even there.

**Matching quality.**
* **Min-Cost Flow** has the lowest objective cost in every row; this is guaranteed by construction, and the
  unit tests check it against brute force (60 small instances) and against all other algorithms (40 instances).
* Compared with **Naive**, it cuts transport effort (meal·km) by 44 % (10 × 8) to 89 % (400 × 300) and
  never ships food that spoils on the way. The naive baseline loses 4–921 meals per instance in transit.
* **Greedy** is a strong, simple heuristic: same or nearly the same meals delivered as Min-Cost Flow, but
  1.2–3.3× the meal·km, because the order of decisions is fixed and cannot be revised.
* **Hopcroft-Karp** maximises the *number* of donor–NGO pairs, not meals; because each donor may serve only
  one NGO, 19–23 % less food is delivered. It is the right tool when every pickup needs its own volunteer.
* With small inputs, efficiency stays below 100 % because some food is infeasible (wrong food type for every
  nearby NGO, too far away, or the pickup deadline cannot be met from the depot).

**Routing.**
* Combining shipments into vehicle routes saves 46–88 % of the distance of one round trip per shipment.
* The improvement step ranks routes by *(late stops, distance)*. When stops are late it may accept a slightly
  longer route that is more punctual — that is why the final distance is occasionally a little above plain
  nearest neighbour (+0.8 % at 25 × 20). When nothing is late, 2-opt only shortens routes.
* This benchmark keeps the **fleet fixed at 3 vehicles** on purpose. For large cities that is far too few:
  at 400 × 300 a vehicle would need many hours, so most stops are late. The late-stop column makes this
  visible; in the app you would add vehicles until late stops disappear (the Coimbatore demo needs 4).

## 5. Complexity summary

| Step | Time | Space |
|---|---|---|
| Haversine | O(1) | O(1) |
| k-NN graph | O(V² log k) | O(V + E) |
| Dijkstra (binary heap) | O((V + E) log V) | O(V + E) |
| All-pairs matrix | O(V (V + E) log V) | O(V²) |
| Greedy | O(D·N + P log P) | O(P) |
| Hopcroft-Karp | O(P √(D+N)) | O(D + N + P) |
| Min-cost flow (SPFA) | O(A · V′ · E′) worst case | O(V′ + E′) |
| Sweep | O(S log S) | O(S) |
| Nearest neighbour PDP | O(n²) per vehicle | O(n) |
| 2-opt pass | O(n²) moves, O(n) check for promising ones → O(n³) worst case | O(n) |

D donors, N NGOs, V = D+N+1 nodes, E edges ≈ 4V, P feasible pairs, A augmentations,
V′ = D+N+2 and E′ = P+2D+N flow-network size, S shipments, n stops per vehicle.

## 6. Correctness evidence (unit tests)

| Claim | How it is verified |
|---|---|
| Haversine is correct | London–Paris ≈ 343.5 km, 1° latitude = 111.195 km, antipodes = πR, date-line crossing |
| Dijkstra is correct | hand-built graph where the 2-hop path beats a direct edge; random graphs: symmetric matrix, triangle inequality, path length = sum of edges |
| Hopcroft-Karp is maximum | equals an independent Kuhn's-algorithm implementation on 200 random bipartite graphs |
| Min-cost flow is optimal | equals exhaustive enumeration of all integer allocations on 60 random instances |
| Optimiser beats heuristics | objective ≤ Greedy, Naive, Hopcroft-Karp on 40 random instances |
| 2-opt is sound | never worse than nearest neighbour, never better than brute-force TSP optimum, no improving move left |
| Routes are valid | every shipment picked up once and delivered once, pickup before delivery, load within capacity, times non-decreasing |
