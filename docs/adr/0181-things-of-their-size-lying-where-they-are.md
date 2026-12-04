# ADR-0181: Things of their real size, lying on what is under them

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0055 (the editor's picker is the engine's), ADR-0103 (what a script did for the factory's items, the game does for any level's), ADR-0150 (the items' models), ADR-0162 and ADR-0167 (where the manor's things lie)

## Context

The project's owner, after playing the manor (4 December 2026): "Make the consumable items realistic in sizes and in behavior (not floating on the air)", and "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What the manor had:

- **Stand-ins.** Its things were the factory's models: a steel ammunition can 26 cm long for twelve pistol rounds, a medical box 52 cm wide, and the old demo's props for the rest: a box 44 cm long for ten rifle rounds, a key card at 0.4 of its size for a key, a sign 1.2 m wide for a map, a body armour for a hip pouch.
- **In the air.** The old demo's props float 35 cm over their origin, as its pickups did. The grey box gave each thing a height by hand, and ten of them a stand of their own in the middle of a room. With the laying of this record switched on and nothing else changed, 38 of the 39 things of a game on the normal difficulty moved: most by a centimeter, a key by 19 cm, a box of rifle rounds by 40 cm, two maps by 48 cm.

The factory's items had the same fault once. ADR-0103 cured it with a script (`place_items.py`), run once on the factory's level file: a ray down through the level's triangles, and the item lowered until its lowest vertex touched. A level made in the editor, or by another script, got nothing from it.

## Decision

### The picker is the engine's

The editor found what a click hits with rays against the triangles that models keep on the CPU (ADR-0055, `MeshPicker`). It moves to the scene library (`daidalos/scene/MeshPicker.hpp`) unchanged, and the editor uses it from there. It gains one question, `DropOnto`: how far down an entity must go for its lowest point to lie on what is drawn under the middle of it.

### A level's things are laid when it is built

The rules both games share lay every pickup on what is drawn under it (`RestPickups`, in `BuildLevel`):

- a ray down the middle of the thing's own box, from 15 cm over its lowest point, so that a thing a little sunk into a table comes back up;
- for a meter and a half. With nothing under it there, the thing stays where the level put it, and the log says where;
- through the thing's own meshes, and through the other pickups: which of two would be laid first is not the level's to say;
- not for a thing whose level says `"rests": "false"`: a map pinned to a wall, a key that is nowhere until the one who carries it dies.

It is what is drawn that a thing lies on, not what collides. A prop's body is a box around it (ADR-0169): a chair's is as high as its back, a barrel's as high as its rim.

### The things, of their size

`assets/Items/` holds what both games take and carry. `make_items.py`, in the scripts' repository, makes the models: each of its real size, lying on its lowest point, its origin under its middle.

| Model | What | Size as it lies |
|---|---|---|
| `handgun_rounds` | a carton of 9 mm cartridges | 100 × 33 × 60 mm |
| `rifle_rounds` | a carton of 7.62 mm cartridges | 80 × 32 × 76 mm |
| `first_aid` | an enamelled first-aid tin | 170 × 55 × 110 mm |
| `ink_ribbon` | a typewriter ribbon's tin | 65 mm across, 20 mm high |
| `key` | an old iron door key | 85 mm long |
| `valve_handle` | a cast-iron hand wheel | 140 mm across |
| `map` | a plan folded in four | 210 × 150 mm |
| `pouch` | a leather belt pouch | 150 × 55 × 130 mm |
| `crest` | a cast plaque, shield-shaped | 95 × 80 mm |

The items' table (`Inventory.cpp`) names these models, so what is shown when an item is looked at is what lay in the level. A key may have a model of its own there (`key.valve`: the handle of the boiler's valve is a key that is not a key).

### The manor's things

`make_manor_greybox.py` places these models, and no thing has a stand of its own: each of the ten that had one lies on a piece of the house's furniture.

| Thing | Where |
|---|---|
| The flashlight, and a carton of rounds | two crates left inside the gate |
| The hall's rounds | the table by the front door |
| The ground floor's map | the hall's console, between its candles |
| The raven key | the kitchen's work table, by the cook's note |
| The office's first aid | the typewriter's table |
| The dining room's first aid | the commode, beside its candles |
| The pantry's rounds, and its pouch | the heads of its two barrels |
| The gallery's rifle rounds | a table by its east wall, under the sconce |
| The upper floor's map | pinned to the gallery's east wall, as the cellars' is to the corridor's |

A thing is turned as a hand put it down: by the plan where it says, and by up to 30 degrees either way, drawn from its name, where it does not.

## Consequences

- The factory's level is not changed. Its items were laid by ADR-0103's script on the same triangles: the game moves them by 13 mm at most. One gas mask has nothing drawn under its middle and stays where it was.
- A level made in the editor gets its things laid without a script: a pickup dropped anywhere over a table lies on it.
- The things are small, as they are. In the dark they are found by the glint in the flashlight's beam (ADR-0103) and by the action button's prompt when looked at (ADR-0180).
- A thing is laid once, when its level is built. It is not a body: a crate pushed from under a carton leaves it in the air. The builders lay nothing on what can be pushed.
- A thing lies as its level turned it: on a slope it is not tilted to the slope.
- The models were not downloaded: of Poly Haven's 522 models (4 December 2026), none is a key, a carton of cartridges, a pouch or a folded map, and its medical box and ammunition can are the two that were too big.
- `assets/Items/` is installed with the factory's assets, and the package's check asks for it.

## Alternatives considered

- **Things as bodies, falling to rest.** It is the most a thing can behave like one. A key is what a level cannot lose: a blast, or a door, that sends it under a wardrobe ends the game there. And bodies of a few centimeters and a few grams are what the solver holds worst.
- **A ray against what collides.** One call that exists. A prop's body is its box: a carton on a chair's seat would lie in the air at the height of its back.
- **Lowering the highest of several rays.** A thing half over a book would lie level on the book. A thing beside a pile would hang at the pile's height: the fault this record cures. The middle alone can sink a thing into the gap between two others; the plan does not put one there.
- **Laying the things in the level file, by a script, as ADR-0103 did.** It leaves the editor's levels, and every later change of a table's model, to be laid again by hand.
- **Keeping the stands.** A carton of cartridges on a wooden pedestal in the middle of a dining room is a game's item, not something left in a house.
