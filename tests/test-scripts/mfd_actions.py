"""MFD actions made of real controller input: point the hand at an element, then press a button."""
import vr_input
from hand_pointer import HAND
from waits import wait_until

TAB_SWITCH_TIMEOUT_S = 1.0


class UnexpectedCursorItem(RuntimeError):
    """A click picked up an inventory item it was not aimed at."""


def click(mfd, pointer, target, button="trigger"):
    """Aims at target and clicks: trigger = left mouse button, grip = right mouse button.
    Raises UnexpectedCursorItem, after putting the item back, when the click picked one up."""
    pointer.aim(target)
    if button == "trigger":
        vr_input.click_trigger(HAND)
    else:
        vr_input.click_grip(HAND)
    item = mfd.cursor_item()
    if item:
        mfd.undo_cursor_item()
        raise UnexpectedCursorItem(f"clicking {target.name} picked up {item}")


def open_tab(mfd, pointer, tab):
    """Clicks a tab with the trigger. Returns True when the MFD shows that tab."""
    click(mfd, pointer, mfd.tab_target(tab))
    try:
        return wait_until(mfd.tab, lambda value: value == tab, TAB_SWITCH_TIMEOUT_S) == tab
    except TimeoutError:
        return False
