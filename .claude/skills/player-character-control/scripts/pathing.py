"""Moves the player along a path planned by the game's own voxel navigation, the way NPCs move.

The game has no Unreal nav mesh. NPCs plan with the native VoxelNavAgentComponent and their
movement component calls AddMovementInput on the pawn every tick. The player pawn has the same
nav agent (COMP_VoxelCullableNavAgent). plan() asks it for a path; follow() runs a frame
callback in the UEVR MCP Lua state that writes the pawn's ControlInputVector every frame,
which is what AddMovementInput does. No stick input is involved.
"""
import math
import time

import uevr

NAV_AGENT_FIELD = "COMP_VoxelCullableNavAgent"
MERGE_TOLERANCE_CM = 15.0
REACH_CM = 30
MAX_LEGS = 5
MAX_FRAMES = 60 * 90
POLL_S = 0.25

# Lua frame callback. Placeholders: points table, frame limit, reach distance, field offsets.
FOLLOWER = """
if GOTO and GOTO.cb then mcp.remove_callback(GOTO.cb) end
local pawn = uevr.api.get_local_pawn()
local input = pawn:get_property_data('ControlInputVector')
local root = mcp.read_ptr(pawn:get_address() + {root_offset})
GOTO = {{ pts = {points}, i = 1, state = 'running', frames = 0 }}
local function stop(state)
  mcp.write_float(input, 0) mcp.write_float(input + 4, 0) mcp.write_float(input + 8, 0)
  GOTO.state = state
  mcp.remove_callback(GOTO.cb)
end
GOTO.cb = mcp.on_frame(function()
  GOTO.frames = GOTO.frames + 1
  if GOTO.frames > {max_frames} then return stop('timeout') end
  local x = mcp.read_float(root + {location_offset})
  local y = mcp.read_float(root + {location_offset} + 4)
  local p = GOTO.pts[GOTO.i]
  local dx, dy = p[1] - x, p[2] - y
  local d = math.sqrt(dx * dx + dy * dy)
  if d < {reach} then
    GOTO.i = GOTO.i + 1
    if GOTO.i > #GOTO.pts then return stop('done') end
    return
  end
  mcp.write_float(input, dx / d) mcp.write_float(input + 4, dy / d) mcp.write_float(input + 8, 0)
end)
return 'started'
"""


def plan(target):
    """Path points (x, y) from the player to the reachable voxel nearest target (x, y, z).
    The game may return only the first part of a long route. Raises when there is no path,
    for example when a closed door is in the way."""
    agent = uevr.field_address(uevr.player()["pawn"]["address"], NAV_AGENT_FIELD)
    found = uevr.call(agent, "TryPathToLocation",
                      {"TargetLocation": dict(zip("XYZ", target)), "bFindFastPathImmediately": True})
    count = uevr.call(agent, "GetVoxelPathLength") or 0
    points = [uevr.call(agent, "GetWorldPathPointAtNodeIndex",
                        {"PathNodeIndex": i, "bInterpolateForNavigation": False}) for i in range(count)]
    uevr.call(agent, "TryStopPathing")
    if not found or not points:
        raise RuntimeError(f"no path to ({target[0]:.0f}, {target[1]:.0f}, {target[2]:.0f})")
    return [(p["x"], p["y"]) for p in points]


def simplify(points, tolerance=MERGE_TOLERANCE_CM):
    """Drops the points that lie within tolerance of a straight line between their neighbours."""
    if len(points) < 3:
        return points
    (ax, ay), (bx, by) = points[0], points[-1]
    length = math.hypot(bx - ax, by - ay) or 1.0
    distances = [abs((bx - ax) * (ay - py) - (ax - px) * (by - ay)) / length for px, py in points[1:-1]]
    worst = max(range(len(distances)), key=distances.__getitem__)
    if distances[worst] <= tolerance:
        return [points[0], points[-1]]
    split = worst + 1
    return simplify(points[:split + 1], tolerance)[:-1] + simplify(points[split:], tolerance)


def _follower_code(points):
    table = "{" + ",".join(f"{{{x:.1f},{y:.1f}}}" for x, y in points) + "}"
    return FOLLOWER.format(points=table, max_frames=MAX_FRAMES, reach=REACH_CM,
                           root_offset=uevr.field_offset("/Script/Engine.Actor", "RootComponent"),
                           location_offset=uevr.field_offset("/Script/Engine.SceneComponent", "RelativeLocation"))


def start(points):
    """Starts walking through the points and returns at once. The facing does not change."""
    uevr.lua(_follower_code(points))


def state():
    """'running', 'done', 'timeout' or 'stopped'."""
    return uevr.lua("return GOTO and GOTO.state or 'stopped'")


def stop():
    """Stops a walk started with start(). The pawn stops on the next frame."""
    uevr.lua("if GOTO and GOTO.state == 'running' then GOTO.state = 'stopped' "
             "mcp.remove_callback(GOTO.cb) end return 1")


def follow(points):
    """Walks through the points at walking speed. Returns 'done' or 'timeout'."""
    start(points)
    while True:
        time.sleep(POLL_S)
        current = state()
        if current != "running":
            return current


def goto(target, log=print):
    """Plans and follows paths until a new plan is only a step long, which means the player
    stands at the reachable point nearest target. Returns True on arrival."""
    if uevr.ensure_unpaused():
        log("closed the pause menu")
        time.sleep(0.5)
    for leg in range(MAX_LEGS):
        path = plan(target)
        if len(path) < 3:
            return True
        points = simplify(path)[1:]
        log(f"leg {leg}: {len(path)} path nodes, waypoints {[(round(x), round(y)) for x, y in points]}")
        state = follow(points)
        x, y, _, _ = uevr.pawn_pose()
        log(f"  {state} at ({x:.0f}, {y:.0f})")
        if state != "done":
            return False
    return False
