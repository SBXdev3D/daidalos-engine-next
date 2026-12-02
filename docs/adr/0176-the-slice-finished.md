# ADR-0176: The slice finished: wear, what fell, the court's growth, a new tour

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

Manor step 28.9 (`docs/proposals/manor.md`), the last of the architecture pass (ADR-0170). The hall (ADR-0173) and the slice's other rooms (ADR-0175) were built, and their limits were listed: the stairs' sides were plain boards, nothing was broken or fallen, the hall's upper frames were empty, and nothing grew in the court. The owner wants a house that looks old, used and abandoned. No room uses the first kit (ADR-0159) any more.

## Decision

**Wear on the walls and ceilings**, as decals drawn by script (`make_wear_decals.py`, seeded) and placed from the plan (`dress_wear.py`):

- cracks that run down from the cornice and fork, paper torn off in strips, damp running down, salts and pale mould, dead leaves;
- along each wall of the slice's six rooms, clear of its doors, windows and fireplace, and of what hangs or stands against it;
- stains on the ceilings; under some, the plaster that came down (three models of rubble: chunks and laths);
- cobwebs, and a frame fallen off its wall in the hall and in the dining room;
- leaves blown in through the front door, and against the court's walls.

What shows in candlelight is paler than the wall: bare plaster, salts, a crack's chipped edge. The first drawings were dark stains on dark walls, and were not seen.

The renderer draws the 64 decals nearest the camera. The level has 101, of which 40 are in the hall: each room stays under the limit.

**The stairs are panelled** (`kit2/stairs.py`): under each open string, a rail, stiles and raised fields cut to the slope; the grand flight's back has two rows of fields.

**Portraits hang in the hall's upper frames:** six more public-domain paintings (`PAINTINGS.md`), one frame in two, some askew. The casings' sizes moved to the plan, so that the script finds the kit's frames where the kit put them.

**Candle stands** (a new scripted prop) stand along the stairs' sides and under the landing. The panelling there had no light of its own, and was black.

**The court is left to itself** (`make_growth.py`):

- four dead trees, each in a pit of earth with a stone kerb. A script grows them: a trunk that forks into crooked limbs, about 10,000 triangles each, with Poly Haven's bark (CC0);
- a dead creeper on the house and on the court's walls, and dry weeds at the walls' feet, round the fountain, in its basin and between the cobbles. Both are cards with a drawn cut-out texture;
- lanterns on the gate's piers. The court's far end is in the moon's shadow.

**The first kit is retired:** its wall pieces in three colourways, its test room, and the two scripts that made them. The scripted props keep its mesh helper (`prop_mesh.py`).

**A new tour** (`slice_tour.sequence.json`, `make_slice_tour.py`), 132 seconds: the court, the hall and its stairs, the dining room, the corridor, the kitchen, the pantry, then a cut into the portrait gallery, whose door stays locked.

## Consequences

- **Seen:** captures of every room and of the court, and the tour, recorded on Ultra at 1080p as `build/recordings/slice_finished_tour.mp4`.
- **Tested:** the level's audit passes (346 checks; it now knows the fountain's basin). `BlocksTest` finds every decal's texture, and loads two levels where it loaded three.
- **Size:** the decals are 2.6 MB, the court's models and textures 1.7 MB, the bark 14 MB, the six paintings 2.9 MB. The first kit's 38 files are gone.
- **GPU time** (RTX 3090), logged over a hundred frames from the level's 600th:

  | Place | High, before | High, now | Ultra, before | Ultra, now |
  |---|---|---|---|---|
  | Hall, from the front door | 12.8 ms | 12.6, 13.3 ms | 17.4, 18.2 ms | 15.8 to 18.3 ms (five runs) |
  | Court, from the gate | 9.1 ms | 9.5, 9.6 ms | 11.4 ms | 12.1, 12.4 ms |
  | Dining room | 13.1 ms | 13.0, 13.1 ms | 17.9, 18.2 ms | 15.8 to 18.0 ms (four runs) |
  | Kitchen | 10.8 ms | 11.2, 11.3 ms | 13.7 ms | 13.8, 13.9 ms |

  At native 1080p, dynamic resolution off; "before" is main's level, drawn by the same build.

  - The court's trees, creeper, weeds and lanterns cost 0.5 ms on High and under 1 ms on Ultra. The kitchen's wear costs 0.5 ms on High.
  - In the hall and the dining room the step's cost is under what the method can tell: on Ultra the same settings read 15.8 or 18 ms from one run to the next. Zombies stand in both rooms; where they are by then may be what changes the frame. Not looked into.
- **At 1440p with dynamic resolution**, as the game ships, one run each:

  | Place | High | Ultra |
  |---|---|---|
  | Hall | 12.6 ms | 17.1 ms |
  | Court | 9.8 ms | 12.0 ms |
  | Dining room | 12.0 ms | 17.2 ms |
  | Kitchen | 12.4 ms | 13.9 ms |

  High holds 60 frames a second in the four places. Ultra misses it by half a millisecond in the hall and the dining room: its render size does not go under two thirds of the window's. At native 1080p, main's level reads the same as this one in both rooms.
- **The earlier tables were Ultra, not High.** The settings saved on the owner's machine (`manor.user.cfg`) have held Ultra since 2026-12-01; every run since without `+renderer.quality` was Ultra. ADR-0175's table is corrected. Timings now name their quality on the command line.
- **Known limits:**
  - the wear is in the slice's six rooms. The other rooms get theirs with their own steps (Phase 29);
  - more wear in one view needs more than 64 decals drawn;
  - the trees and the weeds do not move in the wind, and the weeds show as cards from above;
  - the court's west and south walls are in the moon's shadow, and black away from the gate's lanterns;
  - a tour's camera has no flashlight: what the candles do not reach is black in it;
  - Ultra does not hold 60 frames a second at 1440p in the hall and the dining room: for the release's step (30.3);
  - between two camera cues that leave a gap, a recording shows the game's own camera, and a fade cue across the gap did not cover it. The tour cuts instead. Not looked into; the story's scenes (30.1) will need fades.
