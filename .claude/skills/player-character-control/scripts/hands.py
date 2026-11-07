"""Moves a simulated hand so its index fingertip reaches a world point, and presses slowly.

The simulated controller position is in meters in the simulated body's frame. Its mapping to the
game world depends on where the player faces, so it is measured each time (calibrate) instead of
assumed: the hand moves 5 cm along each simulated axis and the fingertip is read in the game.
"""
import math
import time

import simhost
import uevr

SETTLE_S = 0.4
CALIBRATION_STEP_M = 0.05
APPROACH_STEP_CM = 2.0


def finger(hand):
    name = "RightIndexFingerCollision" if hand == "right" else "LeftIndexFingerCollision"
    return uevr.field_address(uevr.vr_body(), name)


def fingertip(finger_component):
    return uevr.location(finger_component, component=True)


def calibrate(hand, finger_component):
    """Returns (start position, columns): columns[i] = world cm per simulated meter on axis i."""
    start = simhost.hand_position(hand)
    origin = fingertip(finger_component)
    columns = []
    for axis in range(3):
        moved = list(start)
        moved[axis] += CALIBRATION_STEP_M
        simhost.set_hand_position(hand, moved)
        time.sleep(SETTLE_S)
        tip = fingertip(finger_component)
        columns.append([(tip[i] - origin[i]) / CALIBRATION_STEP_M for i in range(3)])
    simhost.set_hand_position(hand, start)
    time.sleep(SETTLE_S)
    if abs(_det([[columns[c][r] for c in range(3)] for r in range(3)])) < 1.0:
        raise RuntimeError("the fingertip did not follow the simulated hand; is the game paused, "
                           "or is the Portal's simulation input still ticked?")
    return start, columns


def _det(m):
    return (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
            - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
            + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))


def world_to_sim(columns, delta):
    """Solves columns * s = delta (Cramer's rule): simulated meters for a world move in cm."""
    rows = [[columns[c][r] for c in range(3)] for r in range(3)]
    det = _det(rows)
    result = []
    for c in range(3):
        replaced = [[delta[r] if k == c else rows[r][k] for k in range(3)] for r in range(3)]
        result.append(_det(replaced) / det)
    return result


class Hand:
    def __init__(self, hand):
        self.hand = hand
        self.finger = finger(hand)
        self.start, self.columns = calibrate(hand, self.finger)
        self.position = list(self.start)

    def move_by(self, world_delta, settle):
        sim = world_to_sim(self.columns, world_delta)
        self.position = [self.position[i] + sim[i] for i in range(3)]
        simhost.set_hand_position(self.hand, self.position)
        time.sleep(settle)

    def approach(self, target, tolerance_cm=1.0):
        """Moves the fingertip to target in steps of APPROACH_STEP_CM."""
        for _ in range(200):
            tip = fingertip(self.finger)
            delta = [target[i] - tip[i] for i in range(3)]
            distance = math.sqrt(sum(v * v for v in delta))
            if distance <= tolerance_cm:
                return True
            scale = min(1.0, APPROACH_STEP_CM / distance)
            self.move_by([v * scale for v in delta], 0.15)
        return False

    def reset(self):
        simhost.set_hand_position(self.hand, self.start)
        time.sleep(SETTLE_S)


def press(hand, target, done, gap_cm=10.0, overshoot_cm=5.0, step_cm=0.5, wait_s=0.2, log=print):
    """Presses target slowly along the player's facing. done() returns True when the game has
    registered the press. Returns the fingertip position at the press, or None."""
    if uevr.ensure_unpaused():
        log("closed the pause menu")
        time.sleep(0.5)
    yaw = math.radians(uevr.pawn_pose()[3])
    direction = (math.cos(yaw), math.sin(yaw), 0.0)
    h = Hand(hand)
    try:
        h.approach([target[i] - direction[i] * gap_cm for i in range(3)])
        for _ in range(int((gap_cm + overshoot_cm) / step_cm)):
            tip = fingertip(h.finger)
            log(f"  fingertip ({tip[0]:.1f}, {tip[1]:.1f}, {tip[2]:.1f})")
            if done():
                return tip
            h.move_by([v * step_cm for v in direction], wait_s)
        return None
    finally:
        h.reset()
