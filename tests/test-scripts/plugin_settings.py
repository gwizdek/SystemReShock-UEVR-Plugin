"""Changes keys of the mod's settings file for a test and puts the file back afterwards.

The plugin keeps its settings in system_reshock_vr_config.ini in the UEVR profile folder
(VRSettings). It reads the file again when it gets the UEVR custom event
system_reshock_vr.reload_settings (UEVRPlugin::on_custom_event), which a test sends through the
UEVR MCP plugin (POST /api/plugins/custom_event). A test changes a setting, for example the
physical grenade throw, by writing the file and sending the event:

    with ini_values({("explosives", "physical_grenade_throw"): "0"}, report):
        ...

How the player's file is kept safe:
- The exact bytes of the file are saved before the first change and written back at the end,
  in a `finally`, also after a failed step, an error or Ctrl+C.
- While the block runs, a copy of the original lies next to the file as
  system_reshock_vr_config.ini.test-backup. It is deleted only after a restore that left the
  file equal to it. Each ini_values block first puts back a backup that a killed run left.
  `python tests\\test-scripts\\plugin_settings.py restore` does the same without a test.
- After the restore the file is compared with the saved bytes. A difference is a failed check
  in the report (or an error without one).
- A test that presses Apply on the VR options page must not run inside the block: the plugin
  then writes its copy of the settings, which holds the test values.

Each write replaces the file in one step (os.replace), sends the event and checks the plugin's
reload line in the UEVR log. The MCP plugin dispatches the event on the game thread and waits
for it, so the next step sees the new value.
"""
import contextlib
import os
import sys
import time
from pathlib import Path

from game_api import uevr

PROFILE = Path(os.environ["APPDATA"]) / "UnrealVRMod" / "SystemReShock-Win64-Shipping"
SETTINGS = PROFILE / "system_reshock_vr_config.ini"
BACKUP = SETTINGS.with_name(SETTINGS.name + ".test-backup")
LOG = PROFILE / "log.txt"
RELOAD_EVENT = "system_reshock_vr.reload_settings"
RELOAD_LINE = b"[vr_settings][reload] Reloaded"
RELOAD_TIMEOUT_S = 2.0
POLL_S = 0.05

_active = False


def _log_size():
    return LOG.stat().st_size if LOG.exists() else 0


def _reloaded_since(offset):
    """True when the plugin logged a reload after the log had `offset` bytes."""
    if not LOG.exists():
        return False
    with LOG.open("rb") as log:
        log.seek(offset if LOG.stat().st_size >= offset else 0)
        return RELOAD_LINE in log.read()


def _send_reload():
    """Asks the plugin to read the file again. False when the game or the MCP plugin does not
    answer."""
    try:
        uevr.post("/plugins/custom_event", {"name": RELOAD_EVENT, "data": ""})
        return True
    except Exception:
        return False


def _write(data):
    """Replaces the settings file with `data` and makes the plugin read it. Returns False when
    the plugin did not log the reload, for example because the game is closed."""
    offset = _log_size()
    temporary = SETTINGS.with_name(SETTINGS.name + ".tmp")
    temporary.write_bytes(data)
    os.replace(temporary, SETTINGS)
    if not _send_reload():
        return False
    end = time.perf_counter() + RELOAD_TIMEOUT_S
    while not _reloaded_since(offset):
        if time.perf_counter() > end:
            return False
        time.sleep(POLL_S)
    return True


def _line_ending(data):
    return b"\r\n" if b"\r\n" in data else b"\n"


def _section_name(line):
    text = line.strip()
    return text[1:-1].strip().lower() if text.startswith(b"[") and text.endswith(b"]") else None


def _key_name(line):
    name, separator, _ = line.partition(b"=")
    return name.strip().lower() if separator else None


def _section_end(lines, section):
    """Index after the section's last non-empty line, or None when the file has no such section."""
    start = next((i for i, line in enumerate(lines) if _section_name(line) == section), None)
    if start is None:
        return None
    end = start + 1
    for i in range(start + 1, len(lines)):
        if _section_name(lines[i]) is not None:
            break
        if lines[i].strip():
            end = i + 1
    return end


def set_key(data, section, key, value):
    """The file's bytes with `key = value` in [section]; every other line stays as it is."""
    newline = _line_ending(data)
    lines = data.split(newline)
    name, wanted = section.lower().encode(), key.lower().encode()
    entry = f"{key} = {value}".encode()
    end = _section_end(lines, name)
    if end is None:
        while lines and not lines[-1].strip():
            lines.pop()
        lines += [b"", f"[{section}]".encode(), entry, b""]
        return newline.join(lines)
    start = next(i for i, line in enumerate(lines) if _section_name(line) == name)
    for i in range(start + 1, end):
        if _key_name(lines[i]) == wanted:
            lines[i] = entry
            return newline.join(lines)
    lines.insert(end, entry)
    return newline.join(lines)


def restore_leftover():
    """Puts back a backup that a killed run left. Returns True when there was one."""
    if not BACKUP.exists():
        return False
    _write(BACKUP.read_bytes())
    if SETTINGS.read_bytes() != BACKUP.read_bytes():
        raise RuntimeError(f"could not restore {SETTINGS} from {BACKUP}")
    BACKUP.unlink()
    print(f"plugin_settings: restored {SETTINGS.name} from a backup an earlier run left")
    return True


def _restore(original, report):
    reloaded = _write(original)
    restored = SETTINGS.read_bytes() == original
    if restored:
        BACKUP.unlink()
    detail = f"plugin reload {'seen' if reloaded else 'not seen'}; backup {'deleted' if restored else 'kept at ' + str(BACKUP)}"
    if report is not None:
        report.check("the settings file is restored byte for byte", restored, detail)
    elif not restored:
        raise RuntimeError(f"{SETTINGS} differs from the original after the restore; {detail}")


@contextlib.contextmanager
def ini_values(values, report=None):
    """Sets {(section, key): value} in the settings file for the length of a with-block and
    waits until the plugin read them; then writes the original file back (see the module text)."""
    global _active
    if _active:
        raise RuntimeError("ini_values blocks do not nest; put all keys into one block")
    restore_leftover()
    original = SETTINGS.read_bytes()
    changed = original
    for (section, key), value in values.items():
        changed = set_key(changed, section, key, value)
    if changed == original:
        yield
        return
    _active = True
    BACKUP.write_bytes(original)
    try:
        if not _write(changed):
            raise RuntimeError(f"the plugin did not reload {SETTINGS.name} within {RELOAD_TIMEOUT_S} s")
        yield
    finally:
        _active = False
        _restore(original, report)


if __name__ == "__main__":
    if sys.argv[1:] == ["restore"]:
        print("restored" if restore_leftover() else f"no backup at {BACKUP}")
    else:
        print(__doc__)
