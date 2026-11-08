"""MFD virtual mouse: the right hand drives the MFD through the game's own virtual mouse, in any
window mode, resolution and window position.

What it checks, for each display configuration:
- the virtual mouse is exactly where the hand points (hit pixel = virtual mouse pixel) and the
  plugin never moves the Windows cursor;
- no click picks up an inventory item it was not aimed at;
- inventory: pointing at an item hovers it, the grip opens its context menu, pointing at an
  entry selects it;
- map: the trigger opens the Map tab, the right stick zooms the map one step up and down;
- media: the trigger opens the Media tab, pointing at a row highlights it (in gamepad mode the
  game needs a recent cursor movement for that), the right stick scrolls the list in 32-unit
  steps;
- the trigger opens the Inventory tab again;
- windowed modes only: after the window moves, clicks still land on the tabs.

Each configuration starts from the title screen: video settings, then the save is loaded. The
video settings and UEVR's attach smoothing are put back at the end.

Needs: the game running with UEVR and the UEVR MCP plugin, tools/WmrSimHost running
(`run 0`). See .claude/rules/automatic-tests.md.

    python tests\\features\\mfd-virtual-mouse\\test_mfd_virtual_mouse.py [--config NAME ...]
"""
import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "test-scripts"))

import game_session  # noqa: E402
import game_window  # noqa: E402
import vr_input  # noqa: E402
from game_api import uevr  # noqa: E402
from hand_pointer import HAND, HandPointer  # noqa: E402
from mfd import TAB_INVENTORY, TAB_MAP, TAB_MEDIA, Mfd  # noqa: E402
from mfd_actions import click, open_tab  # noqa: E402
from report import Report  # noqa: E402
from uevr_settings import ATTACH_LERP, mod_value  # noqa: E402
from waits import wait_changed_and_stable, wait_stable, wait_until  # noqa: E402

SAVE = "Save 3"
SCROLL_STEP = 32
MAX_POINTER_MISMATCH_PX = 1.0
# A list row well inside the visible list: the game scrolls a hovered row near an edge into view.
MEDIA_ROW = 3


def display_configs():
    """name: (window mode, width, height, move the window). 1920x1080 is the smallest size the
    mod supports. 2560x1440 does not fit on a 1440-pixel desktop with its title bar, so Windows
    makes it smaller; it also puts an inventory item at the screen centre, where the game moves
    the Windows cursor when the MFD opens."""
    width, height = game_window.desktop_size()
    return {
        "windowed-1920x1080": (game_session.WINDOWED, 1920, 1080, True),
        "windowed-2560x1440": (game_session.WINDOWED, 2560, 1440, False),
        "borderless": (game_session.BORDERLESS, width, height, False),
    }


def viewport_matches(mode, width, height, client):
    """The client area has the chosen size, or, for a window larger than the desktop, the size
    Windows reduced it to."""
    desktop = game_window.desktop_size()
    if client == (width, height):
        return True
    too_big = mode == game_session.WINDOWED and (width > desktop[0] or height >= desktop[1])
    return too_big and client[0] <= width and client[1] <= height


def prepare(mode, width, height):
    game_session.go_to_main_menu()
    game_session.apply_video_settings(mode, width, height)
    game_session.load_save(SAVE)
    mfd = Mfd()
    if not mfd.is_open():
        mfd.toggle()
    wait_until(mfd.is_open, bool)
    return mfd


def check_tab(report, mfd, pointer, tab):
    return report.check(f"trigger opens tab {tab}", open_tab(mfd, pointer, tab))


def check_inventory(report, mfd, pointer):
    if mfd.tab() != TAB_INVENTORY:
        check_tab(report, mfd, pointer, TAB_INVENTORY)
    item, target = mfd.first_inventory_item()
    pointer.aim(target)
    report.check("pointing at an item hovers it", wait_until(mfd.hover_item, lambda v: v == item) == item, item)
    click(mfd, pointer, target, button="grip")
    report.check("grip opens the context menu", wait_until(mfd.context_menu_open, bool))
    entry = mfd.context_entries()[0]
    pointer.aim(entry)
    selected = wait_until(mfd.selected_context_entry, lambda v: v == entry.name)
    report.check("pointing at a context entry selects it", selected == entry.name, entry.name)
    mfd.close_context_menu()


def check_map(report, mfd, pointer):
    if not check_tab(report, mfd, pointer, TAB_MAP):
        return
    pointer.aim(mfd.map_target())
    start = mfd.map_zoom()
    vr_input.hold_stick(HAND, 0, 1.0, 0.05)
    zoomed = wait_until(mfd.map_zoom, lambda v: v != start)
    vr_input.hold_stick(HAND, 0, -1.0, 0.05)
    back = wait_until(mfd.map_zoom, lambda v: v != zoomed)
    report.check("stick up zooms in one step, stick down zooms back", zoomed < start and back == start,
                 f"{start} -> {zoomed} -> {back}")


