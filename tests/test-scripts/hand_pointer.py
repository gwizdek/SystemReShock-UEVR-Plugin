"""Points the right hand at MFD elements with as few controller poses as possible.

calibrate() takes 3 poses (start, yaw + step, pitch + step). From them it learns:
- the MFD mask plane in the world: the hand's 3D hit points for 3 known viewport pixels give an
  exact map from a viewport pixel to a world point (the mask is flat);
- how the simulated controller rotation turns into the hand's world aim direction. Measured:
  the aim ray is a fixed direction in the controller (pitched down by UEVR's controller pitch
  offset and about 11 degrees to the side) that the simulator pitches and then yaws. So world
  pitch does not depend on yaw, world yaw changes 1:1 with yaw, and pitch moves world yaw a
  little. The two poses that differ only in pitch give that fixed direction exactly.
aim() turns the target pixel into a world point and computes, in closed form, the controller
yaw and pitch whose ray goes from the hand to that point. One pose; a correction pose follows
only when the pointer lands outside the target's tolerance. The hand's position never changes.

Every pose that lands on the mask is also an accuracy sample: the hand's hit pixel and the
game's virtual mouse pixel must match.
"""
import math

import vr_input
from game_api import uevr
from waits import wait_changed_and_stable

HAND = "right"
# Poses tried in order until the hand points at the MFD mask: (yaw, pitch, roll).
START_POSES = ((15.5, 5.7, 0), (15, 20, 0), (15, 12, 0), (10, 15, 0), (20, 15, 0), (15, 28, 0))
CALIBRATION_STEP_DEG = 6.0
MAX_CORRECTIONS = 2


def _vec(value):
    return tuple(value[k] for k in ("x", "y", "z")) if "x" in value else tuple(value[k] for k in ("X", "Y", "Z"))


def _sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def _solve2(m, rhs):  # noqa: D103
    """Solves the 2x2 system m * x = rhs (m as rows)."""
    (a, b), (c, d) = m
    det = a * d - b * c
    return (d * rhs[0] - b * rhs[1]) / det, (a * rhs[1] - c * rhs[0]) / det


def _wrap(degrees):
    return (degrees + 180.0) % 360.0 - 180.0


def _fit_ray(start, step, a0, a1, a2):
    """Fits the controller's aim ray from three poses: start (aim angles a0), start with yaw + step
    (a1) and start with pitch + step (a2). Angles are (world yaw, world pitch) in degrees.

    Model: the ray before the simulator's rotation has length 1 in the vertical plane through
    the body's forward axis R and a side part `side` (R^2 + side^2 = 1). Pitch p rotates the
    vertical part: elevation = asin(R * sin(p + phi)). Then yaw y turns everything: world yaw =
    body_yaw + atan2(side, R * cos(p + phi)) + yaw_sign * y."""
    p0, y0 = start[1], start[0]
    a, b, d = math.sin(math.radians(a0[1])), math.sin(math.radians(a2[1])), math.radians(step)
    across = (b - a * math.cos(d)) / math.sin(d)
    r = math.hypot(a, across)
    phi = math.atan2(a, across) - math.radians(p0)
    yaw_sign = 1.0 if _wrap(a1[0] - a0[0]) > 0 else -1.0
    best = None
    for side in (math.sqrt(max(0.0, 1.0 - r * r)), -math.sqrt(max(0.0, 1.0 - r * r))):
        az0 = math.degrees(math.atan2(side, r * math.cos(math.radians(p0) + phi)))
        az2 = math.degrees(math.atan2(side, r * math.cos(math.radians(p0 + step) + phi)))
        miss = abs(_wrap((az2 - az0) - (a2[0] - a0[0])))
        if best is None or miss < best[0]:
            best = (miss, side, a0[0] - az0 - yaw_sign * y0)
    return r, phi, best[1], best[2], yaw_sign


def _rotation_for(ray, want_yaw, want_pitch):
    """Controller (yaw, pitch) whose aim ray has the given world yaw and pitch."""
    r, phi, side, body_yaw, yaw_sign = ray
    theta = math.asin(max(-1.0, min(1.0, math.sin(math.radians(want_pitch)) / r)))
    pitch = math.degrees(theta - phi)
    azimuth = math.degrees(math.atan2(side, r * math.cos(theta)))
    yaw = _wrap(want_yaw - body_yaw - azimuth) / yaw_sign
    return yaw, pitch


