#!/usr/bin/env python3
"""Measures a game over camera flights, frame by frame, and says how each room of the level ran (ADR-0168).

    python scripts/profile_flight.py --sequences Manor/Sequences/slice_tour.sequence.json,...
                                     [--game manor] [--build build/windows-msvc] [--size 2560x1440]
                                     [--preset high] [--scale 1.0] [--dynamic true] [--fps 60]
                                     [--level assets/Manor/Manor.level.json] [--out build/profile/flight]
                                     [--run-from .]
                                     [--extra +name value ...]

Starts the game once per sequence, in a window of the size asked for, without vsync or the menu, on the preset,
with dynamic resolution as asked. The shipping build looks for its assets where it runs from, and has none beside
its executable before it is packaged: give it --run-from . to run it from the repository's root; the log it leaves
there is removed. The game plays the sequence (<game>.sequence), keeps every frame's time,
GPU time, render scale and camera place (renderer.log_frames), and stops where the flight ends. The script then
finds each frame's room from the level's map cells (entities of the kind map_room) and prints a Markdown table, a
line per room and one for the whole: frames, frames per second, the rate of the slowest hundredth, the share of
frames over the budget, the GPU's time and the render scale.

The frame's time is the clock's, the CPU's part included; the GPU's time is of the last frame the GPU finished.
A window larger than the display is shrunk by the system: the size must fit it. Windows only.
"""

import argparse
import csv
import json
import math
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# A frame is late when it took this much of the budget, as the game's own summary counts (app::Summarize).
LATE = 1.1


def cells_of(level: Path) -> list[tuple[str, tuple[float, float, float], tuple[float, float, float]]]:
    """The level's rooms: name, middle and size of each map cell."""
    rooms = []
    for entity in json.loads(level.read_text(encoding="utf-8")).get("entities", []):
        if (entity.get("game") or {}).get("kind") != "map_room":
            continue
        transform = entity.get("transform", {})
        name = entity.get("name", "")
        rooms.append((name.removeprefix("Cell "), tuple(transform.get("translation", (0, 0, 0))),
                      tuple(transform.get("scale", (1, 1, 1)))))
    return rooms


def room_of(rooms, place: tuple[float, float, float]) -> str:
    """The smallest cell the place is in."""
    best, volume = "elsewhere", math.inf
    for name, middle, size in rooms:
        if all(abs(place[axis] - middle[axis]) <= size[axis] / 2 for axis in range(3)):
            cell = size[0] * size[1] * size[2]
            if cell < volume:
                best, volume = name, cell
    return best


