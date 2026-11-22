"""Moves the simulated controllers to places in the game with as few poses as possible.

The simulator places a controller in meters in the simulated body's frame. While the body does
not turn, the game maps that position to the motion controller's world location with a fixed
linear map: world cm = columns * simulated m + offset, the same for both hands. calibrate()
measures the columns once per level with three poses, one per axis, and polls the game after
each instead of sleeping. reach() then takes one pose: the controller's current location and
simulated position give the offset. A correction pose follows only when the controller lands
outside the tolerance.

swing() moves a hand quickly along a direction, for the physical throw: the plugin takes the
hand's velocity relative to the pawn when the grip opens (VRControllers).

Turn UObjectHook_AttachLerpEnabled off for the test (uevr_settings.mod_value): with it on, a
pose eases in over about 700 ms instead of reaching the game in one frame.
"""
import math
import time

import hands  # player-character-control skill, on the path through game_api
from game_api import simhost, uevr
from waits import wait_changed_and_stable

CALIBRATION_STEP_M = 0.05
MAX_CORRECTIONS = 1
SETTLE_MIN_S = 0.03
SETTLE_TIMEOUT_S = 1.0


class HandMoves:
    def __init__(self, vr_body):
        self.controllers = {hand: uevr.field_address(vr_body, f"MotionController{hand.title()}") for hand in ("left", "right")}
        self.columns = None
        self.poses = 0

    def location(self, hand):
        """The hand's motion controller in world cm."""
        return uevr.location(self.controllers[hand], component=True)

    def pose(self, hand, position=None, rotation=None):
        """Sets the simulated controller: position in meters (body frame), rotation (yaw, pitch, roll)."""
        command = {"cmd": "pose", "hand": hand}
        if position is not None:
            command["position"] = [round(v, 4) for v in position]
        if rotation is not None:
            command["rotation"] = [round(v, 3) for v in rotation]
        self.poses += 1
        return simhost.send(command)

    def settle(self, hand, before):
        """Waits until the controller has left `before` and stands still; returns where it is."""
        return wait_changed_and_stable(lambda: self.location(hand), before, min_wait_s=SETTLE_MIN_S, timeout_s=SETTLE_TIMEOUT_S)

    def calibrate(self, hand="left"):
        """Measures world cm per simulated meter on each axis (3 poses) and puts the hand back."""
        start = simhost.hand_position(hand)
        origin = last = self.location(hand)
        columns = []
        for axis in range(3):
            moved = list(start)
            moved[axis] += CALIBRATION_STEP_M
            self.pose(hand, moved)
            last = self.settle(hand, last)
            columns.append([(last[i] - origin[i]) / CALIBRATION_STEP_M for i in range(3)])
        self.pose(hand, start)
        self.settle(hand, last)
        if abs(hands._det([[columns[c][r] for c in range(3)] for r in range(3)])) < 1.0:
            raise RuntimeError("the controller did not follow the simulated hand; is the game paused?")
        self.columns = columns

    def reach(self, hand, target, tolerance_cm=1.0):
        """Moves the hand's motion controller to target (world cm). Returns the distance left."""
        for _ in range(1 + MAX_CORRECTIONS):
            here = self.location(hand)
            if math.dist(here, target) <= tolerance_cm:
                break
            move = hands.world_to_sim(self.columns, [target[i] - here[i] for i in range(3)])
            self.pose(hand, [p + m for p, m in zip(simhost.hand_position(hand), move)])
            self.settle(hand, here)
        return math.dist(self.location(hand), target)

    def world_direction(self, direction):
        """A direction in the simulated body's frame as a unit vector in the world."""
        world = [sum(self.columns[axis][i] * direction[axis] for axis in range(3)) for i in range(3)]
        length = math.sqrt(sum(v * v for v in world))
        return tuple(v / length for v in world)

    def swing(self, hand, direction, distance_m, steps, interval_s):
        """Moves the hand from where it is along direction (unit, body frame) in steps."""
        start = simhost.hand_position(hand)
        for step in range(1, steps + 1):
            self.pose(hand, [start[i] + direction[i] * distance_m * step / steps for i in range(3)])
            time.sleep(interval_s)
