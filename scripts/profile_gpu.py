#!/usr/bin/env python3
"""Measures the sandbox's GPU time per group and per pass, the same way for every step of Phase 23 (ADR-0133).

    python scripts/profile_gpu.py [--build build/windows-msvc] [--presets low,medium,high,ultra]
                                  [--places start,floor,workshop] [--runs 3] [--out build/profile]
                                  [--pass-times] [--count-rays] [--extra +name value ...]

Starts the Release sandbox once per preset, place and run, at 1920 x 1080 in a window, without vsync, dynamic
resolution, the menu or the flashlight, and at the preset's own render scale (the player's user.cfg may hold
another). After 900 frames of the level, the game logs each group's and each pass's GPU time averaged over 100
frames (renderer.log_gpu_times); with --pass-times each pass's too (renderer.pass_times, whose timestamps between
passes cost up to a millisecond on Ultra: compare frames without it), and with --count-rays the radiance cache's
counts (renderer.count_rays, which slows the passes it counts). The script keeps those lines per launch in --out,
then prints a Markdown table per preset: each group and pass per place, as the mean of the runs and, in
brackets, their lowest and highest. The same build varies by up to a millisecond from one launch to the next on
the loading floor (ADR-0133): compare means of three launches or more.

It stops if the build's settings files fix a setting the presets decide (the game's warning, ADR-0133): an old
daidalos.cfg beside the executable once made every preset trace High's reflections. Windows only.
"""

import argparse
import re
import subprocess
import sys
import time
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Eye position in meters, then yaw and pitch in degrees, as sandbox.start reads them.
PLACES = {
    "start": "0 1.6 -7 180 -5",
    "floor": "0 1.6 -30 0 5",
    "workshop": "40 1.6 -31 0 -5",
}
# The presets' render scales, as engine/app/src/Quality.cpp gives them.
SCALES = {"low": "0.58", "medium": "0.67", "high": "1", "ultra": "1"}

TIME_LINE = re.compile(r"\[app\] GPU\s+([\d.]+) ms  ( *)(.*)$")
COUNT_LINE = re.compile(r"\[app\] (Radiance cache, .*)$")
FIXED_LINE = re.compile(r"\[warning\] \[app\] (.* every quality preset keeps that value\.)")


def launch(exe: Path, preset: str, place: str, extra: list[str], timeout: float) -> list[str]:
    """Runs the game once and returns its log's lines once the times are written."""
    log = exe.parent / "sandbox.log"
    log.unlink(missing_ok=True)
    arguments = [str(exe),
                 "+window.fullscreen", "false", "+window.width", "1920", "+window.height", "1080",
                 "+renderer.vsync", "false", "+sandbox.menu", "false", "+sandbox.flashlight", "false",
                 "+renderer.quality", preset, "+renderer.dynamic_resolution", "false",
                 "+renderer.render_scale", SCALES[preset], "+renderer.log_gpu_times", "900",
                 "+sandbox.start", PLACES[place]] + extra
    process = subprocess.Popen(arguments, cwd=exe.parent, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            time.sleep(1.0)
            if process.poll() is not None:
                break
            if log.exists() and "in all, over" in log.read_text(encoding="utf-8", errors="replace"):
                time.sleep(0.5)
                break
    finally:
        process.kill()
        process.wait()
    return log.read_text(encoding="utf-8", errors="replace").splitlines() if log.exists() else []


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", default="build/windows-msvc")
    parser.add_argument("--presets", default="low,medium,high,ultra")
    parser.add_argument("--places", default="start,floor,workshop")
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--out", default="build/profile")
    parser.add_argument("--pass-times", action="store_true")
    parser.add_argument("--count-rays", action="store_true")
    parser.add_argument("--timeout", type=float, default=120.0, help="seconds to wait for each launch's times")
    parser.add_argument("--extra", nargs=argparse.REMAINDER, default=[], help="more +name value settings")
    args = parser.parse_args()

    exe = ROOT / args.build / "apps" / "sandbox" / "Release" / "sandbox.exe"
    if not exe.exists():
        print(f"No {exe}: build the Release sandbox first", file=sys.stderr)
        return 1
    # sandbox.exe by its own name meets a validation error on one machine (tooling note): run a copy.
    copy = exe.with_name("dai-profile.exe")
    copy.write_bytes(exe.read_bytes())
    out = ROOT / args.out
    out.mkdir(parents=True, exist_ok=True)
    extra = list(args.extra) + (["+renderer.count_rays", "true"] if args.count_rays else []) + (
        ["+renderer.pass_times", "true"] if args.pass_times else [])
    presets = args.presets.split(",")
    places = args.places.split(",")

    # times[preset][(group, pass or "")][place] = one value per run, in the order the game logged them.
    times: dict[str, dict[tuple[str, str], dict[str, list[float]]]] = defaultdict(
        lambda: defaultdict(lambda: defaultdict(list)))
    order: dict[str, list[tuple[str, str]]] = defaultdict(list)
    for preset in presets:
        for place in places:
            for run in range(1, args.runs + 1):
                lines = launch(copy, preset, place, extra, args.timeout)
                fixed = [match.group(1) for line in lines if (match := FIXED_LINE.search(line))]
                if fixed:
                    print("A settings file fixes what the presets decide; fix it before measuring:", file=sys.stderr)
                    for warning in fixed:
                        print(f"  {warning}", file=sys.stderr)
                    return 1
                kept = [line for line in lines if TIME_LINE.search(line) or COUNT_LINE.search(line)]
                (out / f"{preset}-{place}-{run}.txt").write_text("\n".join(kept) + "\n", encoding="utf-8")
                if not any("in all, over" in line for line in kept):
                    print(f"{preset} {place} {run}: no times within {args.timeout:.0f} s", file=sys.stderr)
                    continue
                group = ""
                for line in kept:
                    match = TIME_LINE.search(line)
                    if not match:
                        continue
                    milliseconds, indent, name = float(match.group(1)), match.group(2), match.group(3)
                    if name.startswith("in all"):
                        key = ("in all", "")
                    elif indent:
                        key = (group, name)
                    else:
                        group = name
                        key = (name, "")
                    if key not in order[preset]:
                        order[preset].append(key)
                    times[preset][key][place].append(milliseconds)
                print(f"{preset} {place} {run}: {next(l for l in kept if 'in all' in l).split('GPU')[1].strip()}")

    for preset in presets:
        print(f"\n### {preset.capitalize()}, render scale {SCALES[preset]}\n")
        print("| Group / pass | " + " | ".join(places) + " |")
        print("|---|" + "---|" * len(places))
        for group, name in order[preset]:
            label = f"&nbsp;&nbsp;{name}" if name else f"**{group}**"
            cells = []
            for place in places:
                values = times[preset][(group, name)][place]
                if not values:
                    cells.append("")
                elif len(values) == 1:
                    cells.append(f"{values[0]:.2f}")
                else:
                    cells.append(f"{sum(values) / len(values):.2f} ({min(values):.2f}–{max(values):.2f})")
            print(f"| {label} | " + " | ".join(cells) + " |")
    copy.unlink(missing_ok=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
