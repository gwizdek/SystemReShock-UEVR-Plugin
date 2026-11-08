"""Reads and moves the game window and reads the Windows cursor. Read and move only: tests
never send Windows input."""
import ctypes
import ctypes.wintypes as wt
import time

GAME_WINDOW_TITLE = "System Shock"
_user32 = ctypes.windll.user32
SWP_NOZORDER, SWP_NOACTIVATE = 0x0004, 0x0010


def _handle():
    found = []

    @ctypes.WINFUNCTYPE(ctypes.c_bool, wt.HWND, wt.LPARAM)
    def visit(handle, _):
        title = ctypes.create_unicode_buffer(256)
        _user32.GetWindowTextW(handle, title, 256)
        if title.value.strip() == GAME_WINDOW_TITLE and _user32.IsWindowVisible(handle):
            found.append(handle)
        return True

    _user32.EnumWindows(visit, 0)
    if not found:
        raise RuntimeError("the game window was not found")
    return found[0]


def info():
    """{"window": (left, top, right, bottom), "client": (w, h), "origin": (x, y)} in desktop pixels."""
    handle = _handle()
    window, client, origin = wt.RECT(), wt.RECT(), wt.POINT(0, 0)
    _user32.GetWindowRect(handle, ctypes.byref(window))
    _user32.GetClientRect(handle, ctypes.byref(client))
    _user32.ClientToScreen(handle, ctypes.byref(origin))
    return {"window": (window.left, window.top, window.right, window.bottom),
            "client": (client.right, client.bottom), "origin": (origin.x, origin.y)}


def move(x, y):
    """Moves the window's top-left corner to (x, y) and keeps its size."""
    left, top, right, bottom = info()["window"]
    _user32.SetWindowPos(_handle(), 0, x, y, right - left, bottom - top, SWP_NOZORDER | SWP_NOACTIVATE)
    time.sleep(0.3)
    return info()


def desktop_size():
    return _user32.GetSystemMetrics(0), _user32.GetSystemMetrics(1)


def os_cursor():
    point = wt.POINT()
    _user32.GetCursorPos(ctypes.byref(point))
    return point.x, point.y
