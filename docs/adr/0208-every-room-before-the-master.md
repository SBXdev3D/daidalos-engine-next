# ADR-0208: Every room before the master

- **Status:** Accepted
- **Date:** 2026-12-24
- Step C1 of the roadmap: `docs/proposals/manor-progression.md`, with the owner's answers (no seal; the cellars by the kitchen; only the chain forces rooms). Extends ADR-0141, ADR-0150 and ADR-0153.

## Context

Half of the house was optional: the east wing, the garden and the cellars were enough to finish. The three puzzles could be turned until they clicked, their hints never found. The portraits were numbered from the right while their photograph read from the left. The brass crest was for nothing.

## Decision

**Three rules, in `apps/game`, for any level:**

- **A door may have several locks:** `key` is a list. All are needed; the first that is missing is said. A lock is a key's name, an item's id, or a name that a puzzle opens. What opened one is used up.
- **A door may be bolted:** `bolted_from` is a point on the side its bolt is on. From there the action button draws it, once. From the other side: "Bolted from the other side."
- **A dial may need several things:** `needs` is a list too, and `file:<name>` in it is a file that was read. A hint must be found, not guessed around.

An item may hide two others (the second goes to the item box without room), and one that the way on needs can no longer be thrown away.

**The house's chain:**

| Where | What it gives | For |
|---|---|---|
| Kitchen | Raven key | The upper floor |
| Groundskeeper's office | Winding key, on the key board | The study's clock, with the library's note |
| Master bedroom, bathroom | The two halves of the photograph | The portraits, which give the Serpent key |
| Linen room | Nursery key | The nursery, and the attic above it |
| Attic | The tin box: the crest and the Wine cellar key | The chapel; the wine cellar |
| Study | Moth key | The garden |
| Garden stairs | Kennel key, by the bolted door | The kennels: the valve handle |
| Wine cellar | The gauge sheet | The boiler's valves |
| Boiler room | The valves | The chapel, with the crest |

- **Both doors of the garden stairs are bolted:** the lower from the cellars, the upper from the garden. The proposal bolted only the lower one. The new test showed that whoever came up from the cellars could then walk into the garden, and never see the east wing.
- **The cellars' workshop is the one room not needed:** a safe room beside the way, since the owner dropped the seal.
- **The sound paths were baked again** (`Manor.paths`, ADR-0161), with the key's plaque and the moved pedestals.
- **Two of the dead lie in the dining room and the kitchen** until the Serpent key is taken: the way back to the cellar stairs has a fight in it. The house has as many as before.
- **The portraits are numbered from the left,** as the valves are.

**Games saved before go on.** The new keys count as new, not as taken. A door saved with one lock keeps that one alone: the crest could be thrown away then, and whoever did could not have finished. The two who now lie in the west wing lie down in such a save too, where they stood, until they are shot.

## How it is kept true

`ManorProgressionTest` reads the level. It takes away each room in turn and fails if the master can still be reached. It also fails when a key opens nothing, when nothing gives what is asked for, when a puzzle can be guessed, when a row of dials does not run from left to right, and when something missing has no words in English or in French. The balance's playthroughs (ADR-0167) walk the new chain in two orders and still finish, on both difficulties; nothing had to be added to the rooms.

## Consequences

- A playthrough is longer. How much, and whether the way back drags, is for someone who plays it.
- The new locks have words but no emblem on their doors, as the raven's or the moth's have.
- The house was changed in its level file, and the four keys' models were made by a new script. The owner's `make_manor_*.py` scripts do not know of either: running them again as they are would undo this step.

## Alternatives considered

- **The Moth key on the garden stairs' upper door too:** closes the same hole, but leaves the conservatory unneeded.
- **The kennel key in the conservatory:** then nothing asks for the garden stairs.
- **The chapel's door checking the map for rooms not seen:** the owner chose not to.
