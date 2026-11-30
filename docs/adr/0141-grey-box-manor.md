# ADR-0141: The grey-box manor

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 24.2 of the manor (`docs/proposals/manor.md`), moved up from 26.1 on 2026-11-30. The whole house is built from the editor's blocks before any third-person code exists. That way the scale, the route and the keys are checked while they are cheap to change, and the camera of 24.5 is tuned in the house's real corridors and doorways.

The house is walked with the factory's first-person rules (ADR-0140). Three things they lacked:

- **Doors made of blocks.** The factory's doors are glTF nodes named `door;id=…`. A block's node is named `level`, so a block was always a wall.
- **Keys with names.** The factory had one red card for every locked door.
- **Doors that slide.** Factory doors rise 2.3 m into the ceiling. In a house of two floors, that comes up through the floor of the room above.

Sound paths (ADR-0066) were baked at every load: 0.3 s for the factory. The house has 757 probes, which take 1.4 s.

## Decision

- **`daidalos-engine-next-scripts/make_manor_greybox.py`** writes `assets/Manor/Manor.level.json` and `Sequences/escape.sequence.json`. The script is the source; changes belong there, not in the editor.
  - **30 rooms on four levels:**
    - the front court, and the entrance hall, two storeys high with a grand staircase up to a landing;
    - the west wing: dining room, servants' corridor, kitchen, pantry, and the groundskeeper's office (save room);
    - the east wing: drawing room, east corridor, library on two levels, study, conservatory;
    - the garden and the kennels;
    - the upper floor: portrait gallery, corridor, master bedroom, bathroom, nursery, linen room (save room), and the attic up stairs through the nursery's ceiling;
    - two stairwells, and the cellars: corridor, wine cellar, boiler room, workshop (save room), chapel, tunnel, boathouse.
  - **Each room is blocks:** a floor and a ceiling, cut around stairwells, and four walls inside its box, with openings where its doors are.
  - **29 doors**, opened by hand, sliding into the wall.
  - **Four keys and a valve handle** lock the way: Raven (kitchen), Moth (study), Serpent (attic), the valve (kennels), and the boathouse key (chapel).
  - **The script checks the way through** each time it runs: from the court with no key, every room is reached and every key opens something. The order is Moth and Raven, then Serpent and the valve, then the boathouse key.
  - **Monsters:** 28 hazmat zombies stand in for 22 civilians, 5 dogs and the boss (600 health).
  - **Pickups:** the factory's health, ammunition, rifle and flashlight, on stands.
  - **Light:** one or two dim, warm lamps per room, and a faint moon outdoors.
  - **Visibility cells:** one per room inside its walls, and one per doorway overlapping both rooms, so a room is drawn only when it is seen through its doors (ADR-0089).
  - **The end:** a trigger on the boathouse's landing stage plays the escape, whose `exit` event ends the game.
  - The save rooms have only the typewriter's table for now (26.3).
- **Factory rules for the grey box:**
  - A level entity tagged `door`, such as a block, is a door made of its model's geometry. Its collision box and acoustic mesh are made as for glTF doors.
  - A door's `key` tag locks it until the player carries that key. A pickup `kind: key` with a `key` tag gives it. The messages are the text keys `message.key.<name>` and `message.locked.<name>`, the manor's in `assets/Manor/Text`.
  - Keys are saved with the game.
  - A door's `slide` tag makes it slide that far along its own -X into the wall, instead of rising.
- **Sound paths are kept:** `SoundWorld::StartPathing(spacing, cache)` reads the bake from the cache file when it was made from the same geometry and spacing, and writes it after baking otherwise.
  - The file holds a header and Steam Audio's serialized probe batch. The header has a tag that changes with the bake's settings, an FNV-1a hash of every acoustic mesh's corners and triangles (doors where they stand) taken when pathing starts, and the spacing.
  - A loaded batch must be committed before use: without it, Steam Audio's probe tree is null and the worker crashes.
  - The manor keeps `<level>.paths` beside its levels (the editor's `.play` copy shares it). The factory still bakes every time.
  - Measured: the house's 757 probes take 1.4 s to bake, 0.01 s to read. The file is 1.4 MB, committed so that a release doesn't bake.
- **Tests:**
  - `AudioTest.AKeptBakeIsReadBackForTheSameGeometryAndRemadeForOther`: a second world with the same walls reads the file without rewriting it, and the sound still comes around the wall; a longer wall bakes again.
  - `manor.smoke.house`: the house plays 150 frames with validation on.
  - The script's way-through check.

## Consequences

- The house can be walked from the gate to the boathouse now. It is the place where 24.5's camera and the monsters of Phase 25 are tried.
- The room plan is in one script. Moving a room means changing its box and its doors there, and the way-through check catches a room left unreachable.
- Doors are by hand everywhere, as in the genre. The factory's doors are unchanged: they open as they did, and rise.
- A level edited in the editor is baked again on its first play, and its `.paths` file changes with it.
- The cells' doorway boxes make portals only where doors are. A future opening without a door needs its own cell.

## Alternatives considered

- **Laying out the house by hand in the editor:** 342 blocks placed by mouse, with no check of the way through and no way to move a wing. The script keeps the plan editable while it is still a plan.
- **A tool that builds rooms from a 2D plan image:** more general, but the house is one plan; boxes in a script say the same thing in fewer lines.
- **Rising doors with taller ceilings:** the upper floor would have to start 2.5 m above every ground-floor ceiling.
- **Baking the paths offline in a tool:** a second program to run after every change. The game does it on its first run, and the hash notices any change.
