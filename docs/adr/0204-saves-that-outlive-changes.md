# ADR-0204: Saves that outlive a level's changes

- **Status:** Accepted
- **Date:** 2026-12-24
- Step A5 of the roadmap: 36.11 of `docs/proposals/engine-systems.md`. Amends ADR-0072.

## Context

A save (ADR-0072) held no version, and the place of every entity of the level: 2,608 in the manor, walls and carpets included. Loaded into a level changed since, it put all of them back where they had been. Something renamed lost its state in silence, and a pickup added since counted as taken, since a save tells the ones taken by leaving them out. Games are released now, and every step to come changes the manor.

## Decision

- **A save keeps only what play changed.** The game calls `scene::RememberAsMade` once the level is built, and `SaveScene` leaves out what is still so. What was not touched follows the level when it changes, with nothing to declare. A loose object that settled by less than a centimeter and a degree counts as untouched.
- **The format is the number of the header line, now 2.** Older saves say 1, and are read. They have the place of everything, so only what can move goes back there: what the game keyed, such as doors and creatures, and loose objects. Nothing else moves in either game's play.
- **What changed in a level is said beside it,** in `<name>.saves.json`: for each change, what was renamed, moved, removed and added, by the names saves use. `MigrateToLevel` applies those made since the save, in order, before anything is put back.
- **The level's revision is the number of those changes.** The proposal had a number in the level file as well; the two could disagree.
- **The games' own keys have a version too,** `save.game`, with their steps in `apps/game`. The first step is two rules that were in the loading code, on the weapon put away.
- **A save that cannot go on is refused before anything is built:** made by a newer build, by a newer level, in another level, or damaged. The main menu then has no Continue and says why. Loading never writes to the file.
- **What found no place is logged.** `SaveData` knows which of its keys were asked for; those left once a load is over are named in a warning.

## How it is kept true

- `tests/assets/saves` has a real save of the manor made by 0.1.0, and a list, for each revision, of what a save can know of the house.
- `ManorSavesTest` fails when a door, a pickup, a lamp, a loose object or one of the dead was renamed, removed or added without a change that says so. It also checks that every list, and the real save, lead to the house as it is.
- `manor.smoke.old-save` goes on from the 0.1.0 save in the real game, and fails if anything in it has no place.

Checked once in the game: the 0.1.0 save was continued and saved again, then that save was continued and saved again. All that is not an untouched thing's place or state is the same in the three. The save went from 241 KB to 18.

## Consequences

- Whoever changes the manor runs its tests, which say what to add, and where.
- An entry that was released is never edited: saves have already been through it.
- Pressing the quick load key on a save that is refused does nothing but log it.
- A refused save is replaced by the next checkpoint. In the manor, the typewriter's slots keep their own.
- The factory has no such list or test: its level changes little. It gets one with its first change after this.

## Alternatives considered

- **A save key for every level entity, forever:** ids already are, for what stays the same thing. The trouble is things that become others.
- **Refusing every save of another revision:** safe, and it throws away a player's evening for a chair.
- **Writing the migrated save back:** a player who goes back to the older build would lose it.
