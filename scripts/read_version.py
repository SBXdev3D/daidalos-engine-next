#!/usr/bin/env python3
"""Prints the engine's version, and fails when CMakeLists.txt and vcpkg.json disagree on it (ADR-0200)."""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main() -> int:
    project = re.search(r"^project\(.*?\)", (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"), re.M | re.S)
    found = re.search(r"\bVERSION\s+(\d+\.\d+\.\d+)\b", project.group(0)) if project else None
    cmake = found.group(1) if found else None
    vcpkg = json.loads((ROOT / "vcpkg.json").read_text(encoding="utf-8")).get("version-string")
    if cmake is None or cmake != vcpkg:
        print(f"CMakeLists.txt gives version {cmake}, vcpkg.json {vcpkg}: they must be the same X.Y.Z", file=sys.stderr)
        return 1
    print(cmake)
    return 0


if __name__ == "__main__":
    sys.exit(main())
