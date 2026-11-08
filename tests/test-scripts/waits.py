"""Waits that poll for a state instead of sleeping for a fixed time."""
import time

POLL_S = 0.02


def wait_until(read, done, timeout_s=2.0):
    """Polls read() until done(value) is true and returns that value. Raises TimeoutError with
    the last value when it does not happen in time."""
    end = time.perf_counter() + timeout_s
    value = read()
    while not done(value):
        if time.perf_counter() > end:
            raise TimeoutError(f"still {value!r} after {timeout_s} s")
        time.sleep(POLL_S)
        value = read()
    return value


def wait_changed_and_stable(read, before, min_wait_s=0.08, timeout_s=1.0):
    """Polls read() until it has left `before` (or min_wait_s passed) and two reads in a row
    are equal. Returns the stable value; after timeout_s the last value."""
    start = time.perf_counter()
    last = read()
    while time.perf_counter() - start < timeout_s:
        time.sleep(POLL_S)
        value = read()
        moved = value != before or time.perf_counter() - start >= min_wait_s
        if moved and value == last:
            return value
        last = value
    return last


def stays(read, ok, seconds):
    """Polls read() for `seconds` and returns (True, last value) when ok(value) held the whole
    time, or (False, first value that broke it). For checks that something does not happen."""
    end = time.perf_counter() + seconds
    value = read()
    while ok(value):
        if time.perf_counter() > end:
            return True, value
        time.sleep(POLL_S)
        value = read()
    return False, value


def wait_stable(read, quiet_s=0.3, timeout_s=3.0):
    """Polls read() until it has not changed for quiet_s and returns the value; after timeout_s
    the last value. For states the game animates, such as a list that scrolls by itself."""
    start = time.perf_counter()
    value, since = read(), start
    while time.perf_counter() - start < timeout_s:
        time.sleep(POLL_S)
        current = read()
        if current != value:
            value, since = current, time.perf_counter()
        elif time.perf_counter() - since >= quiet_s:
            break
    return value
