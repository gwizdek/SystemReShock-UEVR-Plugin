"""Weapon auto-equip: moving a weapon inside the MFD inventory must not equip it.

The game equips an item when it lands in a bag slot and nothing is equipped:
InventoryBag.CreateItemInSlot checks the item's ShouldAutoEquip (its AutoEquip or ForceEquip
flag, true for weapons) and calls SetEquipSlotActive, which the inventory allows while no weapon
is equipped (COMP_HackerInventory.HasReachedEquipCapacity). Dropping a weapon in the MFD puts it
into a slot again, so an empty-handed player gets the weapon drawn in VR.

What it checks, empty-handed in the default display:
- the trigger picks the first weapon up onto the cursor, and that does not equip it;
- the trigger drops it on free cells elsewhere in the grid, where it lands;
- nothing is equipped for a second after the drop;
- the weapon's AutoEquip flag is back on afterwards, so picking up a weapon in the world still
  equips it. The plugin turns the flag off only while the item is held on the MFD cursor
  (VRMFDInventory);
- choosing "Equip" in the weapon's context menu (grip, then trigger) still equips it.

The test save is test-save_weapon-auto-equip: Save 3 with the weapon holstered. Needs: the game
running with UEVR and the UEVR MCP plugin, tools/WmrSimHost running (`run 0`). See
.claude/rules/automatic-tests.md.

    python tests\\features\\weapon-auto-equip\\test_weapon_auto_equip.py
"""
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "test-scripts"))

import game_session  # noqa: E402
import test_saves  # noqa: E402
import vr_input  # noqa: E402
from game_api import uevr  # noqa: E402
from hand_pointer import HAND, HandPointer  # noqa: E402
from inventory import Inventory, equipped_weapon, holster_weapon, settled_equipped_weapon  # noqa: E402
from mfd import TAB_INVENTORY, Mfd  # noqa: E402
from mfd_actions import open_tab  # noqa: E402
from report import Report  # noqa: E402
from uevr_settings import ATTACH_LERP, mod_value  # noqa: E402
from waits import stays, wait_until  # noqa: E402

FEATURE = "weapon-auto-equip"
SOURCE_SAVE = "Save 3"
# How long nothing may get equipped after the drop. The equip happens in the same frame.
NO_EQUIP_WINDOW_S = 1.0


def open_inventory(report):
    mfd = Mfd()
    mfd.toggle()
    wait_until(mfd.is_open, bool)
    pointer = HandPointer(mfd)
    pointer.calibrate()
    if mfd.tab() != TAB_INVENTORY and not report.check("trigger opens the inventory tab",
                                                       open_tab(mfd, pointer, TAB_INVENTORY)):
        return None, None
    return mfd, pointer


def pick_up_weapon(report, mfd, pointer, inventory, cells):
    slot, address, name = inventory.first_weapon(cells)
    pointer.aim(inventory.cell_target(*inventory.coords(slot), name))
    vr_input.click_trigger(HAND)
    held = wait_until(mfd.cursor_item, lambda v: v is not None)
    report.check("trigger picks the weapon up", held == name, f"{name} from slot {slot}")
    report.check("picking it up does not equip it", equipped_weapon() is None, f"equipped {equipped_weapon()}")
    return slot, address, name


def drop_weapon(report, mfd, pointer, inventory, cells, picked):
    slot, address, name = picked
    size = inventory.size(address)
    origin = inventory.coords(slot)
    old_cells = {inventory.slot(origin[0] + i, origin[1] + j) for j in range(size[1]) for i in range(size[0])}
    spot = inventory.free_spot(size, cells, avoid=old_cells)
    if not report.check("a free place for the weapon", spot is not None, f"size {size}"):
        return None
    pointer.aim(inventory.drop_target(*spot, size, f"cells at {spot}"))
    vr_input.click_trigger(HAND)
    wait_until(mfd.cursor_item, lambda v: v is None)
    landed = inventory.item_at(inventory.slot(*spot))
    report.check("trigger drops the weapon on the free cells", landed and landed[0] == address, f"at {spot}")
    kept, equipped = stays(equipped_weapon, lambda v: v is None, NO_EQUIP_WINDOW_S)
    report.check("dropping the weapon does not equip it", kept, f"equipped {equipped}")
    flag = wait_until(lambda: uevr.field(address, "AutoEquip"), bool)
    report.check("the weapon's AutoEquip flag is back on", flag is True)
    return spot


def equip_from_context_menu(report, mfd, pointer, inventory, spot, name):
    pointer.aim(inventory.cell_target(*spot, name))
    vr_input.click_grip(HAND)
    if not report.check("grip opens the weapon's context menu", wait_until(mfd.context_menu_open, bool)):
        return
    entry = next((e for e in mfd.context_entries() if e.name == "CONTEXT_Equip_C"), None)
    if not report.check("the context menu offers Equip", entry is not None):
        return
    pointer.aim(entry)
    vr_input.click_trigger(HAND)
    equipped = wait_until(equipped_weapon, lambda v: v is not None)
    report.check('"Equip" in the context menu equips the weapon', equipped == name, f"equipped {equipped}")


def run(report):
    report.begin("drag and drop a weapon while empty-handed")
    started = time.perf_counter()
    game_session.start_level(test_saves.ensure(FEATURE, SOURCE_SAVE, prepare=holster_weapon))
    start = settled_equipped_weapon()
    if not report.check("the player starts empty-handed", start is None, f"equipped {start}"):
        return
    mfd, pointer = open_inventory(report)
    if mfd is None:
        return
    inventory = Inventory(mfd)
    cells = inventory.snapshot()
    picked = pick_up_weapon(report, mfd, pointer, inventory, cells)
    spot = drop_weapon(report, mfd, pointer, inventory, cells, picked)
    if spot is not None:
        equip_from_context_menu(report, mfd, pointer, inventory, spot, picked[2])
    print(f"  {pointer.poses} hand poses, {time.perf_counter() - started:.0f} s with setup")
    mfd.toggle()


def main():
    report = Report("Weapon auto-equip")
    with mod_value(ATTACH_LERP, False):
        try:
            run(report)
        except Exception as error:  # noqa: BLE001 - one failed step is a failed check
            report.error("run", error)
    return report.summary()


if __name__ == "__main__":
    sys.exit(main())
