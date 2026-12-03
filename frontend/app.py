"""ShareAPlate — Food Rescue & Donation Optimizer (Streamlit frontend).

Run:  streamlit run app.py
The C++ backend must be running (default http://127.0.0.1:8080). Every
algorithm runs in C++; this file only collects input, calls the REST API and
visualises the results.
"""
from __future__ import annotations

from datetime import date, datetime, time, timedelta
from pathlib import Path

import folium
import pandas as pd
import plotly.express as px
import plotly.graph_objects as go
import streamlit as st
from streamlit_folium import st_folium

from api import DEFAULT_URL, ISO, ApiError, ShareAPlateClient

ROOT = Path(__file__).resolve().parent.parent
DEMO_FILE = ROOT / "data" / "demo" / "coimbatore_demo.json"
CBE_CENTER = (11.0168, 76.9558)  # Gandhipuram, Coimbatore

ALGO_LABELS = {
    "min_cost_flow": "Min-Cost Flow (optimal)",
    "greedy": "Greedy (priority queue)",
    "hopcroft_karp": "Hopcroft-Karp (max pairs)",
    "naive": "Naive (first-come-first-served)",
}
ALGO_COLORS = {"naive": "#9aa0a6", "greedy": "#f4a261", "hopcroft_karp": "#8e7cc3", "min_cost_flow": "#2a9d8f"}
VEHICLE_COLORS = ["#e63946", "#1d3557", "#2a9d8f", "#f4a261", "#6a4c93",
                  "#118ab2", "#ef476f", "#06d6a0", "#8d6e63", "#3a86ff"]

st.set_page_config(page_title="ShareAPlate", page_icon="🍽️", layout="wide")

# --------------------------------------------------------------------- style
st.markdown(
    """
    <style>
      .block-container {padding-top: 1.6rem; padding-bottom: 2rem;}
      div[data-testid="stMetric"] {
          background: rgba(42,157,143,0.07); border: 1px solid rgba(42,157,143,0.25);
          border-radius: 12px; padding: 10px 14px;}
      div[data-testid="stMetricLabel"] p {font-size: 0.85rem;}
      .sap-hero {padding: 0.2rem 0 0.8rem 0;}
      .sap-hero h1 {margin-bottom: 0; font-size: 2.0rem;}
      .sap-hero p {color: #6b7280; margin-top: 0.2rem;}
      .sap-pill {display:inline-block; padding:2px 10px; border-radius:999px; font-size:0.78rem;
                 background:#e8f5f3; color:#1f6f66; margin-right:6px;}
    </style>
    """,
    unsafe_allow_html=True,
)

ss = st.session_state
ss.setdefault("api_url", DEFAULT_URL)
ss.setdefault("match", None)
ss.setdefault("routes", None)
ss.setdefault("flash", [])


def flash(kind: str, msg: str) -> None:
    """Queue a notification that survives st.rerun()."""
    ss.flash.append((kind, msg))


def show_flash() -> None:
    for kind, msg in ss.flash:
        {"success": st.success, "error": st.error, "warning": st.warning, "info": st.info}[kind](msg)
    ss.flash = []


client = ShareAPlateClient(ss.api_url)


def safe(call, *args, **kwargs):
    """Calls the API; shows the backend's error message instead of a traceback."""
    try:
        return call(*args, **kwargs)
    except ApiError as exc:
        st.error(f"⚠️ {exc}")
        return None


def hero(title: str, subtitle: str) -> None:
    st.markdown(f"<div class='sap-hero'><h1>{title}</h1><p>{subtitle}</p></div>", unsafe_allow_html=True)


def to_iso(d: date, t: time) -> str:
    return datetime.combine(d, t).strftime(ISO)


def base_map(center=CBE_CENTER, zoom=12) -> folium.Map:
    return folium.Map(location=center, zoom_start=zoom, tiles="OpenStreetMap", control_scale=True)


