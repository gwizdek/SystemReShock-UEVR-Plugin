"""Puts items into the player's inventory.

The game's own developer cheat, CON_Hacker_C.GrantItem("Name Count"), does nothing in the
Shipping build: it finds the item class with CoreGameFunctionLibrary.GetBlueprintClasses,
which returns no classes there. give() makes the call the cheat ends with:
COMP_Inventory_C.GrantItem on the pawn's inventory, with the item class and a count.
"""
import re

import uevr

ITEMS_PATH = "/Game/Blueprints/Inventory/Items/"
INVENTORY_FIELD = "COMP_HackerInventory"

# Members of the user-defined struct STRUCT_HardItemParams. Blueprint struct members keep a
# number and an ID in their names; these are from the cooked asset (CON_Hacker.GrantItem
# bytecode). The UEVR MCP type API cannot list the members of a user-defined struct.
ITEM_CLASS_MEMBER = "ItemClass_3_01EE21D44E1DD8DA5C524AB06895108B"
COUNT_MEMBER = "Count_6_87A0BD234069F7B9A42C4580EC90AD3D"


def item_classes():
    """{class name without _C: class address} for every loaded item class."""
    found = {}
    for result in uevr.get("/explorer/search", query=ITEMS_PATH, limit=3000)["results"]:
        if result["className"] == "BlueprintGeneratedClass":
            name = result["fullName"].split(".")[-1]
            found[re.sub(r"_C$", "", name)] = result["address"]
    return found


def find_class(text):
    """(name, address) of the item class whose name contains text. An exact name wins. Base
    classes and the *Manager helper classes that hold a hand-held item count only by exact name.
    Raises with the candidates when the text matches more than one class."""
    classes = item_classes()
    wanted = text.lower()
    exact = [n for n in classes if n.lower() == wanted]
    matches = exact or [n for n in classes if wanted in n.lower()
                        and not n.endswith("_Base") and not n.endswith("Manager")]
    if len(matches) == 1:
        return matches[0], classes[matches[0]]
    if not matches:
        raise RuntimeError(f"no item class contains '{text}'")
    raise RuntimeError(f"'{text}' matches {len(matches)} classes: {', '.join(sorted(matches))}")


def held(name):
    """How many of the item the inventory holds (the Count of each stack added up)."""
    total = 0
    for result in uevr.get("/explorer/search", query=name + "_C_", limit=200)["results"]:
        if result["className"] == name + "_C" and INVENTORY_FIELD in result["fullName"]:
            total += uevr.field(result["address"], "Count") or 0
    return total


def give(text, count=1):
    """Adds count items of the class matching text. Returns (name, held before, held after)."""
    name, address = find_class(text)
    inventory = uevr.field_address(uevr.player()["pawn"]["address"], INVENTORY_FIELD)
    before = held(name)
    reply = uevr.post("/explorer/method", {
        "address": inventory, "methodName": "GrantItem",
        "args": {"ItemParams": {ITEM_CLASS_MEMBER: address, COUNT_MEMBER: count}},
    })
    if not reply.get("outParams", {}).get("Result"):
        raise RuntimeError(f"the inventory refused {count} x {name} (full?)")
    return name, before, held(name)
