"""Makes the headlamp cookies T_HeadlampCookie_Focused and T_HeadlampCookie_Spot from the game's
T_HeadlampCookie: a smaller, brighter centre over the game's rings, dimmed.

- Focused: medium hotspot, rings at 30 %.
- Spot: smaller, sharper hotspot, rings at 15 %.

Reads the game's cookie from the asset dump (dumps/assets, the repository's dumps junction) and
writes the PNGs and cookies_compare.png (original, Focused, Spot, with their brightness from the
centre outwards) next to this script. Needs numpy and Pillow.

    python make_cookies.py
"""
import os

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
GAME_COOKIE = os.path.join(REPO, "dumps", "assets", "SystemShock", "Content", "Art", "FirstPerson",
                           "T_HeadlampCookie.uexp")
SIZE = 512
# The cooked texture is 512x512 PF_B8G8R8A8 with one mip; its pixels start 285 bytes into the .uexp.
PIXEL_OFFSET = 285


def load_game_cookie():
    with open(GAME_COOKIE, "rb") as f:
        raw = f.read()[PIXEL_OFFSET:PIXEL_OFFSET + SIZE * SIZE * 4]
    image = Image.frombytes("RGBA", (SIZE, SIZE), raw, "raw", "BGRA").convert("L")
    return np.asarray(image, dtype=np.float64) / 255.0


def radius():
    y, x = np.mgrid[0:SIZE, 0:SIZE]
    c = (SIZE - 1) / 2.0
    return np.hypot(x - c, y - c) / (SIZE / 2.0)  # 0 at the centre, 1 at the middle of an edge


def cookie(rings_source, r, hot_radius, hot_power, ring_gain):
    # Super-Gaussian hotspot: a higher power gives a flatter top and a sharper edge.
    hotspot = np.exp(-np.power(r / hot_radius, hot_power))
    rings = rings_source * ring_gain
    return np.clip(1.0 - (1.0 - hotspot) * (1.0 - rings), 0.0, 1.0)  # screen blend


def to_image(values):
    return Image.fromarray((values * 255.0 + 0.5).astype(np.uint8), "L").convert("RGB")


def profile_image(values):
    profile = values[SIZE // 2, SIZE // 2:]
    image = Image.new("RGB", (SIZE, 200), (0, 0, 0))
    pixels = image.load()
    for k, v in enumerate(profile):
        for yy in range(199 - int(v * 195), 200):
            pixels[k * 2, yy] = (200, 200, 90)
            pixels[k * 2 + 1, yy] = (200, 200, 90)
    return image


def save_comparison(tiles):
    sheet = Image.new("RGB", (SIZE * len(tiles) + 20 * (len(tiles) - 1), SIZE + 220), (24, 24, 24))
    for i, values in enumerate(tiles):
        sheet.paste(to_image(values), (i * (SIZE + 20), 0))
        sheet.paste(profile_image(values), (i * (SIZE + 20), SIZE + 20))
    sheet.save(os.path.join(HERE, "cookies_compare.png"))


def main():
    game = load_game_cookie()
    r = radius()
    variants = {
        "T_HeadlampCookie_Focused": cookie(game, r, hot_radius=0.16, hot_power=2.0, ring_gain=0.30),
        "T_HeadlampCookie_Spot": cookie(game, r, hot_radius=0.09, hot_power=3.0, ring_gain=0.15),
    }
    for name, values in variants.items():
        to_image(values).save(os.path.join(HERE, name + ".png"))
        print(name, "written")
    save_comparison([game] + list(variants.values()))


if __name__ == "__main__":
    main()