def add_entities(m: folium.Map, donors: list[dict], ngos: list[dict], depot: tuple | None = None) -> None:
    for d in donors:
        color = "green" if d["food_type"] == "Veg" else "red"
        folium.Marker(
            [d["lat"], d["lon"]],
            tooltip=f"🍱 {d['name']}",
            popup=folium.Popup(
                f"<b>{d['name']}</b><br>{d['food_type']} · {d['quantity']} meals"
                f"<br>Pickup by {d['pickup_deadline'].replace('T', ' ')}"
                f"<br>Expires {d['expiry_time'].replace('T', ' ')}", max_width=260),
            icon=folium.Icon(color=color, icon="cutlery", prefix="fa"),
        ).add_to(m)
    for n in ngos:
        folium.Marker(
            [n["lat"], n["lon"]],
            tooltip=f"🏠 {n['name']} (urgency {n['urgency']})",
            popup=folium.Popup(
                f"<b>{n['name']}</b><br>Needs {n['required_quantity']} · stores {n['storage_capacity']}"
                f"<br>Prefers {n['food_preference']} · urgency {n['urgency']}/5", max_width=260),
            icon=folium.Icon(color="blue", icon="home", prefix="fa"),
        ).add_to(m)
    if depot:
        folium.Marker(depot, tooltip="🚚 Vehicle depot",
                      icon=folium.Icon(color="black", icon="truck", prefix="fa")).add_to(m)


def legend_caption() -> None:
    st.caption("🟢 Veg donor · 🔴 Non-veg donor · 🔵 NGO · ⚫ Depot")


# ------------------------------------------------------------------- sidebar
with st.sidebar:
    st.markdown("## 🍽️ ShareAPlate")
    st.caption("Food Rescue & Donation Optimizer")
    page = st.radio(
        "Navigate",
        ["1. Register Donor", "2. Register NGO", "3. Run Matching", "4. Route Map", "5. Analytics Dashboard"],
        label_visibility="collapsed",
    )

    health = None
    try:
        health = client.health()
    except ApiError:
        pass
    if health:
        st.success("Backend connected", icon="✅")
    else:
        st.error(f"Backend offline at {ss.api_url}", icon="🛑")

    st.markdown("### ⚖️ Optimization weights")
    w_travel = st.slider("Travel cost per km", 0.0, 10.0, 1.0, 0.1,
                         help="Cost of moving one meal one kilometre.")
    w_waste = st.slider("Wastage penalty (per meal)", 0.0, 200.0, 50.0, 1.0,
                        help="Cost of a meal that is not delivered. Higher = deliver more, even if far.")
    w_risk = st.slider("Expiry risk weight", 0.0, 50.0, 10.0, 0.5,
                       help="Penalty for delivering food close to its expiry (risk = 1/(1+hours left)).")
    w_urg = st.slider("Urgency weight", 0.0, 50.0, 5.0, 0.5,
                      help="Bonus for feeding NGOs with high urgency.")
    with st.expander("Greedy priority weights"):
        g_exp = st.slider("Expiry", 0.0, 5.0, 1.0, 0.1)
        g_urg = st.slider("Urgency", 0.0, 5.0, 1.0, 0.1)
        g_dist = st.slider("Distance", 0.0, 5.0, 0.5, 0.1)

    st.markdown("### 🚚 Fleet & constraints")
    vehicles = st.slider("Number of vehicles", 1, 10, 4)
    capacity = st.slider("Vehicle capacity (meals)", 20, 1000, 250, 10)
    speed = st.slider("Average speed (km/h)", 5, 80, 25)
    max_dist = st.slider("Max donor→NGO distance (km)", 1, 60, 25)
    with st.expander("Advanced"):
        lead = st.slider("Dispatch & loading time (min)", 0, 120, 10,
                         help="Added to the depot→donor drive when checking pickup deadlines.")
        service = st.slider("Service time per stop (min)", 0, 30, 5)
        k_nn = st.slider("Road graph: neighbours per node (k)", 1, 10, 4)
        road_factor = st.slider("Road circuity factor", 1.0, 2.0, 1.3, 0.05)
        depot_lat = st.number_input("Depot latitude", value=CBE_CENTER[0], format="%.4f")
        depot_lon = st.number_input("Depot longitude", value=CBE_CENTER[1], format="%.4f")
        new_url = st.text_input("Backend URL", ss.api_url)
        if new_url != ss.api_url:
            ss.api_url = new_url
            st.rerun()

    st.markdown("### 🧪 Data")
    c1, c2 = st.columns(2)
    if c1.button("Load demo", use_container_width=True, type="primary",
                 help="Reset and load a realistic Coimbatore scenario"):
        try:
            nd, nn, _ = client.load_demo(DEMO_FILE)
            ss.match = ss.routes = None
            flash("success", f"Loaded Coimbatore demo: {nd} donors and {nn} NGOs.")
        except (ApiError, OSError, KeyError) as exc:
            flash("error", f"Could not load demo data: {exc}")
        st.rerun()
    if c2.button("Reset", use_container_width=True, help="Delete all donors, NGOs, matches and routes"):
        if safe(client.reset) is not None:
            ss.match = ss.routes = None
            flash("success", "All data cleared.")
        st.rerun()

