# ADR-0153: The puzzles, and how the house sounds

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 26.5 of the manor (`docs/proposals/manor.md`):
- the three puzzles (the portraits' order in the gallery, the study's clock and the boiler's pressure valves) as level components with sequence cues;
- sound muffled by walls and closed doors;
- reverb per room.

**Most of the sound already exists:**
- Steam Audio muffles the direct path through the level's acoustic meshes, doors that move included (ADR-0065).
- It brings sounds around corners along baked paths, and traces the reverb around the listener (ADR-0066).
- The grey box's blocks are in it.

Two things are missing:
- **Materials:** every block was concrete, so the cellars and the bedrooms rang alike. This step gives them their materials.
- **Reverb per room:** every sound takes the reverb of the listener's room, so a zombie in the hall heard from a cupboard sounds like the cupboard. The revised plan says so; this step's first draft wrongly took it as done. It is split into a step of its own, the plan's 26.5 (ADR-0154).

## Decision

- **Blocks have a surface:** `LevelBlock::surface` is kept in the level file and chosen in the editor's block panel.
  - Its acoustic material and what shots throw up come from it. Concrete stays the default, so older levels sound as before.
  - The grey box takes each block's surface from its colour, which was already its material: stone in the cellars and outer walls, plaster walls and ceilings, wooden floors and doors, gravel outdoors.
- **Puzzles** (`apps/sandbox/src/Puzzles.hpp`), one mechanism for all three:
  - **A dial:** an entity tagged `puzzle_dial`, with its puzzle, index, number of positions, starting position, axis, the text key each position says, and optionally an item it `needs` carried to turn. The interact key turns it one step about its axis.
  - **A puzzle:** an entity tagged `puzzle`, with its solution (each dial's position) and what solving it does: an item it `gives` (into the inventory, or the item box when it is full), the doors whose key it `unlocks`, a `sequence`, a `message`.
  - **Solving:** once solved, its dials stay, and what they needed is used up.
  - `TurnDial` holds the rules and returns what the level must do; the factory's code opens the doors, plays the sequence and the sound.
  - **The map:** an unsolved puzzle counts as something left in its room, as ADR-0151 noted.
  - **Saves:** the dials' positions and the puzzles solved are saved.
- **Examining:** an entity tagged `examine` says its text on the interact key: the puzzles' hints, and later notes.
- **In the house:**
  - **The study's clock** (12 positions), set to nine, gives the moth key. A note in the library says the father left it at nine.
  - **The gallery's four portraits**, turned to the family's order in a photograph in the master bedroom, give the serpent key.
  - **The boiler's three valves** need the valve handle from the kennels. At the pressures on a gauge sheet in the cellar workshop, they unlock the chapel's door, whose key is now `valves`.
  - **The attic** keeps the tin box with the crest.
  - **The way-through check:** `make_manor_greybox.py` now knows the puzzles (a puzzle gives its key once its room is reached and what it needs is held). The way through is still found: moth and raven, then serpent and the valve, then the valves, then the boathouse.
- **Text:** the positions' names, the hints and the solutions, in English and French.

## Consequences

- **Tested:**
  - Turning, and a whole turn coming back round.
  - A dial that needs an item it lacks.
  - The solution solving once, and its gifts.
  - A wrong order solving nothing.
  - A full inventory sending the gift to the box.
  - A block's surface kept and built.
- **Checked by screenshot:** the dials' pedestals in the gallery and the boiler room.
- **Never played:** turning the dials in the house needs input. The rules are tested; the reach, the messages and the clunk are not.
- **The dials are fins on pedestals that turn about the upright:** the gallery shows no faces, and the clock no face. The messages say what each shows, until the art pass (28.2) puts portraits, a clock and valve wheels on the same tags.
- **No sequences yet:** the puzzles' sequence tag is there, for the slice to give them camera moves and sounds.
- **The sound was not listened to:** the materials go to Steam Audio as its other surfaces do (ADR-0065). The house's path bake was redone for the new blocks.
- **Reverb per room is not done:** a sound still takes the listener's room's reverb. That is the plan's step 26.5 (ADR-0154), which moves Phase 27's ADR numbers on by one.
