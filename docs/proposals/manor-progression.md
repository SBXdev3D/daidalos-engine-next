# Proposal: every room before the master

*2026-12-14. Draft for the owner. The house as built (Phase 29, ADR-0162 to ADR-0165) can be finished through the east wing, the garden and the cellars alone: the Raven key, the upper floor, the attic and the Serpent key are a second way into the cellars, never needed. The owner wants the player to have been through every room and every floor before the chapel opens.*

*Done, without the seal (ADR-0208, the roadmap's C1). The garden stairs' upper door is bolted too, from the garden: with the lower one alone, the east wing could be passed by.*

*Read from `Manor.level.json`, `Puzzles.cpp` and the English text. Nothing here has been played.*

## What is wrong now

1. **Half the house is optional.** The shortest route is: hall → drawing room → east corridor → library → study (clock, Moth key) → conservatory → garden → kennels (Valve handle) → garden stairs (Moth key again) → cellar corridor → workshop → boiler room (valves) → chapel → tunnel → boathouse. It never enters the west wing, the upper floor, the attic, the kitchen's cellar stairs or the wine cellar.
2. **The portraits contradict their hint.** The family photograph reads, left to right, *mother, father, daughter, son*, and the solution is `1 0 3 2` by dial index. But the dials stand on the gallery's west wall (x = −10.3) and the player faces west to see them, so +z is on the left: Portrait 1 (z = −15.4) is the **rightmost**. Following the photograph from left to right fails. The valves, also on a west wall, are numbered the other way (Valve 1 at z = −29.6 is the leftmost) and do match their gauge sheet.
3. **Hints can be skipped.** The clock (12 positions), the portraits (256 orders) and the valves (64 settings) can all be turned until they click, without ever finding the note, the photograph or the gauge sheet.
4. **The brass crest leads nowhere.** The attic's tin box reveals it (`Inventory.cpp`), and nothing takes it.

## Step 0: the survival systems out of the factory's library

*Done with 36.7 (`engine-systems.md`), as the roadmap's A1: ADR-0202 says how, and where it differs from what is planned here (`Carrier` is a base of `Player`, not a component; a builder reads the tags within the game's own loop).*

*Added at the owner's request: the next demos should find the doors, keys, pickups and puzzles in a shared layer, not in the factory.*

### Where things are

