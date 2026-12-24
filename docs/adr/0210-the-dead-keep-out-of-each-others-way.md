# ADR-0210: The dead keep out of each other's way

- **Status:** Accepted
- **Date:** 2026-12-24
- Step D3 of the roadmap: 36.4 of `docs/proposals/engine-systems.md`. Extends ADR-0069 and ADR-0202.

## Context

Each hunter followed its own path, corner by corner, and knew nothing of the others. Their capsules pushed each other, and that was all. It did not show in rooms with one or two of them. Since ADR-0209 they can go through doorways, all to the same place, and there they jam: of six bodies that chase the same prey through a doorway of 1.1 m, one got through and five stood pressed together until the test ended.

## Decision

**`navigation::Crowd` is Detour's crowd, asked for velocities only.** The physics still moves every body. On each fixed step a body says where the physics took it (`Place`), where it goes (`GoTo` or `Stop`) and reads how to walk (`StrideOf`); then the crowd steps once. What it finds is read on the next step.

- **A body that is not placed during a step leaves the crowd.** The dead, the asleep and the destroyed need no farewell. A body put elsewhere enters again.
- **A target that moves drags the end of the way with it.** Another way is only looked for once the target is a metre from where it was asked, or a door was shut or opened, and at most every half second. Asked on every step, a long way would never be found: Detour spreads the search over the steps, and starts it again each time.
- **`scene::WalkAmongOthers`** takes the place of `FollowPath` for the hunters, and gives a point to walk to and a speed. `FollowPath` stays for a level with no crowd, for a body off the mesh, and for the last of a way that ends short of its goal.
- **A held body stands.** Under a fifth of its pace it stops, and it walks again over a third, so that its clips do not start and stop with every gap. One that chases waits its turn; the others go elsewhere in the end, by the old rule of the stuck.
- **The scene holds it,** beside the navigation mesh: `Scene::Walkers`.

**Detour's separation is off.** It pushes away from everyone within its range, 3.6 m here, so a body that had to walk past one that stands slowed to a tenth of its pace, and took 8 s for 2 m. The avoidance alone keeps them apart.

## Checked

- Bodies moved by nothing but the crowd: two that meet, one that stands, eight through a doorway: none comes nearer than its width to another. The eight are through in 11 s.
- With the physics' walls and capsules, and turning as the dead do: the six that jammed are through the doorway in 9 s.
- The same walk twice is the same to the last bit, as recorded runs need (ADR-0205).
- In the game, six come out of a corridor in file, and those behind go round the ones that strike.

A step costs 0.05 ms for 12 bodies in two rooms, 0.18 ms for 24 and 0.4 ms for 48, on the cloud machine.

## Consequences

- A group reaches her sooner and from more sides. The fights are harder, to be judged by playing them.
- The crowd holds 64 bodies; those over it walk as before.
- The player is not in the crowd: the dead go to her, not round her.
- Runs recorded before play otherwise, as with any change to the game.
- Two that meet inside a doorway cannot pass each other: one that patrols gives up after a moment and turns back. One that stands in a doorway shuts it to those behind.
- A body wider than the mesh was built for (0.3 m), such as the boss, still rubs along the walls. D12 has what stands in the way.

## Alternatives considered

- **Letting the crowd move the bodies,** as Detour means it: it knows nothing of the physics' steps, slopes, doors and thrown things.
- **Velocity obstacles of our own (ORCA):** the avoidance is the smaller part. The way kept valid while the body moves, and the searches spread over the steps, would have to be written too, and Detour is linked already.
- **Doorways taken in turn,** a queue at each: it needs doorways marked, and the avoidance makes the queue by itself.