DEPOT = (depot_lat, depot_lon)
match_params = {
    "speed_kmh": float(speed), "max_distance_km": float(max_dist), "pickup_lead_minutes": float(lead),
    "k_neighbours": int(k_nn), "road_factor": float(road_factor),
    "depot": {"lat": depot_lat, "lon": depot_lon},
    "weights": {"travel_cost_per_km": w_travel, "wastage_penalty": w_waste,
                "expiry_risk_weight": w_risk, "urgency_weight": w_urg},
    "greedy_weights": {"expiry": g_exp, "urgency": g_urg, "distance": g_dist},
}

show_flash()

if not health:
    hero("🍽️ ShareAPlate", "Food Rescue & Donation Optimizer")
    st.error(
        "The C++ backend is not reachable. Start it in a separate terminal:\n\n"
        "```\ncd backend\\build\\Release\nshareaplate_server.exe\n```\n"
        "(on Linux/macOS: `./backend/build/shareaplate_server`) and then refresh this page."
    )
    st.stop()


# ============================================================ 1. DONOR PAGE
def page_donor() -> None:
    hero("🍱 Register Donor", "Restaurants, hostels, hotels and events with surplus food")
    left, right = st.columns([1, 1.25], gap="large")
    now = datetime.now()
    with left:
        with st.form("donor_form", clear_on_submit=False):
            name = st.text_input("Donor name *", placeholder="e.g. RS Puram Veg Restaurant")
            c1, c2 = st.columns(2)
            lat = c1.number_input("Latitude *", value=11.0089, format="%.6f", min_value=-90.0, max_value=90.0)
            lon = c2.number_input("Longitude *", value=76.9497, format="%.6f", min_value=-180.0, max_value=180.0)
            c3, c4 = st.columns(2)
            food_type = c3.selectbox("Food type *", ["Veg", "NonVeg"],
                                     format_func=lambda x: "Vegetarian" if x == "Veg" else "Non-Vegetarian")
            qty = c4.number_input("Quantity (meals) *", min_value=1, max_value=100000, value=50, step=5)
            st.markdown("**Food expiry time**")
            c5, c6 = st.columns(2)
            exp_d = c5.date_input("Expiry date", now.date(), key="exp_d")
            exp_t = c6.time_input("Expiry time", (now + timedelta(hours=4)).time().replace(second=0, microsecond=0),
                                  key="exp_t", step=300)
            st.markdown("**Pickup deadline**")
            c7, c8 = st.columns(2)
            pk_d = c7.date_input("Pickup date", now.date(), key="pk_d")
            pk_t = c8.time_input("Pickup time", (now + timedelta(hours=2)).time().replace(second=0, microsecond=0),
                                 key="pk_t", step=300)
            submitted = st.form_submit_button("➕ Register donor", type="primary", use_container_width=True)
        if submitted:
            if not name.strip():
                st.error("Donor name is required.")
            else:
                saved = safe(client.add_donor, {
                    "name": name.strip(), "lat": lat, "lon": lon, "food_type": food_type, "quantity": int(qty),
                    "expiry_time": to_iso(exp_d, exp_t), "pickup_deadline": to_iso(pk_d, pk_t)})
                if saved:
                    ss.match = ss.routes = None
                    st.success(f"Registered donor #{saved['id']}: {saved['name']} ({saved['quantity']} meals).")
    donors = safe(client.donors) or []
    ngos = safe(client.ngos) or []
    with right:
        m = base_map()
        add_entities(m, donors, ngos)
        st_folium(m, height=430, use_container_width=True, returned_objects=[], key="donor_map")
        legend_caption()
    st.markdown(f"#### Registered donors ({len(donors)})")
    if donors:
        df = pd.DataFrame(donors)
        df["expiry_time"] = df["expiry_time"].str.replace("T", " ")
        df["pickup_deadline"] = df["pickup_deadline"].str.replace("T", " ")
        st.dataframe(df[["id", "name", "food_type", "quantity", "pickup_deadline", "expiry_time", "lat", "lon"]],
                     hide_index=True, use_container_width=True)
    else:
        st.info("No donors yet. Fill in the form or click **Load demo** in the sidebar.")


