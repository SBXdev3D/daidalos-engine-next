#!/usr/bin/env python3
"""Checks that every text key the games name is in their English text table (ADR-0075, ADR-0140).

    python scripts/check_text_keys.py

A key the code or a sequence names but the English table lacks shows as the key itself on screen. This collects
the string literals of the games' sources (apps/game, apps/sandbox, apps/manor) and the sequences' text and caption
fields that look like keys (menu., options., hud., message., caption., subtitle., speaker., language., photo.,
inventory., item., map., room., typewriter., file., files., credits., difficulty.) and reports the missing ones. The files a
level gives to read (ADR-0166: an entity's "file" tag, and the player's "files") need their title and their body, and
the credits' headings (assets/credits.txt) their text. A game's sequences may also use its own text: the manor's, under assets/Manor/Text, goes
over the engine's assets/Text. A literal that ends with a dot is a prefix the code completes (message.key.<name>):
it is fine when some key starts with it. Exits 1 when it finds any key missing.
"""

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KEY = re.compile(r'"((?:menu|options|hud|message|caption|subtitle|speaker|language|photo|inventory|item|map|room|typewriter|file|files|credits|difficulty)\.[a-z0-9_.]+)"')
# The games with text of their own: their asset directory.
GAME_TEXT = ["Manor"]


def load(path):
    return json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}


def main():
    engine = load(ROOT / "assets" / "Text" / "en.json")
    games = {name: {**engine, **load(ROOT / "assets" / name / "Text" / "en.json")} for name in GAME_TEXT}
    every = set(engine).union(*[set(text) for text in games.values()])
    used = {}
    files = []
    for app in ("game", "sandbox", "manor"):
        files += list((ROOT / "apps" / app).rglob("*.cpp")) + list((ROOT / "apps" / app).rglob("*.hpp"))
    files += list((ROOT / "assets").rglob("*.sequence.json"))
    for file in files:
        for key in KEY.findall(file.read_text(encoding="utf-8")):
            # A file's name (credits.txt) is not a key.
            if not key.endswith((".txt", ".json")):
                used.setdefault(key, file.relative_to(ROOT))
    # What a level gives to read: each file's title and body.
    for file in (ROOT / "assets").rglob("*.level.json"):
        for entity in json.loads(file.read_text(encoding="utf-8")).get("entities", []):
            game = entity.get("game") or {}
            for name in [game.get("file", "")] + game.get("files", "").split():
                if name:
                    used.setdefault(f"file.{name}.title", file.relative_to(ROOT))
                    used.setdefault(f"file.{name}.body", file.relative_to(ROOT))
    # The credits' headings.
    credits = ROOT / "assets" / "credits.txt"
    if credits.exists():
        for line in credits.read_text(encoding="utf-8").splitlines():
            line = line.strip()
            if len(line) > 2 and line.startswith("[") and line.endswith("]"):
                used.setdefault(line[1:-1].strip(), credits.relative_to(ROOT))
    missing = []
    for key, file in sorted(used.items()):
        # A sequence of a game is read with that game's text; code may serve any game.
        game = next((name for name in GAME_TEXT if file.parts[:2] == ("assets", name)), None)
        known = set(games[game]) if game else every
        if key.endswith("."):
            if not any(name.startswith(key) for name in known):
                missing.append(key)
        elif key not in known:
            missing.append(key)
    for key in missing:
        print(f"{used[key]}: '{key}' is in no English text table")
    print(f"{len(used)} keys used, {len(missing)} missing")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
