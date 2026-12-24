# ADR-0211: The dead hear through what stands between

- **Status:** Accepted
- **Date:** 2026-12-24
- Step D1 of the roadmap: 36.3 of `docs/proposals/engine-systems.md`. Extends ADR-0065 and ADR-0070.

## Context

A noise was heard when the way to it along the navigation mesh was within its reach, and within a quarter of its reach, in a straight line, when there was no way. A door of planks and a wall of stone were the same, and so was the floor above. Each of the dead looked for that way again on each step that the scene remembered the noise: fifteen times.

The proposal asked the sound world, on its worker, a frame late. Two things stand against it. Without a sound device there is no sound world to ask, and the dead must hear all the same. And since ADR-0205 a run is played again to the last bit: the frame at which a worker finishes must not change the game.

## Decision

**`scene::Hears` asks the physics, on the fixed step.** It has the same walls, doors and furniture as the sounds, and the game knows what each is made of. The materials are the sounds' own (`audio::AcousticMaterialOf`, ADR-0065), so what muffles a shot for her muffles it for the dead.

A noise takes the best of three ways to a listener:

1. **straight,** through all that stands between;
2. **round,** along the navigation mesh, through the open doors;
3. **round and through the shut doors.**

What it goes through shortens its reach: by the square root of the pressure the material lets through, in its strongest band. A way that stops at a shut door no longer counts as one that reaches a noise just behind it.

| Behind | Of its reach, a noise keeps |
|---|---|
| metal | 45% |
| no known surface | 32% |
| a wooden door | 26% |
| glass | 24% |
| a plaster wall | 24% |
| cloth | 14% |
| stone | 12% |

- **The square root, and not the 0.6 of Stevens' law of loudness:** a wooden door and a plaster wall then keep the quarter the game was balanced with. With 0.6, four in ten of those who heard a shot in the manor no longer did.
- **What lies within 0.4 m is one wall:** its boards, its paper, the wardrobe that leans on it. The best of them counts.
- **Bodies and loose things muffle nothing** (`PhysicsWorld::Barriers` leaves them out).
- **Each noise is judged once by each listener,** when it is made: the scene numbers them.

## Measured

In the manor, a noise at and near each of the places where the dead stand, for each of the others within its reach in a straight line:

| | Pairs | Heard before | Heard now |
|---|---|---|---|
| A shot (30 m), every door shut | 1,024 | 127 | 102 |
| A shot, every door open | 1,024 | 331 | 340 |
| Steps (6 m), every door shut | 61 | 15 | 11 |
| Steps, every door open | 61 | 15 | 13 |

One judgement takes 40 to 90 µs, 0.45 ms at most, on the cloud machine; the old one took 10 to 50, up to fifteen times for each noise.

## Consequences

- A stone wall and a floor hide her better than a door does. A shut door is worth shutting.
- The navigation mesh stays the way round: the paths of ADR-0066 are baked and read on a worker, and only with sound.
- Any game with hunters gives `Sense` its materials; without them each wall is of no known surface.
- Runs recorded before play otherwise.

## Alternatives considered

- **Steam Audio's simulator, called on the step:** the same rays through a second copy of the level, and nothing at all on a machine without sound.
- **A wall's own thickness:** the materials are measured for walls as they are, and the level's walls are as thick as the plan needed.
