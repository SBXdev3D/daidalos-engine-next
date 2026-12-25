# ADR-0215: Feet on stairs

- **Status:** Accepted
- **Date:** 2026-12-25
- Step D11 of the roadmap: 39.3 of `docs/proposals/walking.md`. Builds on ADR-0214's feet, and takes over ADR-0142's feet on steps.

## Context

The dead's feet stayed where they stood (D10), but at the height of the clip: on stairs they hung over the treads or went through them, and the body jumped by a step at a time with its capsule. Only the player's third-person body had its feet set on steps, by code of its own.

## Decision

- **Any body with `SetFootwork` has its feet set on the level's ground,** by rays that see the level only, and not other bodies. `UpdateAnimators` takes the probe, and the scene gives it its physics.
- **A foot chooses its tread as it swings:** up to 20 cm before or after where the walk would put it, so that toes and sole are on the same tread. It rises early for a higher step and over the edges on its way, and comes down late on a lower one. On a slope the sole lies as the ground does.
- **The body is drawn between its feet,** nearer the lower one, and not at its capsule's height. The hips come down by degrees, by 30 cm at most, for the lower foot; the body leans forward a little going up.
- **Steps are 30% shorter on stairs,** and more of them, from 0.6 m before the first.
- **The crowd is slower where its way is steep:** 70% of its speed. The proposal had stairs as an area of the navigation mesh. The slope of the way says the same with nothing to mark in a level or to store in its mesh.
- **Without a walk in its options, a body only has its clips' feet set on the ground.** Her third-person body, whose clips are blended, uses that, and its own code is gone.
- **`SetGrounded(false)`** leaves the feet to the clips: for the dying, the leaping and the lying.

## Checked

- In tests, on steps as the house's: a foot that stands is within 2 cm of its tread, 3 cm or more from its edge, and does not slide by 2 cm, for the seven models up and down. On a test body, the hips never move by 5 cm in a frame, where a step is 18 cm.
- In the game, on the test room's stairs: planted feet within 3 cm of the tread, the hips at most 5 cm in a frame; and her third-person body up and down the grand staircase. Posing one of the dead takes about 25 microseconds, from 18.

## Consequences

- How it looks is to be judged by playing.
- As a clip passes into another, a standing foot can dip by 4 cm for a tenth of a second: the clips' own blend.
- Her third-person feet follow the clips: one can cut a step's edge for a frame or two as she turns on stairs.
- No clips for stairs, and no hand on the rail: the models have none. They can be added over this.
- The dog and the factory's dead have no footwork, and are as before.
- Saves are not touched.

## Alternatives considered

- **Stairs as an area of the mesh:** see above; it would be needed for a climb that is not told by its slope.
- **A ramp under the stairs for the feet:** smooth, and the feet would float over the treads or sink in them.
