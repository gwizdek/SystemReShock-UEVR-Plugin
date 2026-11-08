"""Calls into the running game through the UEVR MCP plugin's HTTP API.

Reuses the player-character-control skill's uevr.py and simhost.py, so the HTTP client and the
simulator commands exist only once in the repository.
"""
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / ".claude" / "skills" / "player-character-control" / "scripts"))

import simhost  # noqa: E402  (re-exported for the other test scripts)
import uevr  # noqa: E402

_cdo_cache = {}


def method(address, name, args=None):
    """Calls a UFunction and returns the whole reply: {"result": ..., "outParams": {...}}."""
    return uevr.post("/explorer/method", {"address": address, "methodName": name, "args": args or {}})


def out(address, name, args=None):
    """Calls a UFunction and returns its out parameters."""
    return method(address, name, args).get("outParams", {})


def cdo(class_name):
    """Address of a class default object, for example cdo("SlateBlueprintLibrary")."""
    if class_name not in _cdo_cache:
        wanted = f"Default__{class_name}"
        results = uevr.get("/explorer/search", query=wanted, limit=5)["results"]
        _cdo_cache[class_name] = next(r["address"] for r in results if r["fullName"].endswith(wanted))
    return _cdo_cache[class_name]


def pawn():
    return uevr.player()["pawn"]["address"]


def controller():
    return uevr.player()["controller"]["address"]


def game_instance():
    """The engine's GameInstance (GI_SinglePlayer), from the singletons list."""
    singletons = uevr.get("/explorer/singletons")["singletons"]
    return next(s["address"] for s in singletons if s.get("name") == "GameInstance")


def class_name(value):
    """Class name of an object field value, or None for an empty field."""
    return value.get("className") if isinstance(value, dict) else None
