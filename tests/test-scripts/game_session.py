"""Puts the game into a known state: title screen, video settings, a loaded save."""
import subprocess
import time
from contextlib import contextmanager

from game_api import REPO, cdo, out, pawn, uevr

# EWindowMode values used by the game's settings.
FULLSCREEN, BORDERLESS, WINDOWED = 0, 1, 2
# The display every test uses unless its feature depends on the display. Windowed, because
# borderless ignores the resolution and always takes the desktop's, which differs between
# machines. 1920x1080 is the smallest size the mod supports, and screenshots at this size show
# even the smallest MFD text clearly.
DEFAULT_DISPLAY = (WINDOWED, 1920, 1080)


def _run_game_script(name, *args):
    script = REPO / "scripts" / "game" / name
    done = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), *args],
                          capture_output=True, text=True)
    if done.returncode != 0:
        raise RuntimeError(f"{name} failed: {done.stdout[-400:]} {done.stderr[-400:]}")


def go_to_main_menu():
    """The title screen's main menu, the same as "Quit to title" without the confirmation."""
    _run_game_script("main-menu.ps1")


def load_save(name):
    """Loads a save by file name (for example "Save 3") and waits for the loading screen to end.
    Closes the pause menu if it is open. In simulator tests god mode goes on after every load."""
    _run_game_script("load-save.ps1", "-Name", name, "-Wait")
    time.sleep(1.0)
    uevr.ensure_unpaused()
    uevr.set_god_mode(True)


def _settings():
    """The game's SAVE_Settings object, which its options menu changes."""
    return out(cdo("FUNCLIB_GameSettings_C"), "GetShockSettingsForCurrentUser",
               {"__WorldContext": pawn()})["Settings"]["address"]


def video_settings():
    """(window mode, width, height) as the game's options have them."""
    settings = _settings()
    resolution = out(settings, "GetResolution")["Result"]
    return out(settings, "GetWindowMode")["Result"], resolution["X"], resolution["Y"]


def apply_video_settings(mode, width, height):
    """Applies a window mode and resolution the way the game's options menu does. Does nothing
    when the game already has them."""
    if video_settings() == (mode, width, height):
        return
    settings = _settings()
    for name, value in (("WindowMode", mode), ("Resolution", {"X": width, "Y": height})):
        out(settings, f"Set{name}", {"NewValue": value})
        out(settings, f"Apply{name}", {"NewValue": value})
        time.sleep(1.0)


def start_level(save, display=DEFAULT_DISPLAY):
    """The known starting state of a test: title screen, the display settings, then the save."""
    go_to_main_menu()
    apply_video_settings(*display)
    load_save(save)


@contextmanager
def player_settings_restored(save):
    """Puts the player's video settings back after the with-block, also after an error, and
    loads `save` again, so the game is left in the player's display."""
    original = video_settings()
    try:
        yield original
    finally:
        go_to_main_menu()
        apply_video_settings(*original)
        load_save(save)
