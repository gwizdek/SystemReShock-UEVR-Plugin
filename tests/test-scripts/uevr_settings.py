"""Changes UEVR mod values for a test and puts the profile's values back afterwards."""
import os
from contextlib import contextmanager
from pathlib import Path

from game_api import uevr

PROFILE_CONFIG = Path(os.environ["APPDATA"]) / "UnrealVRMod" / "SystemReShock-Win64-Shipping" / "config.txt"
# UEVR smooths the motion controller components that it moves. Off, a hand pose reaches the
# game in one frame, so a test does not wait for the hand to settle.
ATTACH_LERP = "UObjectHook_AttachLerpEnabled"


def set_mod_value(key, value):
    reply = uevr.post("/vr/settings", {"key": key, "value": str(value).lower()})
    if not reply.get("success"):
        raise RuntimeError(f"UEVR did not take {key}={value}: {reply}")


def profile_value(key):
    """The value saved in the UEVR profile's config.txt, or None."""
    for line in PROFILE_CONFIG.read_text(encoding="utf-8").splitlines():
        name, _, value = line.partition("=")
        if name.strip() == key:
            return value.strip()
    return None


@contextmanager
def mod_value(key, value):
    """Sets a mod value for the duration of a with-block, then restores the profile's value."""
    set_mod_value(key, value)
    try:
        yield
    finally:
        saved = profile_value(key)
        if saved is not None:
            set_mod_value(key, saved)
