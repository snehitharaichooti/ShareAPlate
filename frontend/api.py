"""Thin client for the ShareAPlate C++ REST API.

All optimisation happens in the C++ backend; this module only sends HTTP
requests and unwraps the {"ok": ..., "data": ... | "error": ...} envelope.
"""
from __future__ import annotations

import json
import os
from datetime import datetime, timedelta
from pathlib import Path
from typing import Any

import requests

DEFAULT_URL = os.environ.get("SHAREAPLATE_API", "http://127.0.0.1:8080")
TIMEOUT = 60  # seconds; matching large datasets can take a moment
ISO = "%Y-%m-%dT%H:%M"


class ApiError(Exception):
    """Raised when the backend is unreachable or returns ok=false."""


class ShareAPlateClient:
    def __init__(self, base_url: str = DEFAULT_URL):
        self.base_url = base_url.rstrip("/")

    # ------------------------------------------------------------------ core
    def _request(self, method: str, path: str, body: dict | None = None) -> Any:
        url = f"{self.base_url}{path}"
        try:
            resp = requests.request(method, url, json=body, timeout=TIMEOUT)
        except requests.ConnectionError as exc:
            raise ApiError(
                f"Cannot reach the backend at {self.base_url}. "
                "Start it first (see README: 'Start the backend')."
            ) from exc
        except requests.Timeout as exc:
            raise ApiError(f"The backend did not answer within {TIMEOUT} s.") from exc
        try:
            payload = resp.json()
        except ValueError as exc:
            raise ApiError(f"Backend returned non-JSON response (HTTP {resp.status_code}).") from exc
        if not payload.get("ok", False):
            raise ApiError(payload.get("error", f"HTTP {resp.status_code}"))
        return payload["data"]

    # ------------------------------------------------------------- endpoints
    def health(self) -> dict:
        return self._request("GET", "/health")

    def add_donor(self, donor: dict) -> dict:
        return self._request("POST", "/donor", donor)

    def add_ngo(self, ngo: dict) -> dict:
        return self._request("POST", "/ngo", ngo)

    def donors(self) -> list[dict]:
        return self._request("GET", "/donors")

    def ngos(self) -> list[dict]:
        return self._request("GET", "/ngos")

    def match(self, params: dict) -> dict:
        return self._request("POST", "/match", params)

    def route(self, params: dict) -> dict:
        return self._request("POST", "/route", params)

    def stats(self) -> dict:
        return self._request("GET", "/stats")

    def reset(self) -> dict:
        return self._request("POST", "/reset", {})

    # ----------------------------------------------------------------- demo
    def load_demo(self, demo_file: Path, now: datetime | None = None) -> tuple[int, int, dict]:
        """Resets the backend and registers the Coimbatore demo scenario.

        Times in the demo file are offsets in minutes from `now`, so the demo
        always contains food that is fresh, about to expire and already expired.
        """
        now = (now or datetime.now()).replace(second=0, microsecond=0)
        data = json.loads(Path(demo_file).read_text(encoding="utf-8"))
        self.reset()
        for d in data["donors"]:
            self.add_donor({
                "name": d["name"], "lat": d["lat"], "lon": d["lon"],
                "food_type": d["food_type"], "quantity": d["quantity"],
                "expiry_time": (now + timedelta(minutes=d["expiry_in_min"])).strftime(ISO),
                "pickup_deadline": (now + timedelta(minutes=d["pickup_in_min"])).strftime(ISO),
            })
        for n in data["ngos"]:
            self.add_ngo({k: n[k] for k in ("name", "lat", "lon", "required_quantity",
                                            "food_preference", "storage_capacity", "urgency")})
        return len(data["donors"]), len(data["ngos"]), data.get("depot", {})
