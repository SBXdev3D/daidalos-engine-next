#!/usr/bin/env python3
# Daidalos Engine Next
# Copyright (C) 2011-2026 Stéphane Baudoux
# SPDX-License-Identifier: MIT OR Apache-2.0
"""Makes the lips of spoken lines (ADR-0245): beside each <name>.wav, a <name>.lips.json.

    python scripts/make_lips.py assets/Manor/Sounds/Voice/hurt_low_1.wav [more.wav ...]
    python scripts/make_lips.py line.wav --say "I'm bleeding."

What a line says is its subtitle, subtitle.<name> in assets/Manor/Text/en.json, or what --say gives. The words become
sounds by the CMU Pronouncing Dictionary, and the sounds are laid along the recording where it sounds most like them:
loud and low for a vowel, a hiss for an "s", a silence before a "p". English only. Needs numpy, scipy and cmudict.
"""

import argparse
import json
import re
import sys
from pathlib import Path

import cmudict
import numpy as np
from scipy import signal
from scipy.io import wavfile

ROOT = Path(__file__).resolve().parent.parent
TEXT = ROOT / "assets/Manor/Text/en.json"

STEP = 0.01
# Lips move ahead of what is heard.
LEAD = 0.03

# What a mouth does for each sound, one after the other, and how much.
SHAPES = {
    "AA": [("aa", 1.0)], "AE": [("aa", 0.85)], "AH": [("aa", 0.6)], "AO": [("O", 0.95)],
    "AW": [("aa", 1.0), ("U", 0.7)], "AY": [("aa", 1.0), ("I", 0.75)], "EH": [("E", 0.9)], "ER": [("RR", 0.9)],
    "EY": [("E", 0.9), ("I", 0.8)], "IH": [("I", 0.75)], "IY": [("I", 1.0)], "OW": [("O", 0.9), ("U", 0.8)],
    "OY": [("O", 1.0), ("I", 0.8)], "UH": [("U", 0.7)], "UW": [("U", 1.0)],
    "B": [("PP", 1.0)], "P": [("PP", 1.0)], "M": [("PP", 1.0)], "F": [("FF", 1.0)], "V": [("FF", 0.9)],
    "TH": [("TH", 1.0)], "DH": [("TH", 0.8)], "D": [("DD", 0.9)], "T": [("DD", 0.9)], "N": [("nn", 0.9)],
    "L": [("nn", 1.0)], "K": [("kk", 0.9)], "G": [("kk", 0.9)], "NG": [("kk", 0.8)], "S": [("SS", 1.0)],
    "Z": [("SS", 0.9)], "SH": [("CH", 1.0)], "ZH": [("CH", 1.0)], "CH": [("CH", 1.0)], "JH": [("CH", 1.0)],
    "R": [("RR", 1.0)], "W": [("U", 1.0)], "Y": [("I", 0.6)], "HH": [],
}  # fmt: skip
VOWELS = {"AA", "AE", "AH", "AO", "AW", "AY", "EH", "ER", "EY", "IH", "IY", "OW", "OY", "UH", "UW"}
LONG = {"AW", "AY", "EY", "OW", "OY", "IY", "UW", "AO", "AA", "ER"}
# What each kind of sound is like: how loud, from 0 in silence to 1 at the line's loudest, how much of it is hiss, and
# how long it lasts, in seconds.
KINDS = {
    "silence": (0.0, 0.3, 0.15),
    "vowel": (0.9, 0.05, 0.09),
    "long": (0.9, 0.05, 0.14),
    "hiss": (0.55, 0.9, 0.10),
    "breath": (0.4, 0.45, 0.07),
    "stop": (0.3, 0.3, 0.06),
    "hum": (0.65, 0.05, 0.07),
}


def kind_of(sound):
    if sound in VOWELS:
        return "long" if sound in LONG else "vowel"
    if sound in {"S", "Z", "SH", "ZH", "CH", "JH"}:
        return "hiss"
    if sound in {"F", "TH", "HH"}:
        return "breath"
    if sound in {"P", "B", "T", "D", "K", "G"}:
        return "stop"
    return "silence" if sound == "-" else "hum"


# For a word that the dictionary lacks: letters, longest first.
LETTERS = {
    "tch": "CH", "sh": "SH", "ch": "CH", "th": "TH", "ph": "F", "ng": "NG", "ck": "K", "ee": "IY", "ea": "IY",
    "oo": "UW", "ou": "AW", "ow": "OW", "ai": "EY", "ay": "EY", "oa": "OW", "a": "AE", "b": "B", "c": "K", "d": "D",
    "e": "EH", "f": "F", "g": "G", "h": "HH", "i": "IH", "j": "JH", "k": "K", "l": "L", "m": "M", "n": "N",
    "o": "AA", "p": "P", "q": "K", "r": "R", "s": "S", "t": "T", "u": "AH", "v": "V", "w": "W", "x": "S", "y": "IY",
    "z": "Z",
}  # fmt: skip