def summary(rows: list[dict], budget: float) -> dict:
    frames = sorted((row["frame_ms"] for row in rows), reverse=True)
    slowest = frames[:max(1, len(frames) // 100)]
    seconds = sum(frames) / 1000.0
    gpu = sorted(row["gpu_ms"] for row in rows)
    return {
        "frames": len(rows),
        "fps": len(rows) / seconds if seconds > 0 else 0.0,
        "low": 1000.0 * len(slowest) / sum(slowest) if sum(slowest) > 0 else 0.0,
        "late": sum(1 for value in frames if value > budget * LATE) / len(rows),
        "gpu": sum(gpu) / len(gpu),
        "gpu_high": gpu[min(len(gpu), max(1, math.ceil(0.99 * len(gpu)))) - 1],
        "scale": sum(row["render_scale"] for row in rows) / len(rows),
        "scale_low": min(row["render_scale"] for row in rows),
    }


def line(name: str, numbers: dict) -> str:
    return (f"| {name} | {numbers['frames']} | {numbers['fps']:.0f} | {numbers['low']:.0f} | "
            f"{numbers['late'] * 100:.1f}% | {numbers['gpu']:.1f} | {numbers['gpu_high']:.1f} | "
            f"{numbers['scale']:.2f} | {numbers['scale_low']:.2f} |")


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", default="manor")
    parser.add_argument("--build", default="build/windows-msvc")
    parser.add_argument("--sequences", required=True, help="sequence files under assets/, separated by commas")
    parser.add_argument("--size", default="2560x1440")
    parser.add_argument("--preset", default="high")
    parser.add_argument("--scale", default="", help="renderer.render_scale; the preset's when empty")
    parser.add_argument("--dynamic", default="true", choices=["true", "false"])
    parser.add_argument("--fps", type=int, default=60, help="the frame rate dynamic resolution holds")
    parser.add_argument("--level", default="assets/Manor/Manor.level.json")
    parser.add_argument("--out", default="build/profile/flight")
    parser.add_argument("--timeout", type=float, default=900.0, help="seconds to wait for each flight")
    parser.add_argument("--run-from", default="",
                        help="the directory the game runs from, from the repository's root; the executable's when empty")
    parser.add_argument("--extra", nargs=argparse.REMAINDER, default=[], help="more +name value settings")
    args = parser.parse_args()

    exe = ROOT / args.build / "apps" / args.game / "Release" / f"{args.game}.exe"
    if not exe.exists():
        print(f"No {exe}: build the Release {args.game} first", file=sys.stderr)
        return 1
    run_from = (ROOT / args.run_from).resolve() if args.run_from else exe.parent
    width, height = args.size.lower().split("x")
    out = ROOT / args.out
    out.mkdir(parents=True, exist_ok=True)
    rooms = cells_of(ROOT / args.level)
    budget = 1000.0 / args.fps

    rows: list[dict] = []
    for sequence in args.sequences.split(","):
        frames = out / (Path(sequence).name.split(".")[0] + ".csv")
        frames.unlink(missing_ok=True)
        command = [str(exe), "+window.fullscreen", "false", "+window.width", width, "+window.height", height,
                   "+renderer.vsync", "false", f"+{args.game}.menu", "false", f"+{args.game}.calibrated", "true",
                   "+renderer.quality", args.preset, "+renderer.dynamic_resolution", args.dynamic,
                   "+renderer.target_fps", str(args.fps), f"+{args.game}.sequence", sequence,
                   "+renderer.log_frames", str(frames)]
        if args.scale:
            command += ["+renderer.render_scale", args.scale]
        log = run_from / f"{args.game}.log"
        kept = log.exists()
        try:
            subprocess.run(command + args.extra, cwd=run_from, stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, timeout=args.timeout, check=False)
        except subprocess.TimeoutExpired:
            print(f"{sequence}: still running after {args.timeout:.0f} s", file=sys.stderr)
            return 1
        if not frames.exists():
            print(f"{sequence}: no frame log; see {log}", file=sys.stderr)
            return 1
        if run_from != exe.parent and not kept:
            log.unlink(missing_ok=True)
        with frames.open(encoding="utf-8", newline="") as opened:
            flight = [{key: float(value) for key, value in row.items()} for row in csv.DictReader(opened)]
        for row in flight:
            row["room"] = room_of(rooms, (row["x"], row["y"], row["z"]))
        numbers = summary(flight, budget)
        print(f"{sequence}: {numbers['frames']} frames, {numbers['fps']:.0f} fps, "
              f"{numbers['low']:.0f} for the slowest hundredth, render scale {numbers['scale']:.2f}", file=sys.stderr)
        rows += flight

    if not rows:
        print("No frame was logged", file=sys.stderr)
        return 1
    by_room: dict[str, list[dict]] = {}
    for row in rows:
        by_room.setdefault(row["room"], []).append(row)
    print(f"\n{args.game}, {args.size}, {args.preset}"
          f"{', render scale ' + args.scale if args.scale else ''}, dynamic resolution "
          f"{'on' if args.dynamic == 'true' else 'off'}, {args.fps} fps asked\n")
    print("| Room | Frames | fps | Slowest 1% | Over budget | GPU ms | GPU ms, 99% | Scale | Lowest |")
    print("|---|---|---|---|---|---|---|---|---|")
    for room in sorted(by_room, key=lambda name: summary(by_room[name], budget)["fps"]):
        print(line(room, summary(by_room[room], budget)))
    print(line("**All**", summary(rows, budget)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
