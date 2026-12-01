# ADR-0173: The entrance hall, rebuilt

- **Status:** Accepted (the owner, 2026-12-01: "yes for now"; the palette and the wear are right; "not dark enough", so its lights were dimmed; the same finish for the other rooms, and far more work on the house's front and entrance)
- **Date:** 2026-12-01

## Context

Manor step 28.7 (`docs/proposals/manor.md`), the third of the architecture pass (ADR-0170): the entrance hall as the proof of what the pass gives, before the other rooms are built the same way. The owner reviews it here.

## Decision

**The hall is the kit's** (ADR-0171, ADR-0172), from the plan and its style:

| Part | What it is now |
|---|---|
| Floor | Scuffed black and white marble tiles |
| Walls | An oak skirting and wainscot of raised panels under a dado rail; gold damask above, framed into panels by gilt mouldings; a picture rail, an oak frieze and a string course level with the landing; damask again to a dentil cornice |
| Ceiling | Twelve coffers between oak beams, each with a gilt moulding round flaking plaster and a rose; the chandeliers hang from two of them |
| Windows | Two, arched, 5 m tall, either side of the front door: reveals, sills, architraves, glazing bars, rain on the glass, and red velvet drapes on brass poles, drawn back |
| Doors | The front door's pair in a stone surround outside and a cased frame with an overdoor inside; pairs to the dining and drawing rooms; the gallery's door on the landing |
| Staircase | The flight of ADR-0171, with a carpet whose borders run up its sides |
| Landing | Oak boards, a panelled fascia with a nosing and a bed moulding, beams and a plaster soffit, on two turned columns |
| Chimneypiece | Marble: panelled legs, a frieze with a tablet, a moulded shelf, a firebox of sooted brick with an iron grate, a hearth slab |

**New in the kit for it** (`kit2/pieces.py`): the column, the landing, the chimneypiece and the drapes. The plan lists where they go (`COLUMNS`, `FIREPLACES`, a window's `drapes`); the grey box gives columns and chimneypieces a static box.

**Shells have an outer face:** plain stone a wall's thickness behind each wall, cut where its windows are, and over the ceiling. From the court the house is no longer seen through, and no light leaks in. Windows' reveals go through the whole wall.

**The moon shines down.** Its rotation had the wrong sign since the grey box was made (ADR-0141): it shone upwards, so the house never had moonlight, and lightning, which flashes the same light, lit nothing. It now comes from the south-west at 38 degrees, into the south and west windows.

**Light:**
- flames take their colour from their temperature (2300 K) with a pale tint. The first dressing multiplied a deep orange by 1900 K, and every room drowned in one red-orange;
- the chandeliers' lights hang lower, under the middle of their coffers;
- after the owner's review, darker: the chandeliers at 13 cd, the sconces at 0.7 cd, the fire at 3.2 cd, the moon at 4 lux. Candlelight is pools in the dark, not a lit room;
- damp under the tall windows' sills and grime where it dried on the floor; soot before the hearth.

**A window is a way to see out** (found by the owner from the hall's window): the court's statues and far wall vanished through the glass, leaving their shadows, because a room is drawn only when a doorway's cell shows it (ADR-0089). Each window onto another room now has a cell, as doorways have.

**The first dressing's props stay** (ADR-0169), placed as they were, on the new mantel and against the new walls.

**The tour:** `make_hall_tour.py` writes `hall_tour.sequence.json`, 57 seconds from the court through the front door, round the hall, under the landing and up the stairs.

## Consequences

- **Measured** (High, native 1080p, dynamic resolution off, RTX 3090): 14.7 ms of GPU in the hall, as before the pass. The shell is 50,000 triangles in one model.
- **Tested:** the level's audit (doors, stairs, props) and `BlocksTest`'s manor tests pass with the hall's shell.
- **Recorded:** `build/recordings/hall_tour.mp4`, and captures from six stations (`capture_stations.py`).
- **Size:** the kit is 197 MB, 25 MB more than after 28.6 (velvet, stone, the shell's pieces).
- **Known limits, for 28.8 and 28.9:**
  - the stairs' sides under the strings are plain boards, not panelled;
  - nothing is broken yet: no missing balusters, fallen plaster, torn drapes or dust sheets;
  - the upper walls have frames but no portraits, and no pilasters;
  - the house's front is bare stone: no surrounds, cornice or porch, and the wings beside it are still grey boxes;
  - through an open door, the camera sees the rooms that are still grey boxes;
  - little moonlight reaches the floor: the windows are narrow for their height and the drapes take part of them.
