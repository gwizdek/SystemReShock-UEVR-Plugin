"""The player's main inventory grid in the MFD: items, free cells and cell positions on screen.

Slots are numbered row by row from the top-left cell. An item covers a rectangle of cells; its
slot is the top-left one. Positions are viewport pixels, as in mfd.py.
"""
from game_api import class_name, out, pawn, uevr
from mfd import TOLERANCE_SHARE, Target
from waits import wait_stable, wait_until


def equipped_weapon():
    """Class name of the weapon the player has equipped, or None when empty-handed."""
    inventory = uevr.field_address(pawn(), "COMP_HackerInventory")
    return class_name(out(inventory, "GetEquippedWeapon").get("Weapon"))


def settled_equipped_weapon():
    """The equipped weapon once loading has finished with it. Right after a load the game reports
    none and equips the saved weapon a moment later."""
    return wait_stable(equipped_weapon, quiet_s=1.5, timeout_s=6.0)


def holster_weapon():
    """Makes the player empty-handed with the game's own holster toggle (setup, not under test)."""
    if settled_equipped_weapon() is None:
        return
    uevr.call(uevr.field_address(pawn(), "COMP_HackerInventory"), "ToggleWeaponEquipState")
    wait_until(equipped_weapon, lambda v: v is None)


class Inventory:
    def __init__(self, mfd):
        panel = uevr.field_address(mfd.hud, "WIDGET_MainInventoryPanel")
        self.bag = uevr.field_address(panel, "InventoryBag")
        self.grid = uevr.field_address(panel, "MESH_Inventory")
        self.width = out(self.bag, "GetGridWidth")["Result"]
        self.height = out(self.bag, "GetGridHeight")["Result"]

    def item_at(self, slot):
        """The item covering a slot as (address, class name), or None."""
        item = out(self.bag, "GetSlotItem", {"SlotIndex": slot}).get("Item")
        return (item["address"], item["className"]) if isinstance(item, dict) else None

    def snapshot(self):
        """Reads the whole grid once: a list with (address, class name) or None per slot."""
        return [self.item_at(slot) for slot in range(self.width * self.height)]

    def items(self, cells=None):
        """{top-left slot: (address, class name)} for every item, from a snapshot."""
        found = {}
        for slot, item in enumerate(cells or self.snapshot()):
            if item and item[0] not in {address for address, _ in found.values()}:
                found[slot] = item  # the first slot of an item in row order is its top-left
        return found

    def first_weapon(self, cells=None):
        """(slot, address, class name) of the first equippable item."""
        for slot, (address, name) in sorted(self.items(cells).items()):
            if out(address, "IsEquippable").get("Result"):
                return slot, address, name
        raise RuntimeError("the inventory has no weapon")

    def size(self, address):
        size = out(address, "GetRotatedGridSize")["Result"]
        return size["X"], size["Y"]

    def coords(self, slot):
        coords = out(self.bag, "GetGridCoordinatesFromSlotIndex", {"SlotIndex": slot})["GridCoords"]
        return coords["X"], coords["Y"]

    def slot(self, x, y):
        return y * self.width + x

    def free_spot(self, size, cells, avoid=()):
        """Top-left (x, y) of the first rectangle of `size` cells that is empty in the snapshot
        `cells` and overlaps no slot in `avoid`, or None."""
        for y in range(self.height - size[1] + 1):
            for x in range(self.width - size[0] + 1):
                covered = [self.slot(x + i, y + j) for j in range(size[1]) for i in range(size[0])]
                if not any(c in avoid or cells[c] for c in covered):
                    return x, y
        return None

    def cell_target(self, x, y, name):
        """The centre of cell (x, y) on screen: where to point to pick up the item on it."""
        return self._grid_point(x, y, (0.5, 0.5), name)

    def drop_target(self, x, y, size, name):
        """Where to point to drop a held item of `size` cells with its top-left on (x, y).

        The game centres a held item on the cursor (WIDGET_PlayerHUD.UpdateCursorGridCoordinatesForBag
        shifts the cursor by half a cell for an even size). Measured: holding a 2x2 item, the
        centre of cell (4, 2) puts its top-left on (3, 1). So the centre of cell
        (x + w // 2, y + h // 2) puts the top-left on (x, y), away from any cell edge."""
        return self.cell_target(x + size[0] // 2, y + size[1] // 2, name)

    def _grid_point(self, x, y, offset, name):
        point = out(self.grid, "GetProjectedCellLocationFromGridCoordinates",
                    {"GridCoords": {"X": x, "Y": y}, "CursorGridOffset": {"X": offset[0], "Y": offset[1]}})["OutProjectedLocation"]
        box = uevr.call(self.grid, "GetProjectedWindowBounds")
        cell = (box["Max"]["X"] - box["Min"]["X"]) / max(1, self.width)
        return Target(name, (point["X"], point["Y"]), TOLERANCE_SHARE * cell)