ADR-0140 split the code into `engine/` (triggers, sequences, physics, `SaveGame`), `apps/game` (the shell every game shares: menus, controls, photo mode, credits, the flashlight, the house's mind) and each game's rules. It said the manor's link to the factory's library, `sandbox_game`, would go once the manor had its own player (24.5). It did not: Phase 26 put the survival systems into `sandbox_game`, beside the factory, and `apps/manor/CMakeLists.txt` still says *"the manor's rules still build on the factory's doors, keys, pickups and monsters"*. Today `apps/sandbox/src` holds three kinds of code again:

| Kind | Files |
|---|---|
| **Any game with a house to explore** | `Inventory`, `InventoryScreen`, `Map`, `MapScreen`, `Puzzles`, `Files`, `FilesScreen`, `TypewriterScreen`, `Use`, and the part of `Factory.cpp` that reads the level's interactables: `Pickup`, `Door` (hinges, leaves, swing, keys, acoustics), `ItemBox`, `Searchable`, `LightSwitch`, `Ladder`, `Typewriter`, `UpdateDoors`, `UpdatePickups`, `UsePuzzle`, `FindUse`, `Search`, and their part of `SaveGame` and `LoadGame` |
| **A first-person shooter** | `Player`, movement and look (`MovePlayer`, `LookAround`, `SettleEyes`), `Combat`, `Breeds`, `AimAssist`, `Wounds`, `Balance` |
| **The factory only** | `Game.cpp` (`FactoryRules`), `Hud`, the tour, the showcase, alarms and circuits |

### The step

- **Move the first kind into `apps/game`**, under `game/world/` (namespace `game`): `Interactables.hpp/.cpp` for the level's doors, pickups, item boxes, searchables, switches, ladders and typewriters, split out of `Factory.cpp`; and the inventory, map, puzzles, files and their screens, as they are.
- **A seam for what the move touches in `Player`.** The interactables read and write the player's inventory, keys, files and messages. Those move into a `game::Carrier` component on the player's entity, which `sandbox::Player` keeps a reference to. Nothing else of `Player` moves.
- **The second kind stays in `sandbox_game` for now.** It is shaped by one game (the manor's first person sets hooks on the factory's `Player`, ADR-0177). It moves when a third game needs it, shaped by two users, as ADR-0140 said of combat. So the manor keeps linking `sandbox_game` after this step, but only for the player and combat.
- **The level's `game.kind` tags** (`door`, `key`, `pickup`, `puzzle`, `puzzle_dial`, `examine`, `map`, `typewriter`, `item_box`, `search`…) are read by `game::BuildInteractables`, called from each game's `BuildLevel`. The factory's own tags stay in `Factory.cpp`.
- **The tests move with the code:** `InventoryTests` and the puzzle, map and file tests go from `tests/unit/sandbox` to `tests/unit/game`.

### What must not change

- No behaviour changes: every test passes unchanged except for its location, both games' smoke runs pass, and the factory plays as before.
- **Saves:** the save file's format and keys stay as they are, so saves made before the move still load. Add a test that loads a save written by the current build.
- The level files do not change.

### Size

About 1,500 lines moved (the largest part out of `Factory.cpp`, which drops to about 2,300), 200 of new seam, no new behaviour. One step, one pull request, before the progression below, which then adds its new code to `apps/game`.

## The new chain

Every room is either on the way to something needed or holds something needed. Four new key items are added, and the hints become things the player must have read.

| Room | What makes it needed |
|---|---|
| Front court, entrance hall | The start |
| Dining room, servants' corridor | The way to the kitchen and the office |
| **Kitchen** | The **Raven key** (as now) |
| Pantry | The way to the office |
| **Groundskeeper's office** (save) | **Winding key** (new), on Baptiste's key board: the study clock has none |
| **Portrait gallery** | Portraits → **Serpent key** |
| Upper corridor | The way to the bedroom, nursery and linen room |
| **Master bedroom** | **Left half of the family photograph** (new file) |
| **Bathroom** | **Right half of the photograph** (new file), torn and dropped by the bath. The wardrobe maid still comes out when the player gets there |
| **Linen room** (save) | **Nursery key** (new), on Agnès's night table: she locked the children in (`lucie`, `nurse`) |
| **Nursery** | Locked from the corridor, opened with the Nursery key. The way to the attic |
| **Attic** | The tin box, turned over → the brass crest, **and** a small iron key taped beside it: the **Wine cellar key** (new) |
| Drawing room, east corridor | The way to the east wing |
| **Library** | **The clock note**, which must have been read. The rifle (as now) |
| **Study** | The clock → **Moth key**. Turns only with the Winding key carried *and* the note read |
| Conservatory | The way to the garden (Moth key, as now). The window dog |
| Garden | The way to the kennels and the garden stairs |
| **Garden stairs** | **Kennel key** (new), on a hook by the bolted door below |
| **Kennels** | Locked, opened with the Kennel key. The **Valve handle** (as now) |
| Cellar stairs | **The only way down:** the kitchen door, opened with the Serpent key. The garden stairs' lower door is bolted from the cellar side (see below) |
| Cellar corridor | The way to the rest of the cellars |
| **Cellar workshop** (save) | **The gauge sheet**, which must have been read |
| **Wine cellar** | Locked, opened with the Wine cellar key. On the doctor's black-wax rack (`cellar_book`) lies the founder's **seal** (new), taken from his tomb with the amber: the chapel's third lock |
| **Boiler room** | The valves: they turn only with the Valve handle carried *and* the gauge sheet read |
| **Chapel** | Door needs **the valves set, the crest and the seal**. The master, the Boathouse key |
| Tunnel, boathouse | The end |

*The owner may prefer fewer keys:* the seal can be dropped, leaving the chapel door on the valves and the crest; the wine cellar then needs something else to hold (the gauge sheet, moved from the workshop, which leaves the workshop as a save room that is passed but not needed). See "Choices for the owner".

### The order a player will take

```mermaid
flowchart TB
    H["Entrance hall"] --> W["West wing<br/>kitchen: Raven key<br/>office: Winding key"]
    W -->|"Raven key"| U["Upper floor<br/>bedroom + bathroom: the photograph<br/>linen room: Nursery key"]
    U -->|"Nursery key"| A["Nursery → attic<br/>tin box: crest + Wine cellar key"]
    U -->|"photograph read"| P["Gallery portraits<br/>Serpent key"]
    H --> E["East wing<br/>library: clock note<br/>study: clock → Moth key"]
    W -.->|"Winding key"| E
    E -->|"Moth key"| G["Garden<br/>garden stairs: Kennel key<br/>kennels: Valve handle"]
    P -->|"Serpent key"| C["Kitchen → cellar stairs → cellars<br/>workshop: gauge sheet<br/>wine cellar: seal"]
    A -.->|"Wine cellar key"| C
    G -.->|"Valve handle"| C
    C -->|"valves + crest + seal"| X["Chapel: the master<br/>→ tunnel → boathouse"]
```

The west wing comes first in practice (the Winding key gates the east wing's clock). The upper floor and the east wing can be done in either order. All of them meet before the chapel.

## Fixes

*All of this code goes into `apps/game`, after step 0.*

1. **Portraits.** Either renumber the dials so Portrait 1 is the leftmost seen from the gallery (swap the z of Portrait 1 and 4, and of 2 and 3), or keep the dials and change the solution to `2 3 0 1`. Renumbering is better: the index then reads left to right, as the valves do. Add a test that, for every puzzle, the dials' indices run left to right from the side the player stands.
2. **The photograph in two halves.** Two new files, `photo_left` and `photo_right`, in English and French. Each half names two people: *the mother, the father* / *the daughter, the son*. `message.hint.portraits` goes; the examine entity in the bedroom becomes a file.
3. **Hints that must be read.** A dial's `needs` takes a list, separated by spaces, and an entry `file:<id>` is met when that file is in the player's read files (`Player::files`, ADR-0166). Without them, the dial says what is missing, as `message.needs.key.valve` does:
   - clock: `needs "key.winding file:clock_note"`, said: "The clock has no key." / "Nine, ten, twelve? Nothing tells you where to set it.";
   - portraits: `needs "file:photo_left file:photo_right"`, said: "You don't know the order. A photograph would tell you.";
   - valves: `needs "key.valve file:gauge_sheet"`, said: "Turned blind, the boiler could burst. There must be a sheet of settings."
   
   The clock note and the gauge sheet become files (`clock_note`, `gauge_sheet`) so they are kept and can be read again.
4. **A door with several locks.** A door's `key` takes a list, separated by spaces, all needed. The chapel's door becomes `key "valves crest seal"`. Each missing one is said, the first first. The crest and the seal are taken by the door and discarded, as the keys are.
5. **A bolted door.** A door gains `bolted_from`: a point on one side. From that side the interact key draws the bolt, once, and the door is then a plain door. From the other side it says "Bolted from the other side." The garden stairs' lower door (`id 16`) is bolted from the cellar corridor; it loses its Moth key. Once the player is in the cellars, it is a shortcut back to the garden.
6. **New items:** `key.winding`, `key.nursery`, `key.kennel`, `key.wine_cellar`, `seal`, each with a name, an "about", a "took" and a "discarded" line in both languages, and a model: small iron keys from one script, the seal a wax-and-brass disc. The tin box's reveal gives the crest and the wine cellar key together; `Reveal` gains a second `becomes`, or the key lies under the box.
7. **New locks:** Nursery door (`id 28`) `key "nursery"`; Kennels door (`id 14`) `key "kennel"`; Wine cellar door (`id 18`) `key "wine_cellar"`. Their locked lines name what the lock looks like, as the others do.

## Balance

What each room holds stays one table (ADR-0167), but the route is longer and goes back on itself (the garden to the kitchen, through the house, about 90 m): plan on 10 to 15 more minutes, which brings a playthrough to the 30–45 minutes of the first proposal.

- **The model's playthroughs** (`BalanceTests`, the 13 counted from the level file) must follow the new chain. A player who lands 7 shots in 10 ran out in the kitchen before 30.2; the kitchen now comes earlier for everyone, so check it again first.
- **Backtracking** through rooms already cleared is quiet. Two of the dead lying in the west wing could get up only once the Serpent key is taken, so the walk back to the kitchen has one fight in it.
- **The rifle** stays in the library: whichever wing comes first, it is in hand before the cellars.

## Tests

- **Every room is needed:** a test that walks the chain from the level file, removes each room in turn, and checks that the chapel can no longer be opened without it. This is what keeps the owner's rule true as the house changes.
- The new `needs` and multi-key doors, on their own, in `ControlsTests` or a new `ProgressionTests`.
- The bolt from both sides.
- Saves keep read files, drawn bolts and the new items (the save format gains them; an old save loads with none).
- `StoryTests`: the files' count goes from eleven to fifteen (four new: two photograph halves, the clock note, the gauge sheet).

## Choices for the owner

1. **The seal, or not.** With it, the wine cellar is needed and the chapel takes three locks. Without it, the gauge sheet moves to the wine cellar and the workshop is a save room passed on the way.
2. **The bolted garden stairs.** The other way round also works: enter by the garden stairs with the Serpent key, and bolt the kitchen's cellar door from below. The kitchen way keeps the walk back through the house; the garden way is shorter and leaves the cellar stairs as a shortcut found from below.
3. **Strict or soft.** Must every room also have been *entered*, beyond what the chain forces? The map knows which rooms were seen (ADR-0151). The chapel door could also refuse while a room on the map is still unseen, which is gamey and not in the genre. This draft does not do it.

## The owner's answers (2026-12-18)

1. **The seal:** no.
2. **The bolted stairs:** the kitchen way.
3. **Strict or soft:** soft.

## Size

Two steps, two stacked pull requests:

1. **Step 0, the shared layer:** about 1,500 lines moved and 200 new, no change in behaviour.
2. **The progression:** about 400 lines of C++ in `apps/game` (lists in `needs` and `key`, the bolt, the reveal of two items, saves), 300 of tests, the level's edits, eight new strings per language plus four files, five small models.