# ============================================================== 2. NGO PAGE
def page_ngo() -> None:
    hero("🏠 Register NGO", "Shelters, orphanages, old-age homes and community kitchens")
    left, right = st.columns([1, 1.25], gap="large")
    with left:
        with st.form("ngo_form"):
            name = st.text_input("NGO name *", placeholder="e.g. Ukkadam Night Shelter")
            c1, c2 = st.columns(2)
            lat = c1.number_input("Latitude *", value=10.9925, format="%.6f", min_value=-90.0, max_value=90.0)
            lon = c2.number_input("Longitude *", value=76.9614, format="%.6f", min_value=-180.0, max_value=180.0)
            c3, c4 = st.columns(2)
            need = c3.number_input("Required quantity (meals) *", min_value=1, max_value=100000, value=80, step=5)
            storage = c4.number_input("Storage capacity (meals) *", min_value=1, max_value=100000, value=100, step=5)
            pref = st.selectbox("Food preference *", ["Any", "Veg", "NonVeg"],
                                format_func={"Any": "Any (Veg or Non-Veg)", "Veg": "Vegetarian only",
                                             "NonVeg": "Non-Vegetarian only"}.get)
            urgency = st.slider("Urgency level *", 1, 5, 3,
                                help="1 = low, 5 = critical (e.g. no food for tonight)")
            submitted = st.form_submit_button("➕ Register NGO", type="primary", use_container_width=True)
        if submitted:
            if not name.strip():
                st.error("NGO name is required.")
            else:
                saved = safe(client.add_ngo, {
                    "name": name.strip(), "lat": lat, "lon": lon, "required_quantity": int(need),
                    "food_preference": pref, "storage_capacity": int(storage), "urgency": int(urgency)})
                if saved:
                    ss.match = ss.routes = None
                    st.success(f"Registered NGO #{saved['id']}: {saved['name']}.")
                    if storage < need:
                        st.info(f"Note: it can accept at most {int(storage)} meals (storage limit).")
    donors = safe(client.donors) or []
    ngos = safe(client.ngos) or []
    with right:
        m = base_map()
        add_entities(m, donors, ngos)
        st_folium(m, height=430, use_container_width=True, returned_objects=[], key="ngo_map")
        legend_caption()
    st.markdown(f"#### Registered NGOs ({len(ngos)})")
    if ngos:
        df = pd.DataFrame(ngos)
        df["can_accept"] = df[["required_quantity", "storage_capacity"]].min(axis=1)
        st.dataframe(df[["id", "name", "food_preference", "required_quantity", "storage_capacity",
                         "can_accept", "urgency", "lat", "lon"]], hide_index=True, use_container_width=True)
    else:
        st.info("No NGOs yet. Fill in the form or click **Load demo** in the sidebar.")


# ========================================================== 3. MATCHING PAGE
def comparison_frame(comparison: list[dict]) -> pd.DataFrame:
    rows = []
    for c in comparison:
        rows.append({
            "algorithm": c["algorithm"], "Algorithm": ALGO_LABELS[c["algorithm"]],
            "Delivered": c["total_delivered"], "Wasted": c["total_wasted"], "Spoiled": c["total_spoiled"],
            "Unmet demand": c["unmet_demand"], "Pairs": c["matched_pairs"],
            "Direct km": round(c["total_distance_km"], 1), "Meal·km": round(c["meal_km"], 0),
            "Efficiency %": round(c["efficiency_pct"], 1), "Total cost": round(c["objective"]["total_cost"], 1),
        })
    return pd.DataFrame(rows)


