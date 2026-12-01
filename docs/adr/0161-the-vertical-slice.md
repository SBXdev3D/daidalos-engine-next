# ADR-0161: The vertical slice

- **Status:** Accepted (the owner, 2026-12-01: "it's good"; detail pass in 28.4)
- **Date:** 2026-12-01

## Context

Manor step 28.3 (`docs/proposals/manor.md`): the entrance hall, the west wing and the front court to final quality (the light, dressing, sound, rain and fights), about 10 minutes of play, recorded and sent to the owner for review. The rest of the house waits for this.

**Before this step,** the house was the grey box of Phase 24: coloured blocks, ceiling lamps, zombies and dogs, doors, keys, pickups, puzzles, save rooms, the map. Phase 27 gave it candles, oil lamps, a hearth fire and a storm (ADR-0158). The kit (ADR-0159) and the props (ADR-0160) are made.

## Decision

The slice is dressed by `dress_slice.py` in the scripts repo, after `light_manor.py`. It edits `Manor.level.json` in place and can run again: it keeps the walls it splits in `dress_slice_walls.json`, and everything it adds is in the editor folder "Slice".

**The rooms:**
- **Front court:** paving, brick walls, lanterns either side of the door, rain and its sound, the storm.
- **Entrance hall (8 m):** marble floor, red paper.
- **West wing:**
  - dining room: green paper, boards;
  - servants' corridor: ochre paper, boards and a red runner;
  - kitchen and pantry: plaster and tiles.
- **Portrait gallery** (up the hall's stairs): red paper, boards.

**Walls stay the grey box's blocks, covered with the kit's sets.**
- **Dressing:** along every papered wall's foot, blocks of dark wood make a panelled wainscot with its dado rail and skirting, and a plaster cornice runs under every ceiling. This is the kit pieces' dressing, at any length, round every doorway.
- **Why not kit pieces:** the house's walls come in lengths and openings the 2 m pieces don't fit, and the editor still places, sizes and walks on blocks.

**Windows:**
- **Where:** two in the dining room's west wall and two in its south wall, one in the kitchen's west wall, one either side of the hall's front door.
- **How:** each wall block is split around a kit window piece: frame, glazing bars, a pane with rain on it (ADR-0158), lace inside, grime on the glass, and the rain's sound close to it.
- **From the court:** its north wall, which doubles the house's front, is opened where the windows are behind it. Their candlelight shows from the court.

**Furniture and wear:**
- **Hall:** a console with two candles under the Rembrandt, armchairs round a table, a Gothic cabinet, a mirror, *Isle of the Dead*, cobwebs, damp high on a wall; its chandeliers hung at 6.4 m.
- **Dining room:** six Gothic chairs round the candlelit table, a cabinet, Friedrich's abbey, grime by the door.
- **Corridor:** *The Nightmare* and a cobweb.
- **Kitchen:** a table with a candle and a letter, a dresser, shelves, soot over the range's place, and its oil lamp, flickering.
- **Pantry:** shelves and cobwebs.
- **Gallery:** the portrait puzzle's four paintings on the wall above their dials, each under a picture light.

**Exposure:** the house keeps a fixed EV 0. The eye's adaptation, metered on the lamps' hot spots on the ceilings, darkened the candlelit rooms, and was taken out. The moon is 2 lux, brighter than a real moon, which showed as black.

**Fights:** the grey box's zombies stay as they were: one in the hall, two in the dining room, one in the corridor, two in the kitchen, one in the pantry.

**The play:** the court, the hall, the west wing (the raven key is in the kitchen), the hall's stairs to the gallery, and its portrait puzzle, which gives the serpent key to the cellars beyond the slice.

**The recording:** `make_slice_tour.py` writes `slice_tour.sequence.json`, a 96-second flight through the slice. It is recorded with `+manor.sequence` and `+record.directory` (ADR-0123) and encoded with ffmpeg.

## Consequences

- **Tested:** `BlocksTest.TheManorsLevelsFindEveryFile`. The dressed house parses, and every model and texture it names is there.
- **Measured:** 115 to 120 FPS on High at 1080p (RTX 3090) in the slice's rooms, the GPU 5 to 7 ms, with 900 to 1,250 draws.
- **The first launch after the house's walls change** re-bakes Steam Audio's paths for a few seconds, at 11 FPS. `Manor.paths` is committed with the new walls.
- **For the owner to judge, from the recording and by playing:**
  - the light: too dark, or right for the horror?
  - the dressing's density;
  - the Gothic chairs;
  - the wallpaper colourways.
- **Known limits:**
  - the house's other rooms are still grey box;
  - the windows are where outer walls are, so some rooms have none;
  - the grey box's stairs and landing are plain blocks.
