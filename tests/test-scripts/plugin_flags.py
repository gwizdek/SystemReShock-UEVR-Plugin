"""Plugin switches that exist only in the plugin window, set in the running plugin for a test.

Some plugin settings have no ini key, for example the physical grenade throw
(`g_physical_grenade_throw` in vr_throwable_profiles.cpp). A test writes such a global directly:
the PDB of the build gives the variable's offset in the DLL (dbghelp), the game's module list
gives where the hot loader loaded that DLL, and the UEVR MCP plugin reads and writes the byte.
The offset is right only while the loaded DLL is the build in SystemShockVR\\x64\\Release, so
the deployed copy is compared with it first.
"""
import contextlib
import ctypes
import filecmp
import os
import subprocess
from ctypes import wintypes
from pathlib import Path

from game_api import REPO, uevr

BUILD_DLL = REPO / "SystemShockVR" / "x64" / "Release" / "SystemReShockVR.dll"
DEPLOYED_DLL = Path(os.environ["APPDATA"]) / "UnrealVRMod" / "SystemReShock-Win64-Shipping" / "hot_plugins" / "SystemReShockVR.dll"
LOAD_BASE = 0x10000000


class _Symbol(ctypes.Structure):
    _fields_ = [("SizeOfStruct", wintypes.ULONG), ("TypeIndex", wintypes.ULONG), ("Reserved", ctypes.c_uint64 * 2),
                ("Index", wintypes.ULONG), ("Size", wintypes.ULONG), ("ModBase", ctypes.c_uint64), ("Flags", wintypes.ULONG),
                ("Value", ctypes.c_uint64), ("Address", ctypes.c_uint64), ("Register", wintypes.ULONG), ("Scope", wintypes.ULONG),
                ("Tag", wintypes.ULONG), ("NameLen", wintypes.ULONG), ("MaxNameLen", wintypes.ULONG), ("Name", ctypes.c_wchar * 256)]


def _symbol_rva(name):
    """The offset of a global variable in the built DLL, from its PDB."""
    dbghelp = ctypes.WinDLL("dbghelp.dll")
    process = wintypes.HANDLE(0x5157)
    dbghelp.SymSetOptions(0x2 | 0x4)  # undecorated names, deferred loads
    if not dbghelp.SymInitializeW(process, None, False):
        raise RuntimeError("dbghelp SymInitialize failed")
    try:
        dbghelp.SymLoadModuleExW.restype = ctypes.c_uint64
        if not dbghelp.SymLoadModuleExW(process, None, str(BUILD_DLL), None, ctypes.c_uint64(LOAD_BASE), 0, None, 0):
            raise RuntimeError(f"dbghelp cannot load {BUILD_DLL}")
        symbol = _Symbol(SizeOfStruct=ctypes.sizeof(_Symbol) - 256 * ctypes.sizeof(ctypes.c_wchar), MaxNameLen=256)
        if not dbghelp.SymFromNameW(process, name, ctypes.byref(symbol)):
            raise RuntimeError(f"{name} is not in the PDB")
        return symbol.Address - LOAD_BASE
    finally:
        dbghelp.SymCleanup(process)


def _plugin_base():
    """Where the game loaded the plugin: the hot loader's copy, SystemReShockVR_s<pid>_..."""
    script = ("(Get-Process SystemReShock-Win64-Shipping).Modules | Where-Object ModuleName -like 'SystemReShockVR*' | "
              "ForEach-Object { $_.BaseAddress.ToInt64() }")
    out = subprocess.run(["powershell", "-NoProfile", "-Command", script], capture_output=True, text=True).stdout.split()
    if len(out) != 1:
        raise RuntimeError(f"expected one loaded SystemReShockVR DLL, found {len(out)}")
    return int(out[0])


def _address(name):
    if not filecmp.cmp(BUILD_DLL, DEPLOYED_DLL, shallow=False):
        raise RuntimeError("the deployed plugin is not the build in SystemShockVR\\x64\\Release")
    return _plugin_base() + _symbol_rva(name)


def read_bool(address):
    value = uevr.get("/explorer/typed", address=hex(address), type="u8", count=1)["values"][0]
    if not isinstance(value, int):
        raise RuntimeError(f"cannot read {hex(address)}: {value}")
    return value != 0


def write_bool(address, value):
    uevr.post("/explorer/memory", {"address": hex(address), "bytes": "01" if value else "00"})


@contextlib.contextmanager
def plugin_bool(name, value):
    """Sets a bool global of the plugin for the length of a with-block, then restores it."""
    address = _address(name)
    before = read_bool(address)
    write_bool(address, value)
    try:
        yield
    finally:
        write_bool(address, before)
