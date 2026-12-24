#!/usr/bin/env python3
"""Measures a game over camera flights, frame by frame, and says how each room of the level ran (ADR-0168).

    python scripts/profile_flight.py --sequences Manor/Sequences/slice_tour.sequence.json,...
                                     [--game manor] [--build build/windows-msvc] [--size 2560x1440]
                                     [--preset high] [--scale 1.0] [--dynamic true] [--fps 60]
                                     [--level assets/Manor/Manor.level.json] [--out build/profile/flight]
                                     [--from-root]

Starts the game once per sequence, in a window of the size asked for, without vsync or the menu, on the preset,
with dynamic resolution as asked. The shipping build looks for its assets where it runs from, and has none beside
its executable before it is packaged: give it --from-root to run it from the repository's root; the log it leaves
there is removed. The game plays the sequence (<game>.sequence), keeps every frame's time,
GPU time, render scale and camera place (renderer.log_frames), and stops where the flight ends. The script then
finds each frame's room from the level's map cells (entities of the kind map_room) and prints a Markdown table, a
line per room and one for the whole: frames, frames per second, the rate of the slowest hundredth, the share of
frames over the budget, the GPU's time and the render scale. Two more tables follow (ADR-0206): the GPU's groups of
passes by room, and what the slowest hundredth of the frames spent more on than the others, zone by zone of the CPU.

The frame's time is the clock's, the CPU's part included; the GPU's time is of the last frame the GPU finished.
A window larger than the display is shrunk by the system: the size must fit it.

What the game is started with is never what was typed: the game, the preset, the build and the sequences are picked
from what exists, the numbers are read as numbers, and the frames are written under build/.
"""

import argparse
import csv
import json
import math
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# A frame is late when it took this much of the budget, as the game's own summary counts (app::Summarize).
LATE = 1.1
GAMES = ("manor", "sandbox")
PRESETS = ("low", "medium", "high", "ultra")


def one_of(known, asked: str):
    """The known thing that is the one asked for, or None: what goes on is the known one, not what was typed."""
    return next((thing for thing in known if str(thing) == asked), None)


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


def mean(rows: list[dict], part: str) -> float:
    return sum(row.get(part, 0.0) for row in rows) / len(rows)


def gpu_table(by_room: dict[str, list[dict]], rows: list[dict], most: int = 14) -> list[str]:
    """The groups of passes that take the most over the whole flight, each room's milliseconds in a column."""
    parts = sorted((part for part in parts_of(rows) if part.startswith("gpu ")),
                   key=lambda part: mean(rows, part), reverse=True)[:most]
    if not parts:
        return []
    rooms = sorted(by_room, key=lambda name: len(by_room[name]), reverse=True)[:8]
    lines = ["| GPU ms | All | " + " | ".join(rooms) + " |", "|---" * (len(rooms) + 2) + "|"]
    for part in parts:
        cells = [mean(rows, part)] + [mean(by_room[room], part) for room in rooms]
        lines.append(f"| {part.removeprefix('gpu ')} | " + " | ".join(f"{cell:.2f}" for cell in cells) + " |")
    return lines