def check_media(report, mfd, pointer):
    if not check_tab(report, mfd, pointer, TAB_MEDIA):
        return
    media = mfd.media_list()
    offset = lambda: round(uevr.call(media, "GetScrollOffset"))  # noqa: E731
    # The game moves the list by itself: it scrolls to the highlighted entry when the tab
    # opens, and it scrolls a hovered entry that is cut off into view. So the pointer first
    # rests on the column labels above the list until the list stands still, the list goes to
    # the top, and the pointer enters it from above, without crossing a cut-off entry.
    pointer.aim(mfd.media_header_target())
    wait_stable(offset)
    uevr.call(media, "SetScrollOffset", {"NewScrollOffset": 0})
    wait_until(offset, lambda v: v == 0)
    wait_changed_and_stable(lambda: mfd.media_row_target(MEDIA_ROW).centre, None)
    pointer.aim(mfd.media_row_target(MEDIA_ROW))
    rest = wait_changed_and_stable(offset, None)
    if not report.check("the list stays at the top with the pointer on an entry", rest == 0, f"offset {rest}"):
        return
    highlighted = wait_until(mfd.media_highlighted_row, lambda v: v == MEDIA_ROW)
    report.check("pointing at a media row highlights it", highlighted == MEDIA_ROW, f"row {highlighted}")
    vr_input.hold_stick(HAND, 0, -1.0, 0.2)
    down = wait_changed_and_stable(offset, 0)
    vr_input.hold_stick(HAND, 0, 1.0, 0.4)
    up = wait_until(offset, lambda v: v == 0)
    report.check("stick scrolls the media list in steps and back to the top",
                 down > 0 and down % SCROLL_STEP == 0 and up == 0, f"0 -> {down} -> {up}")


def check_inventory_tab(report, mfd, pointer):
    check_tab(report, mfd, pointer, TAB_INVENTORY)


def check_window_moves(report, mfd, pointer):
    width, height = game_window.desktop_size()
    left, top, right, bottom = game_window.info()["window"]
    corners = [(60, 80), (width - (right - left) - 60, height - (bottom - top) - 40)]
    for (x, y), tab in zip(corners, (TAB_MAP, TAB_INVENTORY)):
        # While the MFD is open the game keeps the Windows cursor inside its window, so moving
        # the window can move the cursor. Only the click afterwards must leave it alone.
        moved = game_window.move(x, y)
        cursor = game_window.os_cursor()
        landed = open_tab(mfd, pointer, tab)
        report.check(f"clicks land after the window moved to {moved['origin']}", landed)
        report.check("the click did not move the Windows cursor", game_window.os_cursor() == cursor)


def run_steps(report, mfd, pointer, steps):
    """Runs the steps; a step that raises is a failed check and the next step still runs.
    Returns the steps during which the Windows cursor moved. check_window_moves checks the
    cursor itself, because moving the window may move it."""
    cursor_moved = []
    for step in steps:
        before = game_window.os_cursor()
        try:
            step(report, mfd, pointer)
        except Exception as error:  # noqa: BLE001 - one failed step must not stop the others
            report.error(step.__name__, error)
        after = game_window.os_cursor()
        if after != before and step is not check_window_moves:
            cursor_moved.append(f"{step.__name__} {before} -> {after}")
    return cursor_moved


def run_config(report, name, mode, width, height, movable):
    report.begin(name)
    started = time.perf_counter()
    mfd = prepare(mode, width, height)
    window = game_window.info()
    report.check("viewport size", viewport_matches(mode, width, height, window["client"]),
                 f"{window['client']} at {window['origin']}")
    pointer = HandPointer(mfd)
    pointer.calibrate()
    steps = [check_inventory, check_map, check_media, check_inventory_tab]
    # The game itself centres the Windows cursor when a menu opens; during the steps only the
    # plugin acts, and it must not move it. A moved physical mouse also shows up here.
    cursor_moved = run_steps(report, mfd, pointer, steps + ([check_window_moves] if movable else []))
    report.check("virtual mouse is where the hand points", pointer.worst_mismatch <= MAX_POINTER_MISMATCH_PX,
                 f"{pointer.samples} samples, worst {pointer.worst_mismatch:.2f} px")
    report.check("Windows cursor did not move", not cursor_moved, "; ".join(cursor_moved))
    aims = ", ".join(f"{name} {poses}" for name, poses, _, _ in pointer.aims)
    print(f"  {pointer.poses} hand poses ({len(pointer.aims)} aims: {aims}), {time.perf_counter() - started:.0f} s with setup")
    mfd.toggle()


def main():
    configs = display_configs()
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--config", action="append", choices=sorted(configs), help="run only these configurations")
    args = parser.parse_args()
    report = Report("MFD virtual mouse")
    original = game_session.video_settings()
    with mod_value(ATTACH_LERP, False):
        try:
            for name in args.config or configs:
                try:
                    run_config(report, name, *configs[name])
                except Exception as error:  # noqa: BLE001
                    report.error("setup", error)
        finally:
            report.begin(f"restore window mode {original[0]}, {original[1]}x{original[2]}")
            game_session.go_to_main_menu()
            game_session.apply_video_settings(*original)
            game_session.load_save(SAVE)
    return report.summary()


if __name__ == "__main__":
    sys.exit(main())