class HandPointer:
    def __init__(self, mfd):
        self.mfd = mfd
        self.rotation = None
        self.pixel = None
        self.poses = 0
        self.worst_mismatch = 0.0  # largest |hit pixel - virtual pixel| seen
        self.samples = 0
        self.aims = []  # (target name, poses used, final error px, tolerance px)
        self._plane = None  # (origin world point, origin pixel, world per pixel x, world per pixel y)
        self._ray = None  # (R, phi, side, body_yaw, yaw_sign): see _fit_ray

    # --- reading the hand ------------------------------------------------------------------

    def _aim_angles(self):
        """World yaw and pitch of the hand's widget interaction ray, in degrees."""
        x, y, z = _vec(uevr.call(self.mfd.interaction, "GetForwardVector"))
        return math.degrees(math.atan2(y, x)), math.degrees(math.asin(max(-1.0, min(1.0, z))))

    def _hit_point(self):
        return _vec(uevr.call(self.mfd.interaction, "GetLastHitResult")["ImpactPoint"])

    def _pose(self, rotation):
        before = self.mfd.virtual_pixel()
        vr_input.set_rotation(HAND, rotation)
        self.poses += 1
        self.rotation = list(rotation)
        self.pixel = wait_changed_and_stable(self.mfd.virtual_pixel, before)
        self._sample()
        return self.pixel

    def _sample(self):
        if not self.mfd.pointer_on_mask():
            return
        hit = self.mfd.hit_pixel()
        self.worst_mismatch = max(self.worst_mismatch, abs(hit[0] - self.pixel[0]), abs(hit[1] - self.pixel[1]))
        self.samples += 1

    # --- calibration -------------------------------------------------------------------------

    def _find_start(self):
        for rotation in START_POSES:
            self._pose(rotation)
            if self.mfd.pointer_on_mask():
                return
        raise RuntimeError("the right hand points at the MFD mask at none of the start poses")

    def calibrate(self):
        self._find_start()
        start = list(self.rotation)
        samples = [(self.pixel, self._hit_point(), self._aim_angles())]
        for axis in (0, 1):
            probe = list(start)
            probe[axis] += CALIBRATION_STEP_DEG
            self._pose(probe)
            if not self.mfd.pointer_on_mask():
                raise RuntimeError(f"calibration pose {probe} left the MFD mask")
            samples.append((self.pixel, self._hit_point(), self._aim_angles()))
        (p0, w0, a0), (p1, w1, a1), (p2, w2, a2) = samples
        # world = w0 + (px - p0x) * ex + (py - p0y) * ey, solved per world axis
        pixel_rows = ((p1[0] - p0[0], p1[1] - p0[1]), (p2[0] - p0[0], p2[1] - p0[1]))
        dw1, dw2 = _sub(w1, w0), _sub(w2, w0)
        per_axis = [_solve2(pixel_rows, (dw1[k], dw2[k])) for k in range(3)]
        self._plane = (w0, p0, tuple(s[0] for s in per_axis), tuple(s[1] for s in per_axis))
        self._ray = _fit_ray(start, CALIBRATION_STEP_DEG, a0, a1, a2)
        if not 0.5 < self._ray[0] <= 1.0:
            raise RuntimeError(f"calibration gave no usable aim model (R={self._ray[0]:.3f}); "
                               "reopen the MFD, for example after a plugin hot reload")

    # --- aiming ------------------------------------------------------------------------------

    def _world_point(self, pixel):
        w0, p0, ex, ey = self._plane
        dx, dy = pixel[0] - p0[0], pixel[1] - p0[1]
        return tuple(w0[k] + dx * ex[k] + dy * ey[k] for k in range(3))

    def _rotation_towards(self, pixel):
        origin = _vec(uevr.call(self.mfd.interaction, "K2_GetComponentLocation"))
        x, y, z = _sub(self._world_point(pixel), origin)
        want_yaw = math.degrees(math.atan2(y, x))
        want_pitch = math.degrees(math.atan2(z, math.hypot(x, y)))
        return list(_rotation_for(self._ray, want_yaw, want_pitch)) + [0]

    def aim(self, target):
        """Moves the pointer onto target (a mfd.Target). Returns the final error in pixels."""
        error = math.dist(self.pixel, target.centre) if self.mfd.pointer_on_mask() else math.inf
        poses = self.poses
        for _ in range(1 + MAX_CORRECTIONS):
            if error <= target.tolerance:
                break
            self._pose(self._rotation_towards(target.centre))
            error = math.dist(self.pixel, target.centre) if self.mfd.pointer_on_mask() else math.inf
        self.aims.append((target.name, self.poses - poses, error, target.tolerance))
        if error > target.tolerance:
            raise RuntimeError(f"could not aim at {target.name}: {error:.1f} px off, tolerance {target.tolerance:.1f}")
        return error
