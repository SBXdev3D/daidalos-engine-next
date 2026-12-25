#!/usr/bin/env python3
"""Makes what the house's acts of ADR-0223 need: the blood that runs down walls, and three sounds.

    python scripts/make_house_acts.py

- assets/Shared/Decals/blood_run_<n>.png, what the blood leaves, and blood_run_<n>_flow.png, when it reaches each
  texel: black at once, white at the end. Thin streams run down from a source at the top of the image; they wander,
  split, slow down, and each stops in a drop. One of them always reaches the foot.
- assets/Manor/Sounds/House/chain.wav (a chain that creaks, its crystals touching), buzz.wav (a lamp whose current
  fails, and its click) and gutter.wav (a flame that gutters). All synthesized.

The same files come out each time. Needs numpy and Pillow.
"""

import wave
from pathlib import Path

import numpy as np
from PIL import Image

ASSETS = Path(__file__).resolve().parent.parent / "assets"
WIDTH, HEIGHT = 512, 1024
RATE = 48000


class Run:
    """The image being bled on: how much blood each texel has, and when it came."""

    def __init__(self):
        self.amount = np.zeros((HEIGHT, WIDTH), np.float32)
        self.arrival = np.full((HEIGHT, WIDTH), np.inf, np.float32)

    def drop(self, x, y, radius, when, amount=1.0, tall=1.0):
        """A round of blood at a place, with a soft edge a texel and a half wide."""
        reach = int(np.ceil(max(radius, radius * tall))) + 2
        x0, x1 = max(int(x) - reach, 0), min(int(x) + reach + 1, WIDTH)
        y0, y1 = max(int(y) - reach, 0), min(int(y) + reach + 1, HEIGHT)
        if x0 >= x1 or y0 >= y1:
            return
        ys, xs = np.mgrid[y0:y1, x0:x1]
        away = np.hypot(xs - x, (ys - y) / tall)
        cover = np.clip((radius - away) / 1.5 + 0.5, 0, 1) * amount
        self.amount[y0:y1, x0:x1] = np.maximum(self.amount[y0:y1, x0:x1], cover)
        there = self.arrival[y0:y1, x0:x1]
        self.arrival[y0:y1, x0:x1] = np.where(cover > 0.02, np.minimum(there, when), there)