def slow_table(rows: list[dict], most: int = 14) -> list[str]:
    """What the slowest hundredth of the frames spent more on than the others, the most first."""
    ranked = sorted(rows, key=lambda row: row["frame_ms"], reverse=True)
    count = max(1, len(ranked) // 100)
    slow, others = ranked[:count], ranked[count:]
    zones = [part for part in parts_of(rows) if part.startswith("cpu ")]
    if not others or not zones:
        return []
    for row in rows:
        # What no zone timed: the window's events, and what the system did meanwhile.
        row["cpu (no zone)"] = max(0.0, row["frame_ms"] - sum(row.get(zone, 0.0) for zone in zones))
    zones.append("cpu (no zone)")
    more = sorted(((mean(slow, zone) - mean(others, zone), zone) for zone in zones), reverse=True)[:most]
    lines = [f"| CPU ms, own time | The {count} slowest | The others | More |", "|---|---|---|---|",
             f"| **Frame** | {mean(slow, 'frame_ms'):.2f} | {mean(others, 'frame_ms'):.2f} | "
             f"{mean(slow, 'frame_ms') - mean(others, 'frame_ms'):.2f} |"]
    lines += [f"| {zone.removeprefix('cpu ')} | {mean(slow, zone):.2f} | {mean(others, zone):.2f} | {extra:.2f} |"
              for extra, zone in more if extra > 0.005]
    return lines


def parts_of(rows: list[dict]) -> list[str]:
    """The zones and groups of any of the flights: each flight's file has those it met."""
    return sorted({part for row in rows for part in row if part.startswith(("cpu ", "gpu "))})


def line(name: str, numbers: dict) -> str:
    return (f"| {name} | {numbers['frames']} | {numbers['fps']:.0f} | {numbers['low']:.0f} | "
            f"{numbers['late'] * 100:.1f}% | {numbers['gpu']:.1f} | {numbers['gpu_high']:.1f} | "
            f"{numbers['scale']:.2f} | {numbers['scale_low']:.2f} |")


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", default="manor", choices=GAMES)
    parser.add_argument("--build", default="build/windows-msvc", help="a build directory under build/")
    parser.add_argument("--sequences", required=True, help="sequence files under assets/, separated by commas")
    parser.add_argument("--size", default="2560x1440")
    parser.add_argument("--preset", default="high", choices=PRESETS)
    parser.add_argument("--scale", type=float, default=0.0, help="renderer.render_scale; the preset's when 0")
    parser.add_argument("--dynamic", default="true", choices=["true", "false"])
    parser.add_argument("--fps", type=int, default=60, help="the frame rate dynamic resolution holds")
    parser.add_argument("--level", default="assets/Manor/Manor.level.json")
    parser.add_argument("--out", default="build/profile/flight", help="where the frames are kept, under build/")
    parser.add_argument("--timeout", type=float, default=900.0, help="seconds to wait for each flight")
    parser.add_argument("--from-root", action="store_true",
                        help="run the game from the repository's root instead of from beside its executable")
    args = parser.parse_args()

    # Only what exists is started, and only with what is known: none of what was typed goes to the game as it is.
    game = one_of(GAMES, args.game)
    preset = one_of(PRESETS, args.preset)
    builds = [entry for entry in (ROOT / "build").iterdir() if entry.is_dir()] if (ROOT / "build").is_dir() else []
    build = next((entry for entry in builds if entry.name == Path(args.build).name), None)
    assets = ROOT / "assets"
    known = sorted(found.relative_to(assets).as_posix() for found in assets.rglob("*.sequence.json"))
    sequences = [one_of(known, asked.strip().replace("\\", "/")) for asked in args.sequences.split(",")]
    try:
        width, height = (int(side) for side in args.size.lower().split("x"))
    except ValueError:
        width, height = 0, 0
    out = (ROOT / args.out).resolve()
    problems = []
    if game is None or preset is None:
        problems.append("the game or the preset is not one this script knows")
    if build is None:
        problems.append(f"no build directory {Path(args.build).name} under build/")
    if None in sequences:
        problems.append("a sequence is not a .sequence.json file under assets/")
    if not (320 <= width <= 7680 and 200 <= height <= 4320):
        problems.append("the size is not <width>x<height>")
    if not (0.0 <= args.scale <= 1.0 and 1 <= args.fps <= 1000):
        problems.append("the scale is from 0 to 1 and the frame rate from 1 to 1000")
    if not out.is_relative_to(ROOT / "build"):
        problems.append("--out is not under build/")
    if problems:
        print("; ".join(problems), file=sys.stderr)
        return 1

    # Where Visual Studio's generator puts it, then the others'.
    places = [build / "apps" / game / "Release" / f"{game}.exe", build / "apps" / game / f"{game}.exe",
              build / "apps" / game / game]
    exe = next((place for place in places if place.is_file()), places[0])
    if not exe.exists():
        print(f"No {exe}: build the Release {game} first", file=sys.stderr)
        return 1
    run_from = ROOT if args.from_root else exe.parent
    out.mkdir(parents=True, exist_ok=True)
    rooms = cells_of(ROOT / args.level)
    budget = 1000.0 / args.fps
    dynamic = "true" if args.dynamic == "true" else "false"
    # The game writes its frames to a place of the script's own; they are kept under --out after.
    written = ROOT / "build" / "profile" / "flight_frames.csv"
    written.parent.mkdir(parents=True, exist_ok=True)

    rows: list[dict] = []
    for sequence in sequences:
        frames = out / (Path(sequence).name.split(".")[0] + ".csv")
        frames.unlink(missing_ok=True)
        written.unlink(missing_ok=True)
        command = [str(exe), "+window.fullscreen", "false", "+window.width", str(width), "+window.height",
                   str(height), "+renderer.vsync", "false", f"+{game}.menu", "false", f"+{game}.calibrated", "true",
                   "+renderer.quality", preset, "+renderer.dynamic_resolution", dynamic,
                   "+renderer.target_fps", str(int(args.fps)), f"+{game}.sequence", sequence,
                   "+renderer.log_frames", str(written)]
        if args.scale > 0.0:
            command += ["+renderer.render_scale", f"{float(args.scale):.3f}"]
        log = run_from / f"{game}.log"
        kept = log.exists()
        try:
            subprocess.run(command, cwd=run_from, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           timeout=args.timeout, check=False)
        except subprocess.TimeoutExpired:
            print(f"{sequence}: still running after {args.timeout:.0f} s", file=sys.stderr)
            return 1
        if not written.exists():
            print(f"{sequence}: no frame log; see {log}", file=sys.stderr)
            return 1
        shutil.move(written, frames)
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
    print(f"\n{game}, {width}x{height}, {preset}"
          f"{f', render scale {args.scale:g}' if args.scale > 0.0 else ''}, dynamic resolution "
          f"{'on' if dynamic == 'true' else 'off'}, {args.fps} fps asked\n")
    print("| Room | Frames | fps | Slowest 1% | Over budget | GPU ms | GPU ms, 99% | Scale | Lowest |")
    print("|---|---|---|---|---|---|---|---|---|")
    for room in sorted(by_room, key=lambda name: summary(by_room[name], budget)["fps"]):
        print(line(room, summary(by_room[room], budget)))
    print(line("**All**", summary(rows, budget)))
    for table in (gpu_table(by_room, rows), slow_table(rows)):
        if table:
            print("\n" + "\n".join(table))
    return 0


if __name__ == "__main__":
    sys.exit(main())
