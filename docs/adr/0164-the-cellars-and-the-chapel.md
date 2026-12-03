# ADR-0164: The cellars and the chapel

- **Status:** Accepted
- **Date:** 2026-12-03

## Context

Manor step 29.3 (`docs/proposals/manor.md`). After the upper floor (ADR-0163), what lies under the house was the last of it to be done: the cellar corridor, the wine cellar, the boiler room, the workshop, the chapel, the tunnel and the boathouse. They had the plain shells of ADR-0175 (four walls, a floor and a flat ceiling each), blocks for furniture, lamps with no fixture, and three fins on pedestals for the boiler's valves. The boathouse had no water, and nothing beyond its wall.

The owner wants every room at the hall's finish: dense, old, used and abandoned, dark, with candlelight as pools.

## Decision

**Each room gets a shell of its own** from the plan and its style (`manor_plan.py`, `kit2/cellars.py`):

- **the cellar corridor:** stone walls under a brick barrel vault, a stone rib every 3 m that comes down each wall as a pilaster, two pipes along its crown that turn into the boiler room;
- **the wine cellar:** three brick vaults side by side, on two arcades of three arches over brick piers;
- **the boiler room:** whitewashed brick, a brick floor, eight shallow brick arches between iron beams, pipes down its west wall;
- **the workshop:** whitewashed brick under joists and boards;
- **the chapel:** stone walls 6 m high, flagstones, and pointed vaults in three aisles of four bays on six stone columns, with a rib along each groin and each side of a bay and a boss where the groins meet. It has three windows high in each side wall and one over its door;
- **the tunnel:** a brick vault 2.6 m high over an earth floor, shored with a frame of timber every 2.45 m;
- **the boathouse:** a stage of old planks (a quay and a jetty) over two basins of water, stone to 1.1 m and boards above, and an open roof of three trusses, rafters, boards and slates. The roof has fallen in in two places. Two arched gates in its north wall are open on the lake.

**The kit learns what a cellar is built of.** A room's ceiling can be a barrel `vault` (ribs at given places, aisles on arcades or beams), a `groin` vault or a `trussed` roof. A style can ask for a tunnel's `timbering`, for runs of `pipes` with flanges and brackets, and for `basins` under a floor's holes. A window can be a bare `stone` one (glazed, with no sash) or a `gate` (open).

**Four texture sets are added** from Poly Haven (CC0, `fetch_kit_materials.py`): red brick for the vaults and piers, whitewashed brick, a worn brick floor and old planks. The kit's own "bricks" are sandstone blocks. The scripts that fetch assets now name themselves `asset-fetcher` to the sites they ask, not after the project.

**The lake is one model** (`Kit/Exterior/lake.gltf`): a dark sheet of water from the boathouse's gates out to 150 m, level with the basins, and a line of firs as a silhouette on its far shore.

**Furniture the props did not have is made by script** (`kit2/downstairs.py`, 37 models under `assets/Manor/Props/Made`): a boiler set in brick with two furnace fronts, a dome and a flue; a valve on its pipe, a pressure gauge and its needle; a heap of coal and a shovel; a workbench with its vice and tools, a board of tools, an anvil; shelves of stores, a cask on its chocks, racks of bottles, sacks, a pile of boards; an altar, a cross, pews standing and thrown down, a font, chest tombs shut and open, coffins shut and open, a ring of candles on three chains; rubble; a rowing boat, the same one turned over on trestles, posts and rope for the stage's edges, a coil of rope, an anchor, a rack of oars.

**The rooms are dressed** by `dress_cellars.py`, after the upper floor's dressing and before the wear: 168 props, 42 decals, 33 emitters of particles, 14 sounds, three volumes of mist and five wet floors. Each of the ten ceiling lamps moves to a fixture, and 13 more lights are added.

- The light is lanterns: on brackets, on chains, left on barrels and on the floor. The boiler's fire burns in the furnace whose door hangs open. The chapel has two rings of candles under its vaults, five alight on each, and four of the six on its altar. The moon comes in by the chapel's windows and through the boathouse's roof, onto the jetty's end.
- Each room says what happened in it: a crate dropped among broken bottles in the wine cellar, and a trail from there along the corridor to the furnace's mouth, where bones lie; a bed, a case and a pot in the workshop, and boards by its door that were never nailed up; pews pushed out of the chapel's nave, a tomb whose slab was thrown off from inside, and blood from it to the middle of the floor; a boat with a lantern still alight on its stern seat.
- Water drips in the corridor, the chapel and the tunnel, and stands under each drip. Steam leaks over the boiler room's door. Rain falls on the lake and through the boathouse's roof. Moths fly round the boathouse's lantern, flies over the chapel's blood.
- The wear of ADR-0176 is not laid here: it is made for plaster, paper and level ceilings. The cellars' damp, mould, grime and cobwebs are placed by the room.
- Who walks each room is who would be there: the cook and a maid in the corridor, the butler among his bottles and a guest who followed him, the groundskeeper at the boiler.

**The valves are valves.** Each of the three is on a pipe down the boiler room's west wall, with a pressure gauge over it. The gauge's needle is the puzzle's dial: it turns about its own axis by a quarter for each of shut, low, half and high. A valve has no handle until the player brings the one from the kennels. The sheet that gives the pressures lies on the workshop's bench. It reads from left to right, so the valves are numbered from the south, as who faces their wall sees them. An oil lamp stands on a crate between two of them, to read the gauges by.

**Setting them plays a sequence** (`valves.sequence.json`): the pipes knock twice, the camera shakes, steam blows from the header over the valves and out of the middle valve into the room, and the chapel's door is heard to unlock across the room. A puzzle's `sequence` tag was there since ADR-0153 and had never been used. It is a path under the assets' root (`Manor/Sequences/...`), unlike a trigger's, which is beside its level.

