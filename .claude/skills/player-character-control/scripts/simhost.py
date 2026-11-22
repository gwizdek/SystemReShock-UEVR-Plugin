"""Sends commands to tools/WmrSimHost, which owns the simulated WMR headset.

The host takes one JSON line per connection on its named pipe and answers with one line
(tools/WmrSimHost/Pipe.cs). Talking to the pipe directly takes about 1 ms per command;
starting `WmrSimHost.exe send` for each command took about 33 ms.
"""
import json
import time

PIPE = "\\\\.\\pipe\\WmrSimHost"
# The pipe has one instance: after a reply the host needs a moment to open the next one.
CONNECT_TIMEOUT_S = 3.0
ERROR_PIPE_BUSY = 231


def _connect():
    deadline = time.perf_counter() + CONNECT_TIMEOUT_S
    while True:
        try:
            return open(PIPE, "r+b", buffering=0)
        except OSError as error:
            busy = isinstance(error, FileNotFoundError) or getattr(error, "winerror", None) == ERROR_PIPE_BUSY
            if not busy or time.perf_counter() > deadline:
                raise RuntimeError(f"WmrSimHost is not running ({error})") from None
            time.sleep(0.0005)


def _request(line):
    with _connect() as pipe:
        pipe.write((line + "\n").encode("utf-8"))
        reply = b""
        while not reply.endswith(b"\n"):
            chunk = pipe.read(4096)
            if not chunk:
                break
            reply += chunk
    return reply.decode("utf-8")


def send(command):
    """Runs one host command and returns its "result". Raises on an error reply."""
    out = _request(json.dumps(command))
    reply = json.loads(out)
    if not reply.get("ok"):
        raise RuntimeError(reply.get("error", out))
    return reply["result"]


def status():
    return send({"cmd": "status"})


def turn(degrees):
    """Turns the simulated body. The game's yaw changes by the same amount."""
    return send({"cmd": "turn", "degrees": degrees})


def stick(hand, x, y, ms=None):
    command = {"cmd": "stick", "hand": hand, "x": x, "y": y}
    if ms is not None:
        command["ms"] = ms
    return send(command)


def hand_position(hand):
    return list(status()[hand]["position"])


def set_hand_position(hand, position):
    return send({"cmd": "pose", "hand": hand, "position": [round(v, 4) for v in position]})