def sounds_of(text, dictionary):
    """The sounds of a text, as (sound, stress), with "-" where a silence may be: between words, at each end."""
    out = [("-", 0)]
    for word in re.findall(r"[a-z']+", text.lower().replace("’", "'")):
        said = dictionary.get(word) or dictionary.get(word.strip("'"))
        if said:
            out += [(s.rstrip("012"), 0 if s.endswith("0") else 1) for s in said[0]]
        else:
            print(f"  not in the dictionary, said as written: {word}", file=sys.stderr)
            while word:
                part = next((p for p in sorted(LETTERS, key=len, reverse=True) if word.startswith(p)), None)
                if part:
                    out.append((LETTERS[part], 1))
                word = word[len(part or "x") :]
        out.append(("-", 0))
    return out


def heard(path):
    """How loud a recording is and how much it hisses, each STEP: from 0 to 1."""
    rate, samples = wavfile.read(path)
    samples = samples.astype(float) / (np.iinfo(samples.dtype).max if samples.dtype.kind == "i" else 1.0)
    if samples.ndim > 1:
        samples = samples.mean(1)
    hop = round(rate * STEP)
    pitch, _, power = signal.spectrogram(samples, rate, nperseg=hop * 2, noverlap=hop, nfft=max(512, hop * 2))
    whole = power.sum(0) + 1e-12
    loud = 10 * np.log10(whole)
    top = np.percentile(loud, 97)
    floor = max(np.percentile(loud, 4), top - 55)
    high = power[pitch > 3000].sum(0) / whole
    return np.clip((loud - floor) / max(top - floor, 1.0), 0, 1), np.clip(high * 1.3, 0, 1)


def laid(sounds, loud, hiss):
    """The step that each sound starts at, and the end of the last: what costs least."""
    steps = len(loud)
    longest = min(steps, 60)
    best = np.full((len(sounds) + 1, steps + 1), np.inf)
    back = np.zeros((len(sounds) + 1, steps + 1), int)
    best[0, 0] = 0
    lasts = np.arange(longest + 1) * STEP
    # The silence before a line and after it may be any length.
    for at, (sound, stress) in enumerate(sounds):
        level, hisses, seconds = KINDS[kind_of(sound)]
        cost = 4.0 * (loud - level) ** 2 * (1.5 if sound == "-" else 1.0) + 2.0 * (hiss - hisses) ** 2
        total = np.r_[0, np.cumsum(cost)]
        if sound == "-":
            # None at all between words that run on.
            for end in range(steps + 1):
                start = np.arange(0 if at in (0, len(sounds) - 1) else max(0, end - longest), end + 1)
                value = best[at, start] + total[end] - total[start] + 0.25 * (start < end)
                pick = int(np.argmin(value))
                best[at + 1, end], back[at + 1, end] = value[pick], start[pick]
            continue
        seconds *= 1.15 if stress and sound in VOWELS else 1.0
        long = 1.2 * np.log(np.maximum(lasts, 1e-3) / seconds) ** 2
        for end in range(3, steps + 1):
            start = np.arange(max(0, end - longest), end - 2)
            value = best[at, start] + total[end] - total[start] + long[end - start]
            pick = int(np.argmin(value))
            best[at + 1, end], back[at + 1, end] = value[pick], start[pick]
    ends = [steps]
    for at in range(len(sounds), 0, -1):
        ends.append(int(back[at, ends[-1]]))
    return ends[::-1]


def lips_of(path, text, dictionary):
    loud, hiss = heard(path)
    sounds = sounds_of(text, dictionary)
    if len(sounds) * 3 > len(loud):
        raise SystemExit(f"{path}: {len(loud) * STEP:.1f} s is too short to say '{text}'")
    starts = laid(sounds, loud, hiss)
    keys = []
    for (sound, stress), start, end in zip(sounds, starts, starts[1:]):
        if sound == "-":
            if end - start >= 8 or start == 0 or end == len(loud):
                keys += [(start * STEP + 0.06, "sil", 1.0), (end * STEP - 0.06, "sil", 1.0)]
            continue
        shapes = SHAPES[sound]
        for number, (shape, amount) in enumerate(shapes):
            if sound in VOWELS:
                amount *= (1.0 if stress else 0.75) * (0.65 + 0.45 * loud[start:end].max())
            keys.append(((start + (number + 0.5) / len(shapes) * (end - start)) * STEP, shape, amount))
    out = []
    for time, shape, amount in keys:
        time = round(max(time - LEAD, 0.0), 3)
        if out and time <= out[-1][0]:
            if shape == "sil":
                continue
            time = round(out[-1][0] + 0.01, 3)
        out.append([time, shape, round(float(amount), 2)])
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("lines", nargs="+", type=Path, help="the recordings, .wav")
    parser.add_argument("--say", help="what they say, for a line without a subtitle")
    options = parser.parse_args()
    subtitles = json.loads(TEXT.read_text(encoding="utf-8"))
    dictionary = cmudict.dict()
    for path in options.lines:
        text = options.say or subtitles.get(f"subtitle.{path.stem}")
        if not text:
            raise SystemExit(f"{path}: no subtitle.{path.stem} in {TEXT.name}; give its words with --say")
        keys = lips_of(path, text, dictionary)
        out = path.with_suffix(".lips.json")
        out.write_text("[\n" + ",\n".join("  " + json.dumps(key) for key in keys) + "\n]\n", encoding="utf-8")
        print(f"{out}: {len(keys)} shapes in {keys[-1][0]:.1f} s")


if __name__ == "__main__":
    main()