def page_matching() -> None:
    hero("🔗 Run Matching", "Optimised donor → NGO allocation with explanations")
    c1, c2 = st.columns([2, 1])
    algo = c1.selectbox("Algorithm to apply", list(ALGO_LABELS), format_func=ALGO_LABELS.get,
                        help="All four are always computed for comparison; this one is saved and routed.")
    with c2:
        st.write("")
        st.write("")
        run = st.button("▶️ Run matching", type="primary", use_container_width=True)
    with st.expander("ℹ️ How each algorithm decides"):
        st.markdown(
            "- **Feasibility (all algorithms):** food type compatible · distance ≤ limit · not expired · "
            "vehicle reaches donor before pickup deadline · food still fresh on arrival.\n"
            "- **Greedy:** a priority queue pops the pair with the highest "
            "`wE·1/(1+hours left) + wU·urgency/5 − wD·km/maxKm` and ships as much as fits.\n"
            "- **Hopcroft-Karp:** maximum number of one-to-one donor–NGO pairs (BFS layers + DFS augmenting paths).\n"
            "- **Min-Cost Flow (SPFA):** minimises `travel + wastage·wasted + risk·shelf-life risk − urgency bonus` "
            "subject to donor quantity, NGO need and storage capacity.\n"
            "- **Naive:** first NGO in registration order with room — the baseline for comparison."
        )
    if run:
        with st.spinner("Building road graph, running Dijkstra and 4 matching algorithms in C++…"):
            res = safe(client.match, {**match_params, "algorithm": algo})
        if res:
            ss.match, ss.routes = res, None
            s = res["summary"]
            st.success(f"{ALGO_LABELS[algo]}: {s['total_delivered']} meals matched in "
                       f"{s['matched_pairs']} shipments ({res['runtime_ms']:.0f} ms).")

    res = ss.match
    if not res:
        st.info("Click **Run matching** to compute allocations.")
        return
    s, obj = res["summary"], res["objective"]
    k = st.columns(5)
    k[0].metric("Meals delivered", f"{s['total_delivered']:,}")
    k[1].metric("Meals wasted", f"{s['total_wasted']:,}",
                help="Fresh food not delivered (leftover or spoiled in transit)")
    k[2].metric("Unmet NGO demand", f"{s['unmet_demand']:,}")
    k[3].metric("Matching efficiency", f"{s['efficiency_pct']:.1f}%",
                help="delivered ÷ min(available food, NGO demand)")
    k[4].metric("Objective cost", f"{obj['total_cost']:,.0f}")
    if s["total_expired_at_start"]:
        st.warning(f"{s['total_expired_at_start']} meals were already expired before matching and were excluded.")

    st.markdown("#### Suggested matches")
    allocs = res["allocations"]
    if allocs:
        df = pd.DataFrame(allocs)
        df["shelf life on arrival"] = (df["shelf_life_at_delivery_min"] / 60).round(1).astype(str) + " h"
        df["distance_km"] = df["distance_km"].round(2)
        df["travel_minutes"] = df["travel_minutes"].round(0).astype(int)
        cols = ["donor_name", "ngo_name", "quantity", "distance_km", "travel_minutes",
                "shelf life on arrival", "explanation"]
        if df["spoiled"].any():
            cols.insert(3, "spoiled")
        st.dataframe(df[cols].rename(columns={
            "donor_name": "Donor", "ngo_name": "NGO", "quantity": "Meals", "distance_km": "Road km",
            "travel_minutes": "Travel min", "explanation": "Why"}), hide_index=True, use_container_width=True)
    else:
        st.warning("No feasible matches. Check the notes below — maybe all food is expired or too far away.")

    if res.get("notes"):
        with st.expander(f"📝 Notes & unmatched food ({len(res['notes'])})", expanded=False):
            for n in res["notes"]:
                st.write("• " + n)

    left, right = st.columns([1.3, 1], gap="large")
    with left:
        st.markdown("#### Allocation map")
        donors, ngos = safe(client.donors) or [], safe(client.ngos) or []
        m = base_map()
        add_entities(m, donors, ngos, DEPOT)
        max_q = max([a["quantity"] for a in allocs] or [1])
        for a in allocs:
            folium.PolyLine(
                [(a["donor_lat"], a["donor_lon"]), (a["ngo_lat"], a["ngo_lon"])],
                weight=2 + 6 * a["quantity"] / max_q, opacity=0.75,
                color="#9aa0a6" if a["spoiled"] else "#2a9d8f",
                dash_array="6" if a["spoiled"] else None,
                tooltip=f"{a['donor_name']} → {a['ngo_name']}: {a['quantity']} meals",
            ).add_to(m)
        st_folium(m, height=460, use_container_width=True, returned_objects=[], key="match_map")
        st.caption("Line thickness = meals sent (straight lines; real paths are on the Route Map).")
    with right:
        st.markdown("#### Algorithm comparison")
        cdf = comparison_frame(res["comparison"])
        fig = go.Figure()
        fig.add_bar(name="Delivered", x=cdf["Algorithm"], y=cdf["Delivered"], marker_color="#2a9d8f")
        fig.add_bar(name="Wasted", x=cdf["Algorithm"], y=cdf["Wasted"], marker_color="#e76f51")
        fig.update_layout(barmode="group", height=320, margin=dict(l=10, r=10, t=10, b=10),
                          legend=dict(orientation="h", y=1.1), yaxis_title="Meals")
        st.plotly_chart(fig, use_container_width=True)
        st.dataframe(cdf[["Algorithm", "Delivered", "Wasted", "Efficiency %", "Total cost"]],
                     hide_index=True, use_container_width=True)
    st.caption(f"Graph: {res['graph']['nodes']} nodes, {res['graph']['edges']} edges · "
               f"{res['feasible_pairs']} feasible donor–NGO pairs · matched at {res['parameters']['now']}")