def smooth_walk(rng, count, scale, step):
    """A random walk, smoothed: blood follows the grain of the wall, in small kinks."""
    knots = np.cumsum(rng.normal(0, step, count // scale + 4))
    knots -= np.linspace(knots[0], knots[-1] * 0.6, len(knots))
    return np.interp(np.arange(count) / scale, np.arange(len(knots)), knots)


def stream(run, rng, x, y, start, end, foot, radius, splits, side=0.0):
    """One stream from (x, y) at the time `start`, stopping at the height `foot` at the time `end`. One that leaves
    another drifts `side` texels away from it."""
    length = foot - y
    if length <= 0:
        return
    path = np.arange(0, length, 0.7)
    count = len(path)
    wander = smooth_walk(rng, count, 90, 5.0) + smooth_walk(rng, count, 22, 0.9)
    wide = np.clip(1 + smooth_walk(rng, count, 60, 0.28) + smooth_walk(rng, count, 14, 0.10), 0.45, 1.7)
    split_at = sorted(rng.uniform(0.12, 0.7, splits))
    for down, off, width in zip(path, wander, wide):
        along = down / length
        # It slows as it thins.
        when = start + (end - start) * along**1.35
        away = side * (1 - np.exp(-down / 45)) if side else 0.0
        here = x + off - wander[0] + away
        run.drop(here, y + down, radius * (1 - 0.5 * along) * width, when, 0.55 + 0.3 * min(width, 1.5))
        if split_at and along > split_at[0]:
            split_at.pop(0)
            stream(run, rng, here, y + down, when, min(end * 1.02, 1.0),
                   foot - rng.uniform(0.1, 0.5) * (length - down), radius * rng.uniform(0.4, 0.65), 0,
                   rng.choice([-1, 1]) * rng.uniform(9, 26))
    if foot < HEIGHT:
        # It stops in a drop, fuller below.
        for step in range(8):
            run.drop(here, foot - 7 + step, radius * (0.45 + 0.05 * step), end, 1.0)


def spread(values, known):
    """What has no blood takes the time of what is near, so that filtering at an edge blends nothing false."""
    values = np.where(known, values, 0).astype(np.float32)
    weight = known.astype(np.float32)
    total_v, total_w = values.copy(), weight.copy()
    for _ in range(5):
        # A pyramid: each level blurs twice as wide and fills only what is still empty.
        pad_v, pad_w = np.pad(total_v, 1), np.pad(total_w, 1)
        blur_v = sum(np.roll(pad_v, (a, b), (0, 1)) for a in (-1, 0, 1) for b in (-1, 0, 1))[1:-1, 1:-1]
        blur_w = sum(np.roll(pad_w, (a, b), (0, 1)) for a in (-1, 0, 1) for b in (-1, 0, 1))[1:-1, 1:-1]
        empty = total_w == 0
        total_v = np.where(empty & (blur_w > 0), blur_v / np.maximum(blur_w, 1e-6), total_v)
        total_w = np.where(empty & (blur_w > 0), 1, total_w)
    return np.where(total_w > 0, total_v, 1.0)


def blood_run(number, seed, streams):
    rng = np.random.default_rng(seed)
    run = Run()
    # The source: a crack's seam across the top, thin and broken, from its middle out, with a stain soaked round it.
    middle = WIDTH / 2 + rng.uniform(-20, 20)
    half = WIDTH * 0.24
    seam = smooth_walk(rng, 2 * int(half) + 3, 25, 5.0)
    for away in np.concatenate([np.linspace(-1, 1, 260), rng.uniform(-1, 1, 160)]):
        thin = (1 - abs(away) ** 3) * rng.uniform(0.35, 1)
        run.drop(middle + away * half, 30 + seam[int((away + 1) * half)] + rng.normal(0, 1.5), 1 + 4.5 * thin,
                 abs(away) * 0.12, rng.uniform(0.55, 1))
    # The streams: the first and longest from near the middle to the foot, the others later, shorter.
    places = np.linspace(-0.92, 0.92, streams) + rng.uniform(-0.07, 0.07, streams)
    first = int(np.argmin(abs(places)))
    for index, place in enumerate(places):
        longest = index == first
        start = 0.03 if longest else rng.uniform(0.08, 0.35)
        foot = HEIGHT + 8 if longest else rng.uniform(0.3, 0.97) * HEIGHT
        end = 1.0 if longest else min(start + rng.uniform(0.35, 0.65), 1.0)
        radius = 7.5 if longest else rng.uniform(2.2, 6.0)
        stream(run, rng, middle + place * half, 30 + seam[int((place + 1) * half)], start, end, foot, radius, 2 if longest else int(rng.integers(0, 2)))

    # Not one even film: patches of it are thin.
    patches = np.asarray(Image.fromarray(rng.uniform(0, 1, (HEIGHT // 24, WIDTH // 10)).astype(np.float32)).resize(
        (WIDTH, HEIGHT), Image.BICUBIC))
    amount = run.amount * np.clip(0.66 + 0.5 * patches, 0, 1)
    grain = rng.uniform(0.9, 1.0, amount.shape)
    # Thick blood is darker; the thin edge of a stream is where it dried first.
    shade = (1.12 - 0.35 * amount) * grain
    color = np.stack([shade * tint for tint in (60, 3, 3)], -1)
    pixels = np.dstack([np.clip(color, 0, 255), np.clip((1.0 - (1.0 - np.clip(amount, 0, 1)) ** 2.6) * 250, 0, 255)]).astype(np.uint8)
    pixels[:2], pixels[:, :2], pixels[:, -2:] = 0, 0, 0
    decals = ASSETS / "Shared" / "Decals"
    Image.fromarray(pixels, "RGBA").save(decals / f"blood_run_{number}.png", optimize=True)
    when = np.clip(spread(run.arrival, np.isfinite(run.arrival)), 0, 1)
    Image.fromarray((when * 255 + 0.5).astype(np.uint8), "L").convert("RGB").save(
        decals / f"blood_run_{number}_flow.png", optimize=True)


def write(name, samples, peak):
    samples = samples / np.max(np.abs(samples)) * peak
    fade = min(len(samples) // 8, RATE // 50)
    samples[:fade // 8] *= np.linspace(0, 1, fade // 8)
    samples[-fade:] *= np.linspace(1, 0, fade)
    with wave.open(str(ASSETS / "Manor" / "Sounds" / "House" / name), "wb") as file:
        file.setnchannels(1)
        file.setsampwidth(2)
        file.setframerate(RATE)
        file.writeframes((np.clip(samples, -1, 1) * 32767).astype("<i2").tobytes())


def ring(length, partials, decay, rng):
    t = np.arange(int(length * RATE)) / RATE
    return sum(level * np.sin(2 * np.pi * pitch * t + rng.uniform(0, 6)) * np.exp(-t / (decay / (1 + index * 0.5)))
               for index, (pitch, level) in enumerate(partials))


def band(noise, low, high):
    spectrum = np.fft.rfft(noise)
    pitch = np.fft.rfftfreq(len(noise), 1 / RATE)
    spectrum *= np.exp(-np.maximum(low - pitch, 0) / (low * 0.2 + 1)) * np.exp(-np.maximum(pitch - high, 0) / (high * 0.2))
    return np.fft.irfft(spectrum, len(noise))


def chain():
    rng = np.random.default_rng(31)
    out = np.zeros(int(1.5 * RATE))
    # The hook grates: slips of iron on iron, each a short knock, their pace rising then falling.
    at = 0.03
    while at < 0.75:
        slip = ring(0.09, [(rng.uniform(310, 350), 1), (rng.uniform(820, 900), 0.6), (1730, 0.3)], 0.018, rng)
        begin = int(at * RATE)
        out[begin:begin + len(slip)] += slip * np.sin(np.pi * at / 0.8) * rng.uniform(0.5, 1)
        at += 0.011 + 0.02 * abs(at - 0.35) + rng.uniform(0, 0.004)
    # The crystals touch.
    for _ in range(9):
        pitch = rng.uniform(2600, 5200)
        touch = ring(0.5, [(pitch, 1), (pitch * 2.71, 0.4), (pitch * 4.9, 0.15)], 0.11, rng)
        begin = int(rng.uniform(0.15, 0.95) * RATE)
        out[begin:begin + len(touch)] += touch * rng.uniform(0.05, 0.22)
    write("chain.wav", out, 0.35)


def buzz():
    rng = np.random.default_rng(32)
    length = 3.0
    t = np.arange(int(length * RATE)) / RATE
    # Mains at 50 Hz through a bad contact: a rough hum, cut in and out.
    hum = sum(np.sin(2 * np.pi * 100 * k * t + rng.uniform(0, 6)) / k**0.7 for k in range(1, 24))
    arc = band(rng.normal(0, 1, len(t)), 1800, 6500) * (np.sin(2 * np.pi * 100 * t) > 0.2)
    steps = np.repeat(rng.uniform(0, 1, int(length * 16) + 1), RATE // 16)[:len(t)]
    gate = np.convolve(np.where(steps > 0.42, steps, 0.05), np.ones(240) / 240, "same")
    out = (hum * 0.25 + arc * 0.9) * gate * np.clip((length - t) / 0.7, 0, 1)
    for at in (0.0, 0.4, 1.15, 2.1):
        click = ring(0.05, [(1900, 1), (3350, 0.7), (540, 0.8)], 0.006, rng)
        out[int(at * RATE):int(at * RATE) + len(click)] += click * 2.2
    write("buzz.wav", out, 0.25)


def gutter():
    rng = np.random.default_rng(33)
    t = np.arange(int(1.8 * RATE)) / RATE
    # Air taken in small puffs.
    puffs = np.clip(np.sin(2 * np.pi * 7 * t + 2 * np.sin(2 * np.pi * 1.3 * t)), 0, 1) ** 2
    out = band(rng.normal(0, 1, len(t)), 90, 700) * (0.15 + puffs) * np.sin(np.pi * t / 1.8)
    write("gutter.wav", out, 0.3)


if __name__ == "__main__":
    blood_run(0, 7, 7)
    blood_run(1, 19, 5)
    chain()
    buzz()
    gutter()
