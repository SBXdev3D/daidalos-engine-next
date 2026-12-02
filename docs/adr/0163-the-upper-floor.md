# ADR-0163: The upper floor

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

Manor step 29.2 (`docs/proposals/manor.md`). After the east wing (ADR-0162), the rooms over the west wing were the last of the house above ground to be done. The upper corridor, the master bedroom, the bathroom and the linen room had the plain shells of ADR-0175, blocks for furniture, and lamps with no fixture. The nursery and the attic had no shell at all. None of them had a window, though the bedroom and the bathroom stand behind the front's upper windows.

The owner wants every room at the hall's finish: dense, old, used and abandoned, dark, with candlelight as pools.

## Decision

**Each room gets a shell of its own** from the plan and its style (`manor_plan.py`, `kit2/`):

- **the upper corridor:** green damask over oak panels, a ribbed ceiling, a window at its west end;
- **the master bedroom:** rose damask in gilt frames over oak, a coffered ceiling, a chimneypiece on its west wall, two windows onto the court;
- **the bathroom:** a tiled floor, tiles to 1.5 m on its walls, a window onto the court;
- **the nursery:** blue damask over cream panels, two windows to the west, the attic's stairs along its east wall;
- **the linen room:** boards to 1.1 m, joists overhead, a high window;
- **the attic:** the underside of a roof. Its low walls are 1.5 m high, and the rafters rise from them over 1.7 m to a level ceiling 2.6 m up. There is a rafter every 0.62 m, a tie across at every fourth, a purlin under each slope, brick gables, and an arched window in the south gable.

**A floor can have a hole.** The attic's floor is open over the nursery's stairs. The kit cuts the hole out of the floor and out of the ceiling of the room below, and lines it through the floor's thickness. A balustrade can have a newel at one end only, for the two that meet at the well's corner.

**The front's upper windows over the west wing are real ones.** The bedroom's two and the bathroom's are where the front's blind windows were, and the front's model keeps blind windows only east of the hall. Their candlelight shows from the court. The moon comes in through the south and the west windows and lies on the floors.

**Furniture the props did not have is made by script** (`kit2/upstairs.py`, 36 models under `assets/Manor/Props/Made`): a bed under a tester on four posts, a wardrobe shut and the same one open, a dressing table, a folding screen, a dressing glass whole and broken, trunks and a chest, a bath with what was left standing in it, a washstand, a water closet, a towel rail, a cot, a child's bed, a rocking horse, blocks, a doll, a doll's house, a top, a music box, a pram, shelves of linen, an ironing table, a clothes horse, a writing table and a typewriter, a dressmaker's dummy, furniture under dust sheets, a bird's cage and a board of keys.

**The rooms are dressed** by `dress_upper.py`, after the east wing's dressing and before the wear: 154 props, 22 decals, 20 emitters of particles and 4 sounds. Each of the six ceiling lamps moves to a fixture, and 11 more lights are added.

- Each room says what happened in it: a trunk half packed by the bed, blood from the bed to the bathroom's door and on to the bath, a doll dropped at the nursery's door, a candle left among a child's blocks.
- A music box plays in the nursery and runs down, and a tap drips into the bath (`make_manor_sounds.py`: both are synthesized, the tune is our own).
- The wear of ADR-0176 is laid in five of the rooms. The linen room has little of it, and the attic none: it has no plaster, and its cobwebs hang under its ties.
- Who walks each room is who lived in it: the butler in the corridor, a guest in the bedroom, the nurse at the cot, a maid in the attic.

**What the player picks up lies on the furniture:** rounds on the trunk at the bed's foot, on the table by the bath and on the nurse's night table, the pouch on the drawers under the stairs, the first aid kit by the linen room's door, the old box on a trunk under the attic's window, where the moon lies. The family's photograph stands on the bedroom's mantel.

**The linen room is a save room.** Its typewriter stands on a writing table along one wall and its item box is a chest along the other. The grey box's two blocks are still what the game finds, and are not drawn.

**The bedroom's wardrobe opens.** A maid is asleep in it (ADR-0162's `wakes`). A trigger at the bath's end of the bathroom plays a sequence: two blows on wood, the shut wardrobe hidden and the open one shown, the maid woken before it. Zombies do not open doors, so she waits in the bedroom, between the player and the way out.

**Nobody walks under the attic's eaves.** A static box 0.7 m deep runs along each low wall, and what the house put away stands in it: trunks, crates, cases, barrels, pictures, furniture under sheets.

**A tour** (`upper_tour.sequence.json`, `make_upper_tour.py`), 132 seconds: from the gallery along the corridor, through the bedroom to the bath; a cut to the nursery, up its stairs and along the attic; a cut into the linen room.

## Consequences

- **Seen:** captures of every room from 54 stations, and the tour, recorded on Ultra at 1080p as `build/recordings/upper_floor_tour.mp4`. The wardrobe's sequence was recorded from a fixed camera: it opens, and the maid stands before it and walks off.
- **Tested:**
  - the level's audit passes (823 checks). It now knows a washstand's, a dressing table's and a child's bed's tops, which are lower than their models' boxes, and the attic's ties, which a lantern hangs from;
  - `BlocksTest.TheManorsTriggersNameWhatIsThere` (new): every entity that a trigger's sequence names is in the level. A renamed wardrobe would otherwise stay shut and say nothing;
  - `BlocksTest.WhatSleepsInTheManorHasSomethingToWakeIt` and `BlocksTest.TheManorsLevelsFindEveryFile` pass with the new rooms.
- **Not tested:** the floor was not played with keys. The trigger was only entered by starting inside it, where nothing of the bedroom shows. Loading a save made after the wardrobe opened was not tried.
- **Size:** the made furniture is 3.5 MB, the six shells 4.1 MB, the two sounds 1.8 MB. The level has 2,245 entities, 262 decals and 107 lights.
- **Found on the way:** `make_kit2.py` took Blender's script for done when it had failed, if an older results file was still there. It removes that file before each run.
- **GPU time** (RTX 3090), logged over a hundred frames from the level's 600th, at native 1080p with dynamic resolution off:

  | Place | High | Ultra |
  |---|---|---|
  | Master bedroom, from its door | 13.1 ms | 16.5 ms |
  | Nursery, from its door | 11.9 ms | 14.5 ms |
  | Attic, from the stairs' head | 10.0 ms | 13.4 ms |

  High holds 60 frames a second in the three. Ultra holds it only just in the bedroom.
- **Light:**
  - the attic's two lanterns are 3.5 cd and 2.4 cd. At 1.1 cd its boards, rafters and brick showed nothing beyond the stairs' head;
  - the bedroom's oil lamp is 2 cd. At 1 cd the bed across the room was not seen;
  - the linen room's lamp is 3 cd: a save room is the one room that is not dark;
  - the nursery had one lantern at first and was black. It has a sconce by its door, an oil lamp under the stairs and the candle on the table as well.
- **Known limits:**
  - the wardrobe opens in one frame: its doors do not swing. Its open doors stop nobody;
  - the water in the bath is a flat dark sheet;
  - the bird's cages have wires too thin to show in the dark: they read as stands;
  - the attic's roof has no outside. The house's roofs are the front's model, which does not know of the attic's window;
  - the corner by the bathroom's closet and the nursery's stove are dark;
  - the maid of the wardrobe and the maid of the attic are the same model;
  - the tour's camera passes through who stands in its way.