# ============================================================ 4. ROUTE PAGE
def page_routes() -> None:
    hero("🗺️ Route Map", "Pickup-and-delivery routes: nearest neighbour + 2-opt on the Dijkstra distance matrix")
    if not ss.match:
        stats = safe(client.stats) or {}
        if stats.get("has_match"):
            st.info("A previous matching result exists on the server. Routes will use it.")
        else:
            st.warning("Run matching first (page 3).")
            return
    c1, c2 = st.columns([3, 1])
    c1.markdown(f"<span class='sap-pill'>🚚 {vehicles} vehicles</span>"
                f"<span class='sap-pill'>📦 {capacity} meals each</span>"
                f"<span class='sap-pill'>⏱ {speed} km/h</span>"
                f"<span class='sap-pill'>🛑 {service} min per stop</span>",
                unsafe_allow_html=True)
    c1.caption("Change these in the sidebar, then generate routes again.")
    if c2.button("🚚 Generate routes", type="primary", use_container_width=True):
        with st.spinner("Planning routes in C++…"):
            r = safe(client.route, {"vehicles": vehicles, "vehicle_capacity": capacity, "speed_kmh": float(speed),
                                    "service_minutes": float(service), "depot": {"lat": depot_lat, "lon": depot_lon}})
        if r:
            ss.routes = r
            st.success(f"Planned {r['summary']['vehicles_used']} active route(s), "
                       f"{r['summary']['total_distance_km']:.1f} km in total.")
    r = ss.routes
    if not r:
        st.info("Click **Generate routes**.")
        return
    s = r["summary"]
    k = st.columns(5)
    k[0].metric("Total distance", f"{s['total_distance_km']:.1f} km")
    k[1].metric("Distance saved", f"{s['distance_saved_km']:.1f} km",
                help="vs. one separate depot→donor→NGO→depot trip per shipment")
    k[2].metric("Longest route", f"{s['longest_route_minutes']:.0f} min")
    k[3].metric("Vehicles used", f"{s['vehicles_used']} / {len(r['routes'])}")
    k[4].metric("Late stops", s["late_stops"])
    if s["late_stops"]:
        st.warning(f"{s['late_stops']} stop(s) are late (after pickup deadline or after expiry). "
                   "Add vehicles, increase speed, or lower the max distance.")

    dep = (r["parameters"]["depot"]["lat"], r["parameters"]["depot"]["lon"])
    m = base_map(dep)
    add_entities(m, safe(client.donors) or [], safe(client.ngos) or [], dep)
    for route in r["routes"]:
        if len(route["stops"]) <= 2:
            continue
        color = VEHICLE_COLORS[(route["vehicle_id"] - 1) % len(VEHICLE_COLORS)]
        folium.PolyLine(route["path"], color=color, weight=5, opacity=0.85,
                        tooltip=f"Vehicle {route['vehicle_id']}: {route['distance_km']:.1f} km").add_to(m)
        for i, stp in enumerate(route["stops"][1:-1] if r["parameters"]["return_to_depot"] else route["stops"][1:],
                                start=1):
            border = "#d00000" if stp["late"] else "white"
            folium.Marker(
                [stp["lat"], stp["lon"]],
                icon=folium.DivIcon(html=(
                    f"<div style='background:{color};color:white;border:2px solid {border};border-radius:50%;"
                    f"width:24px;height:24px;text-align:center;font-weight:700;font-size:12px;line-height:20px;"
                    f"transform:translate(8px,-30px)'>{i}</div>")),
                tooltip=f"V{route['vehicle_id']} stop {i}: {stp['type']} {stp['quantity']} @ {stp['label']} "
                        f"({stp['arrival'][11:]}){' LATE' if stp['late'] else ''}",
            ).add_to(m)
    st_folium(m, height=560, use_container_width=True, returned_objects=[], key="route_map")
    st.caption("Coloured lines follow the shortest paths found by Dijkstra on the road graph. "
               "Numbers show the stop order per vehicle.")

    st.markdown("#### Route details")
    summary = pd.DataFrame([{
        "Vehicle": f"V{x['vehicle_id']}", "Stops": max(0, len(x["stops"]) - 2),
        "Meals": x["meals_delivered"], "Distance km": round(x["distance_km"], 2),
        "Time min": round(x["duration_minutes"], 0), "NN km (before 2-opt)": round(x["nearest_neighbour_km"], 2),
        "2-opt moves": x["two_opt_improvements"], "Late": x["late_stops"]} for x in r["routes"]])
    st.dataframe(summary, hide_index=True, use_container_width=True)
    tabs = st.tabs([f"Vehicle {x['vehicle_id']}" for x in r["routes"]])
    for tab, route in zip(tabs, r["routes"]):
        with tab:
            if len(route["stops"]) <= 2:
                st.info("Idle — no shipments assigned to this vehicle.")
                continue
            rows = [{"#": i, "Arrival": stp["arrival"].replace("T", " "), "Action": stp["type"].title(),
                     "Place": stp["label"], "Meals": stp["quantity"] or None, "Load after": stp["load_after"],
                     "Shipment": f"{stp.get('donor_name', '')} → {stp.get('ngo_name', '')}" if stp["type"] != "depot" else "",
                     "Status": "⚠️ LATE" if stp["late"] else "✓"} for i, stp in enumerate(route["stops"])]
            st.dataframe(pd.DataFrame(rows), hide_index=True, use_container_width=True)


