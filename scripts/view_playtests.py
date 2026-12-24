#!/usr/bin/env python3
# Daidalos Engine Next
# Copyright (C) 2011-2026 Stéphane Baudoux
# SPDX-License-Identifier: MIT OR Apache-2.0
"""Draws what playtests left (ADR-0209) over the level's map, several runs at once.

    python3 scripts/view_playtests.py build/.../playtests/manor
    python3 scripts/view_playtests.py one.jsonl two.jsonl

A run is recorded with `+playtest.record true`: a file of JSON lines in playtests/<game> beside the saves. This writes
one page, playtests.html in the current directory, that needs no network and nothing else: a map for each floor, its
rooms shaded by the time spent in them, with the ways walked and where the player was hurt, died and shot; the house's
menace over each run; and the numbers of each room. The runs to look at are chosen on the page. Nothing leaves the
machine.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

# A place a second is kept: longer between two, the clock stood still (a cinematic, a menu).
LONGEST_LOOK = 2.0
# Always this name, where it is run: a path from outside would only be one more thing to check.
PAGE_FILE = "playtests.html"


def floor_of(rooms: list[dict], room: str, height: float) -> int | None:
    """The floor of a place in a room: one of the room's, the one whose rooms are nearest under it."""
    floors = next((r["floors"] for r in rooms if r["id"] == room), [])
    if len(floors) <= 1:
        return floors[0] if floors else None

    def under(floor: int) -> float:
        lows = [r["low"][1] for r in rooms if r["floors"] == [floor]]
        return min((abs(height - low) for low in lows), default=float("inf"))

    return min(floors, key=under)


def read_run(path: Path) -> dict:
    """A run as the page draws it. A last line cut short by a crash is left out."""
    lines = []
    for number, text in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        try:
            lines.append(json.loads(text))
        except json.JSONDecodeError:
            print(f"{path.name}, line {number}: left out, not whole", file=sys.stderr)
    if not lines or lines[0].get("playtest") != 1:
        raise ValueError(f"{path} is not a playtest")
    start, rooms = lines[0], lines[0]["rooms"]
    run = {
        "name": path.stem, "version": start["version"], "difficulty": start["difficulty"], "level": start["level"],
        "started": start["started"], "bot": start["bot"], "continued": start["continued"], "rooms": rooms,
        "looks": [], "events": [], "seconds": {}, "end": "left", "length": 0.0,
    }
    last = None
    for line in lines[1:]:
        run["length"] = line["t"]
        if "end" in line:
            run["end"] = line["end"]
        elif "event" in line:
            floor = floor_of(rooms, line["room"], line["at"][1])
            run["events"].append({"t": line["t"], "what": line["event"], "x": line["at"][0], "z": line["at"][2],
                                  "floor": floor, "room": line["room"], "by": line.get("by")})
            if line["event"] == "died":
                run["end"] = "died"
        else:
            if last is not None and line["t"] - last["t"] <= LONGEST_LOOK:
                run["seconds"][last["room"]] = run["seconds"].get(last["room"], 0.0) + line["t"] - last["t"]
            floor = floor_of(rooms, line["room"], line["at"][1])
            run["looks"].append([line["t"], line["at"][0], line["at"][2], floor, line.get("menace"), line["health"],
                                 line["rounds"]])
            last = line
    return run


