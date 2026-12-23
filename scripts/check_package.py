#!/usr/bin/env python3
"""Checks a release archive the way a player gets it (ADR-0081, ADR-0203).

    python scripts/check_package.py build/packages/daidalos-manor-0.3.0-windows-x64.zip [--seconds 75]
                                    [--setting renderer.quality low] [--frames 60]

The product, the manor, the factory or the engine, is read from the archive's name. Unpacks the archive into an empty
temporary folder, checks that what its user needs is in it (the program, the settings, assets/, the licences) and
that the rest is not (the other products' programs and assets, PDBs), then starts the program from that folder, with
no build tree to fall back on: the game in its level, the editor on its starter level, then playing it. The program must
still be running after its seconds, leave no crash dump, and write no error to its log, nor a warning that a file is
missing. Other warnings are listed. The folder is deleted after, unless --keep is given.

Where frames are slow, as on a CPU, --frames says after how many the program is to quit by itself instead, --seconds
then being the longest it may take. --contents starts nothing, for a machine without a GPU.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile
from pathlib import Path

COMMON = ["assets/Shared/LICENSE.md", "assets/Shared/Sounds", "assets/Shared/Weapons/pistol_9mm/pistol_9mm.gltf",
          "assets/Fonts/OFL.txt", "assets/Text/en.json", "assets/Items/first_aid.gltf", "assets/credits.txt",
          "daidalos.cfg", "LICENSE-MIT", "LICENSE-APACHE", "THIRD_PARTY_NOTICES", "README.txt"]
PRODUCTS = {
    "manor": {"programs": ["manor"], "assets": "Manor", "seconds": 75.0,
              "files": ["manor.cfg", "assets/Manor/Manor.level.json", "assets/Manor/Manor.paths",
                        "assets/Manor/Text/en.json"],
              # The first start asks for the screen's brightness: the check goes past it, into the house.
              "arguments": ["+manor.menu", "false", "+manor.calibrated", "true"], "dumps": "crashdumps/manor"},
    "factory": {"programs": ["sandbox"], "assets": "Factory", "seconds": 25.0,
                "files": ["sandbox.cfg", "assets/Factory/Factory.level.json"],
                "arguments": ["+sandbox.menu", "false"], "dumps": "crashdumps"},
    "engine-next": {"programs": ["editor", "texture-tool", "crash-report"], "assets": "Starter", "seconds": 25.0,
                    "files": ["editor.cfg", "assets/Starter/Starter.level.json"],
                    "arguments": [], "dumps": "crashdumps"},
}
PROGRAMS = {"manor", "sandbox", "editor", "texture-tool", "crash-report", "level-viewer"}
# How the engine says that a file it was asked for is not there.
MISSING = re.compile(r"not found|missing|cannot open|can't open|could not open|cannot read|no such file|does not exist",
                     re.IGNORECASE)
FORBIDDEN_SUFFIXES = {".pdb", ".ilk", ".lib", ".exp"}


def unpack(archive: Path, into: Path) -> Path:
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as opened:
            opened.extractall(into)
    else:
        with tarfile.open(archive) as opened:
            opened.extractall(into, filter="data")
    # CPack puts everything in one folder named after the archive.
    entries = list(into.iterdir())
    return entries[0] if len(entries) == 1 and entries[0].is_dir() else into


def product_of(archive: Path) -> str:
    for name in PRODUCTS:
        if archive.name.startswith(f"daidalos-{name}-"):
            return name
    raise SystemExit(f"{archive.name} is not named after a product: {', '.join(PRODUCTS)}")


def executable(name: str) -> str:
    return f"{name}.exe" if os.name == "nt" else name


def run(root: Path, name: str, dumps_in: Path, arguments: list[str], seconds: float, frames: int) -> list[str]:
    """Starts a program from the unpacked folder and says what went wrong, if anything."""
    problems = []
    command = [str(root / executable(name)), "+window.fullscreen", "false"] + arguments
    if frames > 0:
        command += [f"+{name}.frames", str(frames)]
    print("Starting", " ".join(command[1:]), flush=True)
    process = subprocess.Popen(command, cwd=root)
    try:
        code = process.wait(seconds)
        if frames == 0 or code != 0:
            problems.append(f"{name} stopped by itself, exit code {code}")
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
        if frames > 0:
            problems.append(f"{name} had not drawn {frames} frames after {seconds:.0f} s")
    dumps = list(dumps_in.glob("*.dmp")) if dumps_in.exists() else []
    if dumps:
        problems.append(f"{name}'s crash dumps: {[dump.name for dump in dumps]}")
    log = root / f"{name}.log"
    if not log.exists():
        problems.append(f"no {log.name}")
    else:
        lines = log.read_text(encoding="utf-8", errors="replace").splitlines()
        warnings = [line for line in lines if "[warning]" in line]
        problems += [f"{log.name}: {line}" for line in lines if "[error]" in line or "[critical]" in line]
        problems += [f"{log.name}: {line}" for line in warnings if MISSING.search(line)]
        print(f"{log.name}: {len(lines)} lines, {len(warnings)} warnings")
        for line in warnings:
            print(f"  {line}")
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--seconds", type=float, help="how long the program must keep running")
    parser.add_argument("--frames", type=int, default=0, help="quit after this many frames instead")
    parser.add_argument("--setting", nargs=2, action="append", default=[], metavar=("NAME", "VALUE"),
                        help="a setting for the program, such as window.width 320")
    parser.add_argument("--contents", action="store_true", help="only look at what is in it: nothing is started")
    parser.add_argument("--keep", action="store_true", help="keep the unpacked folder")
    arguments = parser.parse_args()
    name = product_of(arguments.archive)
    product = PRODUCTS[name]
    seconds = arguments.seconds or product["seconds"]
    settings = [part for key, value in arguments.setting for part in (f"+{key}", value)]

    folder = Path(tempfile.mkdtemp(prefix="daidalos_package_"))
    problems = []
    try:
        root = unpack(arguments.archive, folder)
        print(f"Unpacked into {root}")
        for required in COMMON + product["files"] + [executable(program) for program in product["programs"]]:
            if not (root / required).exists():
                problems.append(f"missing: {required}")
        others = {executable(program) for program in PROGRAMS - set(product["programs"])}
        for path in root.rglob("*"):
            if path.name in others or path.suffix.lower() in FORBIDDEN_SUFFIXES or \
                    path.name.endswith(".play.level.json"):
                problems.append(f"should not ship: {path.relative_to(root)}")
        for other in PRODUCTS.values():
            if other is not product and (root / "assets" / other["assets"]).exists():
                problems.append(f"should not ship: assets/{other['assets']}")
        program = product["programs"][0]
        dumps = root / product["dumps"]
        if not arguments.contents and not any(problem.startswith("missing") for problem in problems):
            problems += run(root, program, dumps, product["arguments"] + settings, seconds, arguments.frames)
            if program == "editor":
                problems += run(root, program, dumps, ["+editor.play", "true"] + settings, seconds, arguments.frames)
    finally:
        if arguments.keep:
            print(f"Kept {folder}")
        else:
            shutil.rmtree(folder, ignore_errors=True)
    for problem in problems:
        print(f"PROBLEM: {problem}")
    print("The package is fine." if not problems else f"{len(problems)} problem(s).")
    return 0 if not problems else 1


if __name__ == "__main__":
    sys.exit(main())