# ========================================================= 5. ANALYTICS PAGE
def page_analytics() -> None:
    hero("📊 Analytics Dashboard", "Impact of optimisation versus naive matching")
    st_ = safe(client.stats)
    if not st_:
        return
    if not st_["has_match"]:
        st.info("Register data (or load the demo) and run matching to see the full dashboard.")
    row1 = st.columns(5)
    row1[0].metric("Registered donors", st_["total_donors"])
    row1[1].metric("Registered NGOs", st_["total_ngos"])
    row1[2].metric("Food available (meals)", f"{st_['total_food_available']:,}")
    row1[3].metric("Food donated (meals)", f"{st_['total_food_donated']:,}")
    row1[4].metric("Food wasted (meals)", f"{st_['total_food_wasted']:,}",
                   help="Leftover + spoiled + already expired before matching")
    row2 = st.columns(4)
    row2[0].metric("Total distance travelled", f"{st_['total_distance_km']:.1f} km",
                   help="From the latest route plan" if st_["has_routes"] else "Generate routes to fill this in")
    row2[1].metric("Estimated distance saved", f"{st_['distance_saved_km']:.1f} km")
    row2[2].metric("Successful matches", st_["successful_matches"])
    row2[3].metric("Matching efficiency", f"{st_['matching_efficiency_pct']:.1f}%")
    if st_["has_match"]:
        st.caption(f"Latest matching: {ALGO_LABELS.get(st_.get('algorithm', ''), '')} at "
                   f"{st_.get('matched_at', '').replace('T', ' ')}")

    if not st_["comparison"]:
        return
    cdf = comparison_frame(st_["comparison"])
    st.divider()
    st.markdown("### Naive vs optimised matching")
    a, b = st.columns(2, gap="large")
    with a:
        long = cdf.melt(id_vars=["algorithm", "Algorithm"], value_vars=["Delivered", "Wasted", "Unmet demand"],
                        var_name="Measure", value_name="Meals")
        fig = px.bar(long, x="Measure", y="Meals", color="algorithm", barmode="group",
                     color_discrete_map=ALGO_COLORS, labels={"algorithm": ""},
                     title="Meals delivered, wasted and demand left unmet")
        fig.for_each_trace(lambda t: t.update(name=ALGO_LABELS[t.name]))
        fig.update_layout(height=380, legend=dict(orientation="h", y=-0.2), margin=dict(t=50, b=10))
        st.plotly_chart(fig, use_container_width=True)
    with b:
        fig = px.bar(cdf, x="Algorithm", y="Total cost", color="algorithm", color_discrete_map=ALGO_COLORS,
                     title="Objective: total cost (lower is better)", text_auto=".0f")
        fig.update_layout(height=380, showlegend=False, margin=dict(t=50, b=10))
        st.plotly_chart(fig, use_container_width=True)
    c, d = st.columns(2, gap="large")
    with c:
        fig = px.bar(cdf, x="Algorithm", y="Efficiency %", color="algorithm", color_discrete_map=ALGO_COLORS,
                     title="Matching efficiency", text_auto=".1f", range_y=[0, 105])
        fig.update_layout(height=360, showlegend=False, margin=dict(t=50, b=10))
        st.plotly_chart(fig, use_container_width=True)
    with d:
        fig = px.bar(cdf, x="Algorithm", y="Meal·km", color="algorithm", color_discrete_map=ALGO_COLORS,
                     title="Transport effort (meals × km, lower is better)", text_auto=".0f")
        fig.update_layout(height=360, showlegend=False, margin=dict(t=50, b=10))
        st.plotly_chart(fig, use_container_width=True)

    st.markdown("### Food saved vs wasted")
    e, f, g = st.columns(3, gap="large")
    with e:
        saved, wasted = st_["total_food_donated"], st_["total_food_wasted"]
        fig = go.Figure(go.Pie(labels=["Donated", "Wasted"], values=[saved, wasted], hole=0.55,
                               marker_colors=["#2a9d8f", "#e76f51"]))
        fig.update_layout(title="Latest applied matching", height=320, margin=dict(t=50, b=10))
        st.plotly_chart(fig, use_container_width=True)
    with f:
        naive = cdf.set_index("algorithm").loc["naive"]
        best = cdf.set_index("algorithm").loc["min_cost_flow"]
        fig = go.Figure()
        for label, row, col in [("Naive", naive, ALGO_COLORS["naive"]), ("Min-Cost Flow", best, ALGO_COLORS["min_cost_flow"])]:
            fig.add_bar(name=label, x=["Delivered", "Wasted", "Spoiled"],
                        y=[row["Delivered"], row["Wasted"], row["Spoiled"]], marker_color=col)
        fig.update_layout(barmode="group", title="Naive vs Min-Cost Flow", height=320,
                          margin=dict(t=50, b=10), legend=dict(orientation="h", y=-0.2))
        st.plotly_chart(fig, use_container_width=True)
    with g:
        fig = go.Figure(go.Pie(labels=["Vegetarian", "Non-Vegetarian"],
                               values=[st_["veg_food"], st_["nonveg_food"]], hole=0.55,
                               marker_colors=["#52b788", "#e63946"]))
        fig.update_layout(title="Available food by type", height=320, margin=dict(t=50, b=10))
        st.plotly_chart(fig, use_container_width=True)

    if st_["has_routes"]:
        st.markdown("### Routing distance")
        rd = pd.DataFrame({
            "Strategy": ["Separate trip per shipment", "Nearest neighbour", "Nearest neighbour + 2-opt (final)"],
            "km": [st_["separate_trips_km"], st_["nearest_neighbour_km"], st_["total_distance_km"]]})
        fig = px.bar(rd, x="km", y="Strategy", orientation="h", text_auto=".1f", color="Strategy",
                     color_discrete_sequence=["#9aa0a6", "#f4a261", "#2a9d8f"])
        fig.update_layout(height=260, showlegend=False, margin=dict(t=10, b=10), yaxis_title="")
        st.plotly_chart(fig, use_container_width=True)

    if st_.get("objective"):
        o = st_["objective"]
        st.markdown("### Cost breakdown of the applied result")
        bd = pd.DataFrame({"Component": ["Travel", "Wastage", "Expiry risk", "Urgency bonus (−)"],
                           "Value": [o["travel_cost"], o["wastage_cost"], o["expiry_risk_cost"], -o["urgency_bonus"]]})
        fig = px.bar(bd, x="Component", y="Value", color="Component", text_auto=".0f",
                     color_discrete_sequence=["#457b9d", "#e76f51", "#f4a261", "#2a9d8f"])
        fig.update_layout(height=320, showlegend=False, margin=dict(t=10, b=10))
        st.plotly_chart(fig, use_container_width=True)

    with st.expander("Full comparison table"):
        st.dataframe(cdf.drop(columns=["algorithm"]), hide_index=True, use_container_width=True)


{
    "1. Register Donor": page_donor,
    "2. Register NGO": page_ngo,
    "3. Run Matching": page_matching,
    "4. Route Map": page_routes,
    "5. Analytics Dashboard": page_analytics,
}[page]()