**What the player picks up lies on what is there:** rounds on a barrel under the corridor's first lantern, on a crate in the wine cellar and on one by the valves; the first aid kit on a crate by the workshop's door and the rifle's rounds on its bench; more of them on the shut tomb's slab; the boathouse's key on the altar, between its candles. The cellars' map is pinned to the corridor's wall.

**The workshop is a save room.** Its typewriter stands on a writing table along the west wall under the room's lamp, and its item box is a chest along the east one. The grey box's two blocks are still what the game finds, and are not drawn.

**What stands in the way is solid:** the wine cellar's piers, the tunnel's timbers (1.2 m is left between them, and nothing is put there), a rail along every edge of the boathouse's stage, and a bed under each basin for what falls in. The nave between the chapel's columns is left clear for step 29.4.

**A tour** (`cellar_tour.sequence.json`, `make_cellar_tour.py`), 168 seconds: from the stairs' door along the corridor and round the wine cellar; cuts to the boiler room, to the workshop and into the chapel (its two doors are locked); then the length of the tunnel, through its door and out along the jetty to the lake.

## Consequences

- **Seen:** captures of every room from 70 stations, at the game's exposure and two to three stops over it (the cellars are dark enough to hide a fault), and the tour, recorded on Ultra at 1080p as `build/recordings/cellar_tour.mp4`. The valves' sequence was recorded from a fixed camera, two stops over the game's exposure. The first recording showed almost nothing: 60 puffs from the header, 2.3 m up where no light reaches. The header now gives 160, and a second jet blows out of the middle valve, by the lamp. Steam covers the valves within a second of the first knock, fills the view for about a second more, and has thinned to a haze by the third. Close to the camera, the thinning steam shows its sprites as a grain.
- **Tested:**
  - the level's audit passes (995 checks). It takes what hangs on a pipe, a wall or a vault, and what floats, as it takes a picture frame;
  - `BlocksTest.TheManorsTriggersNameWhatIsThere` now reads a solved puzzle's sequence too, from where the game will look for it, and checks that every clip and effect a sequence names is a file. It would have caught the valves' sequence, first written with a trigger's kind of path, which the game would not have found;
  - `BlocksTest.TheManorsLevelsFindEveryFile` and `BlocksTest.WhatSleepsInTheManorHasSomethingToWakeIt` pass with the new rooms.
- **Not tested:** the cellars were not played with keys. Nobody turned a valve in the game: the needles' turning, the handle's being asked for and the door's unlocking are ADR-0153's code, which its own tests cover, but not on these models.
- **Size:** the four texture sets are 48 MB, the made furniture 3.2 MB, the seven shells 2.6 MB (the chapel's is 24,068 triangles, the others 1,532 to 7,810). The level has 2,582 entities, 304 decals and 120 lights.
- **Found on the way:** `kit2/furniture.py`'s `torus` turned its section the wrong way round, so every ring the kit had made was inside out and dark whatever lit it. The coil of rope showed it. It is fixed, and the eleven older models with a ring in them are rebuilt (a globe, a chain, hooks, a washstand, a pram, trunks, a chest, a bird's cage, a board of keys). And the valves were numbered from the north, so the sheet's "left to right" gave the pressures in the wrong order to who stood before them: the recording of their sequence showed it.
- **GPU time** (RTX 3090), logged over a hundred frames from the level's 600th, at native 1080p with dynamic resolution off:

  | Place | High | Ultra |
  |---|---|---|
  | Chapel, from its door | 12.7 ms | 13.1 ms |
  | Boiler room, from its door | 11.1 ms | 15.7 ms |
  | Workshop, from its door | 10.1 ms | 12.3 ms |
  | Wine cellar, from its door | 9.5 ms | 11.8 ms |
  | Boathouse, from its door | 9.3 ms | 12.4 ms |
  | Corridor, from the stairs' door | 9.1 ms | 12.3 ms |

  Both hold 60 frames a second in the six. Ultra has 1 ms to spare in the boiler room, with its fire, its embers and its steam. The chapel, the boathouse and the corridor were timed before the last lights were moved in the other three rooms, which were timed after.

- **Light:**
  - the corridor's two lanterns are 2.4 cd, 12 m apart, with 1 cd on a barrel at its west end: between them it is black, and the flashlight is needed;
  - the chapel's rings were 4 cd each at first. With mist on the floor the whole room glowed orange. They are 2.6 cd, and the mist half as thick;
  - the workshop's lamp on the table was 4.5 cd, alone. The tour showed the bench, the bed and the chest as shapes. It is 3 cd, and a lantern of 8 cd hangs on a chain under the middle beam: a save room is the one room that is not dark;
  - the wine cellar's side vaults had no light of their own and showed nothing, and still nothing with a lantern of 1.1 cd at one end of each. Each has one of 3 cd on a barrel, before the racks and before the casks;
  - the boathouse's quay had one lantern on a chain, and its corners showed nothing. A lantern on a bracket is added either side of the tunnel's door.
- **Known limits:**
  - the water is a flat dark sheet: rain makes no rings on it, and the boat does not move;
  - the lake's far shore is a card. The boathouse and the chapel have no outside: nothing stands over them in the garden's ground;
  - a valve's handle is never seen on it: only the needle turns;
  - the cellars' map is pinned where no lantern reaches: it is found by its glint;
  - the rings of candles do not swing, and the rope of the rails does not give;
  - the wine cellar's racks and casks are read only near their lanterns: the ends of the side vaults need the flashlight;
  - the valves' steam is not lit from inside: away from the lamp it is not seen;
  - the tour's camera passes through who stands in its way;
  - the chapel still holds the stand-in of step 29.4's boss.