PAGE = r"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>Playtests</title>
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
:root { color-scheme: light; --surface: #ffffff; --ink: #191919; --ink2: #666666; --line: #dddddd; --wall: #9a9a9a;
  --shot: #257de0; --hurt: #f47230; --died: #191919; --heat: 37,125,224; --way: #191919; }
@media (prefers-color-scheme: dark) {
  :root { color-scheme: dark; --surface: #191919; --ink: #efefef; --ink2: #9c9c9c; --line: #383838; --wall: #7a7a7a;
    --shot: #338ced; --hurt: #e76624; --died: #efefef; --heat: 51,140,237; --way: #efefef; } }
* { box-sizing: border-box; }
body { margin: 0; padding: 24px; background: var(--surface); color: var(--ink);
  font: 14px/1.45 system-ui, sans-serif; }
h1 { font-size: 20px; margin: 0 0 4px; } h2 { font-size: 15px; margin: 28px 0 8px; }
p { color: var(--ink2); margin: 0 0 12px; max-width: 75ch; }
table { border-collapse: collapse; } .wide { overflow-x: auto; }
th, td { text-align: right; padding: 4px 12px 4px 0; border-bottom: 1px solid var(--line); white-space: nowrap;
  font-variant-numeric: tabular-nums; }
th { color: var(--ink2); font-weight: 500; } .left { text-align: left; }
.maps, .charts { display: flex; flex-wrap: wrap; gap: 24px; align-items: flex-start; }
figure { margin: 0; } figcaption { font-weight: 600; margin-bottom: 4px; }
svg { display: block; max-width: 100%; height: auto; } svg text { fill: var(--ink); font-size: 10px; }
.room { stroke: var(--wall); stroke-width: 1; } .room:hover, .room:focus { stroke: var(--ink); stroke-width: 2; outline: none; }
.way { fill: none; stroke: var(--way); stroke-width: 1; stroke-opacity: .35; pointer-events: none; }
.mark { stroke: var(--surface); stroke-width: 2; paint-order: stroke; }
.legend { display: flex; flex-wrap: wrap; gap: 16px; color: var(--ink2); margin-bottom: 12px; align-items: center; }
.legend svg { display: inline-block; vertical-align: middle; margin-right: 4px; }
.scale { display: inline-block; width: 90px; height: 10px; vertical-align: middle; margin: 0 6px;
  background: linear-gradient(90deg, rgba(var(--heat),.05), rgba(var(--heat),.85)); border: 1px solid var(--line); }
#tip { position: fixed; pointer-events: none; background: var(--surface); border: 1px solid var(--wall);
  padding: 6px 8px; font-size: 12px; display: none; max-width: 280px; }
#tip b { display: block; } label { cursor: pointer; }
</style></head><body>
<h1>Playtests</h1><p id="sum"></p>
<div class="wide"><table id="runs"></table></div>
<h2>Where the time went, and what happened</h2>
<div class="legend">
<span>Less time<span class="scale"></span>more</span>
<span><svg width="14" height="14"><circle cx="7" cy="7" r="4" fill="var(--shot)"/></svg>shot</span>
<span><svg width="14" height="14"><path d="M7 2L12.5 12H1.5Z" fill="var(--hurt)"/></svg>hurt</span>
<span><svg width="14" height="14"><path d="M2 2L12 12M12 2L2 12" stroke="var(--died)" stroke-width="3"/></svg>died</span>
<span><svg width="20" height="14"><path d="M1 7H19" stroke="var(--way)" stroke-opacity=".5"/></svg>way walked</span>
</div>
<div class="maps" id="maps"></div>
<div id="menaceBox"><h2>The house's menace, run by run</h2>
<p>From 0 to 1 over the minutes played. The triangles are wounds, the cross a death.</p>
<div class="charts" id="menace"></div></div>
<h2>Room by room</h2><div class="wide"><table id="rooms"></table></div>
<div id="tip" role="status"></div>
<script id="data" type="application/json">@DATA@</script>
<script>
"use strict";
const runs = JSON.parse(document.getElementById("data").textContent);
const chosen = new Set(runs.map((_, i) => i));
const NS = "http://www.w3.org/2000/svg", tip = document.getElementById("tip");
const el = (name, attributes = {}, text) => { const e = document.createElementNS(NS, name);
  for (const [k, v] of Object.entries(attributes)) e.setAttribute(k, v); if (text !== undefined) e.textContent = text; return e; };
const cell = (row, text, tag = "td", left = false) => { const c = document.createElement(tag); c.textContent = text;
  if (left) c.className = "left"; row.append(c); return c; };
const time = s => Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0");
const called = id => id ? id.replaceAll("_", " ") : "outside the map";
const count = (run, what, room) => run.events.filter(e => e.what === what && (room === undefined || e.room === room)).length;
function tell(node, lines) {
  const show = (x, y) => { tip.replaceChildren(); lines().forEach((line, i) => { const e = document.createElement(i ? "div" : "b");
    e.textContent = line; tip.append(e); }); tip.style.display = "block";
    tip.style.left = Math.min(x + 14, innerWidth - tip.offsetWidth - 8) + "px";
    tip.style.top = Math.min(y + 14, innerHeight - tip.offsetHeight - 8) + "px"; };
  node.addEventListener("pointermove", e => show(e.clientX, e.clientY));
  node.addEventListener("pointerleave", () => tip.style.display = "none");
  node.addEventListener("focus", () => { const r = node.getBoundingClientRect(); show(r.x + r.width / 2, r.y + r.height / 2); });
  node.addEventListener("blur", () => tip.style.display = "none"); }
function mark(what, x, y) {
  if (what === "shot") return el("circle", { cx: x, cy: y, r: 4, fill: "var(--shot)", class: "mark" });
  if (what === "hurt") return el("path", { d: `M${x} ${y - 6}l6 11h-12z`, fill: "var(--hurt)", class: "mark" });
  return el("path", { d: `M${x - 5} ${y - 5}l10 10m0 -10l-10 10`, stroke: "var(--died)", "stroke-width": 3 }); }
function drawRuns() {
  const table = document.getElementById("runs"), head = document.createElement("tr");
  ["", "Run", "Difficulty", "Version", "Played", "Ended", "Hurt", "Shots"].forEach((t, i) => cell(head, t, "th", i < 4));
  table.replaceChildren(head);
  runs.forEach((run, i) => { const row = document.createElement("tr"), box = document.createElement("input");
    box.type = "checkbox"; box.checked = chosen.has(i); box.id = "run" + i;
    box.addEventListener("change", () => { box.checked ? chosen.add(i) : chosen.delete(i); draw(); });
    cell(row, "", "td", true).append(box); const name = cell(row, "", "td", true), label = document.createElement("label");
    label.htmlFor = box.id; label.textContent = run.name + (run.bot ? " (bot)" : "") + (run.continued ? " (from a save)" : "");
    name.append(label); cell(row, run.difficulty, "td", true); cell(row, run.version, "td", true);
    cell(row, time(run.length)); cell(row, run.end); cell(row, count(run, "hurt")); cell(row, count(run, "shot"));
    table.append(row); }); }
function drawMaps(some, rooms, seconds) {
  const maps = document.getElementById("maps"); maps.replaceChildren();
  const floors = [...new Set(rooms.flatMap(r => r.floors))].sort((a, b) => b - a);
  const most = Math.max(1, ...Object.values(seconds));
  for (const floor of floors) {
    const here = rooms.filter(r => r.floors.includes(floor));
    const low = [Math.min(...here.map(r => r.low[0])), Math.min(...here.map(r => r.low[2]))];
    const high = [Math.max(...here.map(r => r.high[0])), Math.max(...here.map(r => r.high[2]))];
    const scale = Math.min(12, 620 / (high[0] - low[0])), pad = 8;
    const X = x => pad + (x - low[0]) * scale, Z = z => pad + (z - low[1]) * scale;
    const width = 2 * pad + (high[0] - low[0]) * scale, height = 2 * pad + (high[1] - low[1]) * scale;
    const svg = el("svg", { width, height, viewBox: `0 0 ${width} ${height}`, role: "img", "aria-label": "Floor " + floor });
    const labels = [];
    for (const room of [...here].sort((a, b) => (b.high[0] - b.low[0]) * (b.high[2] - b.low[2]) - (a.high[0] - a.low[0]) * (a.high[2] - a.low[2]))) {
      const s = seconds[room.id] || 0, w = (room.high[0] - room.low[0]) * scale, h = (room.high[2] - room.low[2]) * scale;
      const box = el("rect", { x: X(room.low[0]), y: Z(room.low[2]), width: w, height: h, class: "room", tabindex: 0,
        fill: s ? `rgba(var(--heat),${(0.08 + 0.72 * Math.sqrt(s / most)).toFixed(3)})` : "transparent" });
      tell(box, () => [called(room.id), time(s) + " a run", "Hurt " + some.reduce((n, r) => n + count(r, "hurt", room.id), 0) +
        ", died " + some.reduce((n, r) => n + count(r, "died", room.id), 0) + ", shots " + some.reduce((n, r) => n + count(r, "shot", room.id), 0)]);
      svg.append(box); const name = called(room.id);
      if (w > name.length * 6 + 6 && h > 14) labels.push(el("text", { x: X(room.low[0]) + 4, y: Z(room.low[2]) + 12, "pointer-events": "none" }, name)); }
    for (const run of some) { let d = "", last = null;
      for (const [t, x, z, at] of run.looks) { if (at !== floor) { last = null; continue; }
        d += (last !== null && t - last <= 2 ? "L" : "M") + X(x).toFixed(1) + " " + Z(z).toFixed(1); last = t; }
      svg.append(el("path", { d, class: "way" })); }
    for (const what of ["shot", "hurt", "died"]) for (const run of some) for (const e of run.events) {
      if (e.what !== what || e.floor !== floor) continue;
      const m = mark(what, X(e.x), Z(e.z)); m.setAttribute("tabindex", 0);
      tell(m, () => [what + (e.by ? " by " + e.by : ""), "at " + time(e.t) + ", " + called(e.room), run.name]); svg.append(m); }
    svg.append(...labels);
    const figure = document.createElement("figure"), caption = document.createElement("figcaption");
    caption.textContent = floor === 0 ? "Ground floor" : floor > 0 ? "Floor " + floor : "Below, floor " + floor;
    figure.append(caption, svg); maps.append(figure); } }
function drawMenace(some) {
  const box = document.getElementById("menace"); box.replaceChildren();
  const with_ = some.filter(r => r.looks.some(l => l[4] !== null));
  document.getElementById("menaceBox").hidden = !with_.length;
  const longest = Math.max(60, ...with_.map(r => r.length)), W = 440, H = 110, left = 26, bottom = 18;
  const X = t => left + t / longest * (W - left - 8), Y = v => 8 + (1 - v) * (H - bottom - 8);
  for (const run of with_) {
    const svg = el("svg", { width: W, height: H, viewBox: `0 0 ${W} ${H}`, role: "img", "aria-label": "Menace over " + run.name });
    for (const v of [0, 0.5, 1]) svg.append(el("path", { d: `M${left} ${Y(v)}H${W - 8}`, stroke: "var(--line)" }), el("text", { x: 2, y: Y(v) + 3 }, v));
    const step = Math.ceil(longest / 60 / 6);
    for (let m = 0; m * 60 <= longest; m += step) svg.append(el("text", { x: X(m * 60), y: H - 4, "text-anchor": "middle" }, m + (m ? "" : " min")));
    const looks = run.looks.filter(l => l[4] !== null);
    svg.append(el("path", { d: looks.map((l, i) => (i ? "L" : "M") + X(l[0]).toFixed(1) + " " + Y(l[4]).toFixed(1)).join(""),
      fill: "none", stroke: "var(--shot)", "stroke-width": 2, "stroke-linejoin": "round" }));
    for (const e of run.events) if (e.what !== "shot") svg.append(mark(e.what, X(e.t), H - bottom - 6));
    const hair = el("path", { stroke: "var(--ink2)", d: "" }), hit = el("rect", { x: left, y: 0, width: W - left, height: H, fill: "transparent" });
    let at = looks[0]; tell(hit, () => ["Menace " + at[4].toFixed(2), "at " + time(at[0]), "Health " + at[5] + ", rounds " + at[6]]);
    hit.addEventListener("pointermove", e => { const r = svg.getBoundingClientRect(), t = ((e.clientX - r.x) * W / r.width - left) / (W - left - 8) * longest;
      at = looks.reduce((a, b) => Math.abs(b[0] - t) < Math.abs(a[0] - t) ? b : a); hair.setAttribute("d", `M${X(at[0])} 4V${H - bottom}`); }, true);
    hit.addEventListener("pointerleave", () => hair.setAttribute("d", ""));
    svg.append(hair, hit); const figure = document.createElement("figure"), caption = document.createElement("figcaption");
    caption.textContent = run.name; figure.append(caption, svg); box.append(figure); } }
function drawRooms(some, rooms, seconds) {
  const table = document.getElementById("rooms"), head = document.createElement("tr");
  ["Room", "Time a run", "Been in by", "Hurt", "Died", "Shots"].forEach((t, i) => cell(head, t, "th", !i)); table.replaceChildren(head);
  for (const room of [...rooms].sort((a, b) => (seconds[b.id] || 0) - (seconds[a.id] || 0))) { const row = document.createElement("tr");
    cell(row, called(room.id), "td", true); cell(row, time(seconds[room.id] || 0));
    cell(row, some.filter(r => r.seconds[room.id]).length + " of " + some.length);
    for (const what of ["hurt", "died", "shot"]) cell(row, some.reduce((n, r) => n + count(r, what, room.id), 0)); table.append(row); } }
function draw() {
  const some = runs.filter((_, i) => chosen.has(i)), rooms = (some.at(-1) || runs.at(-1)).rooms, seconds = {};
  for (const run of some) for (const [room, s] of Object.entries(run.seconds)) seconds[room] = (seconds[room] || 0) + s / some.length;
  document.getElementById("sum").textContent = some.length + " of " + runs.length + " runs of " + runs[0].level + ". The time in a room is the mean of the runs chosen.";
  drawMaps(some, rooms, seconds); drawMenace(some); drawRooms(some, rooms, seconds); }
drawRuns(); draw();
</script></body></html>
"""


def page_of(runs: list[dict]) -> str:
    # "</script>" in a name would end the data.
    return PAGE.replace("@DATA@", json.dumps(runs, separators=(",", ":")).replace("<", "\\u003c"))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("runs", nargs="+", type=Path, help="playtests, or directories of them")
    args = parser.parse_args()
    files = [f for path in args.runs for f in (sorted(path.glob("*.jsonl")) if path.is_dir() else [path])]
    runs = []
    for file in files:
        try:
            runs.append(read_run(file))
        except (OSError, ValueError, KeyError) as error:
            print(f"{file}: {error}", file=sys.stderr)
    if not runs:
        print("No playtest to show", file=sys.stderr)
        return 1
    if len({run["level"] for run in runs}) > 1:
        print("The runs are of several levels: name those of one", file=sys.stderr)
        return 1
    Path(PAGE_FILE).write_text(page_of(sorted(runs, key=lambda run: run["started"])), encoding="utf-8")
    print(f"{len(runs)} runs in {PAGE_FILE}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
