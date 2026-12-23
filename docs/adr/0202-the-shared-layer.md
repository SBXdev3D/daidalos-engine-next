# ADR-0202: The shared layer, and the hunters in the engine

- **Status:** Accepted
- **Date:** 2026-12-23
- Completes ADR-0140. Step A1 of the roadmap: step 0 of `manor-progression.md` and 36.7 of `engine-systems.md`.

## Context

ADR-0140 split the engine, the shared shell and each game's rules. The survival systems then grew inside the factory's library, and the dead's thinking stayed in its `Combat.cpp`. Every step to come on the AI, the doors and the puzzles would have changed the factory.

## Decision

No behaviour changes in this step.

- **What any game explores a house with is in `apps/game`,** under `game/world/`: the level's interactables, the inventory, the map, the puzzles, the files, their screens and their part of a save. `sandbox::` names stay as aliases where the factory and the manor use them.
- **`game::Carrier` is a base of the player, not a component beside it.** `sandbox::Player` derives from it. As a component of its own, one of the two would have to point at the other, and a pool that grows moves what it holds.
- **A game says what is its own through rules:** `InteractionRules` (what a pickup of its own does, what follows a change of the inventory, a knock) and `InventoryRules` (the player's condition, what is in hand, how an item is used).
- **`game::InteractableBuilder` reads a level's tags inside the game's own loop,** where the proposal had one function read them all. A saved game knows a thing by its name and how many came before it with that name (ADR-0072), so the order things are built in must not change.
- **What hunts is in `scene`:** `Hunter`, a component, holds what a body knows, its state, its goal and its way. `Sense`, `ChooseWhatToDo`, `WhereToGo`, `KeepWithin`, `FollowPath` and `GiveUpWhenStuck` work on it. `HunterTraits` says how a kind of body senses and hunts.
- **They are functions a game calls for one body after another, not a system.** Each body moves before the next one looks, and the blow it strikes comes between choosing and moving. A system that ran each part for all bodies would change what they see.
- **The body stays the game's:** its breed, its blows and leaps, its wounds, its pack, its cries, its save. A strike is tested before `WhereToGo`, so `Attacking` and `Dying` are the game's to set.
- **The editor shows them while a level plays in its window** (F9, Show > What hunts the player, or `editor.show hunters`): over each body its state, whether it sees the player or for how long it remembers them, the noise it goes to, and its way.

## How it was checked

- **A save written by 0.1.0,** on the hard difficulty with items, keys and maps, was continued by the new build and saved again. Every line of the doors, pickups, searched furniture, dials, puzzles, circuits and player is the same. Positions of a few standing bodies differ from the seventh digit on, as physics settled them again. The player's lines are kept in a test (`CarrierTests`).
- **The old and the new thinking, side by side,** in two physics worlds with the same walls, prey, light, noises and wounds: 1,500 runs of a minute, 5.4 million steps over the dead, dogs and the boss, in every state but dying. State, position, heading, way, memory and blows were equal at every step. With one constant of the new code changed by a degree, 11 of 18 runs diverged. The comparison needs the old code, so it is not kept.
- The hunters' states are tested without a level (`HuntersTests`).

## Found, and kept

A body that begins to search never goes back to its patrol by itself, though it forgets its prey after 12 seconds. What it does already has a bonus of 0.1, idling scores 0.1, and the chooser wants better, not equal. An ambush that has waited its 10 seconds stays for the same reason. ADR-0070 meant them to end. Mending it changes every encounter, so it is left to a step that changes the AI and is played.

## Consequences

- The manor still links the factory's library, for the player and the fighting: they move when a third game needs them.
- `Factory.cpp` falls from 3,399 lines to about 1,900.
- The next steps on the AI (roadmap D) change `scene`, and both games get them.
