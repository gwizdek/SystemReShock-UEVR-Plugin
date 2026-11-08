"""Reads and calls into the running game through the UEVR MCP plugin's HTTP API."""
import base64
import json
import urllib.request
from urllib.parse import urlencode

API = "http://127.0.0.1:8899/api"
TIMEOUT_S = 15


def get(path, **query):
    url = API + path + ("?" + urlencode(query) if query else "")
    return _checked(json.load(urllib.request.urlopen(url, timeout=TIMEOUT_S)))


def post(path, body):
    request = urllib.request.Request(API + path, data=json.dumps(body).encode(),
                                     headers={"Content-Type": "application/json"})
    return _checked(json.load(urllib.request.urlopen(request, timeout=TIMEOUT_S)))


def _checked(reply):
    if isinstance(reply, dict) and "error" in reply:
        raise RuntimeError(reply["error"])
    return reply


def call(address, method, args=None):
    body = {"address": address, "methodName": method}
    if args:
        body["args"] = args
    return post("/explorer/method", body).get("result")


def field(address, name):
    return get("/explorer/field", address=address, fieldName=name)["value"]


def field_offset(type_name, name):
    """Byte offset of a field in a class or struct, for example ("/Script/Engine.Actor", "RootComponent")."""
    for item in get("/explorer/type", typeName=type_name)["fields"]:
        if item["name"] == name:
            return item["offset"]
    raise RuntimeError(f"{type_name} has no field {name}")


def lua(code):
    """Runs code in the UEVR MCP plugin's own Lua state and returns its result.
    The state keeps globals between calls. See .claude/skills/uevr-mcp/SKILL.md for its limits."""
    reply = post("/lua/exec", {"code": code})
    if not reply.get("success", True):
        raise RuntimeError(f"Lua failed: {reply}")
    return reply.get("result")


def field_address(address, name):
    value = field(address, name)
    if not isinstance(value, dict) or "address" not in value:
        raise RuntimeError(f"field {name} of {address} is not set")
    return value["address"]


def player():
    """{"controller": {...}, "pawn": {"address", "class"}}"""
    return get("/player")


def pawn_pose():
    """(x, y, z, yaw) of the player's pawn. z is the capsule center, about 82 cm above the floor."""
    pawn = player()["pawn"]["address"]
    loc = call(pawn, "K2_GetActorLocation")
    rot = call(pawn, "K2_GetActorRotation")
    return loc["x"], loc["y"], loc["z"], rot["y"]


def pause_menu():
    """The pause menu widget of the current pawn: the station or pseudospace HUD, or the cyberspace UI."""
    pawn = player()["pawn"]
    ui_field = "CyberspaceUI" if "Avatar" in pawn["class"] else "PlayerHUDWidget"
    return field_address(field_address(pawn["address"], ui_field), "WIDGET_MainMenu_InGame")


def health_locked():
    """True while god mode is on: the pawn's health attribute is locked and cannot change."""
    manager = field_address(player()["pawn"]["address"], "COMP_AttribManager")
    health = call(manager, "GetAttribInstance", {"Attrib": call(manager, "GetHealthAttrib")["address"]})
    return bool(call(health["address"], "IsLocked"))


def set_god_mode(on):
    """Calls the game's own cheat, CON_Hacker_C.SetGodMode, on the player controller. It locks the
    pawn's health. Loading a save clears it. Returns the lock state read back from the game."""
    call(player()["controller"]["address"], "SetGodMode", {"State": bool(on)})
    return health_locked()


def ensure_unpaused():
    """Closes the pause menu. The game opens it when its window loses focus, and while it is
    open the hands and the body do not move; the plugin then also recenters a turned head."""
    try:
        menu = pause_menu()
    except RuntimeError:
        return False
    if not field(menu, "IsMainMenuEnabled"):
        return False
    call(menu, "TrySetMainMenuEnabled", {"NewState": False, "PlayAnimation": False})
    return True


def location(address, component=False):
    loc = call(address, "K2_GetComponentLocation" if component else "K2_GetActorLocation")
    return loc["x"], loc["y"], loc["z"]


def actors(name_filter, limit=2000):
    return get("/world/actors", filter=name_filter, limit=limit).get("actors", [])


def vr_body():
    """The plugin's VR body actor in the current level."""
    for result in get("/explorer/search", query="_BP_VRBody_C /Game/Maps", limit=5)["results"]:
        if result.get("className") == "_BP_VRBody_C":
            return result["address"]
    raise RuntimeError("no VR body in the level (is a save loaded?)")


def trace_down(x, y, top=330.0, bottom=-300.0):
    """Height of the first hit below (x, y), or None."""
    hit = post("/world/line_trace", {"start": {"x": x, "y": y, "z": top}, "end": {"x": x, "y": y, "z": bottom}})
    return top - hit["distance"] if "distance" in hit else None


def screenshot(path, max_width=960):
    """Desktop view of the game as JPEG. It does not show the headset's own rotation."""
    data = get("/screenshot", maxWidth=max_width)["data"]
    with open(path, "wb") as file:
        file.write(base64.b64decode(data))
