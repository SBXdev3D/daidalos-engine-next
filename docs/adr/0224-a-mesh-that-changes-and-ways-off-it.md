# ADR-0224: A navigation mesh that changes, and ways off it

- **Status:** Accepted
- **Date:** 2026-12-26
- **Amends:** ADR-0069 (the navigation mesh), ADR-0210 (the crowd), ADR-0220 (the climb, now the dead's too), ADR-0222 (the breeds, and when they strike)

## Context

The roadmap's D8, step 36.5 of `docs/proposals/engine-systems.md`. The dead could go only where the floor goes on without a break. A bookcase that fell was still walked into, and a balcony, a window, a vent or a ladder kept her safe for good.

## Decision

**The mesh is made of tiles,** 8 m wide.

- Each tile keeps the ground Recast found in it, and is built again from that round what now lies there: `NavMesh::AddObstacle`, `MoveObstacle`, `RemoveObstacle`, then `Rebuild`, one tile a step.
- What is no higher than a step (0.45 m) is stepped over, what hangs over a walker's head is walked under.
- Doors stay as they were, shut or open, when their tile is built again.
- A level's loose `body` with `blocks` is such an obstacle once it has lain still for 0.4 s. It is taken out when it is moved away, and put back where it stops.

**Ways off the mesh** are links between two places on it, each of a kind: `ladder`, `window`, `drop` or `crawl`.

- A level entity has a `link`: its `way`, where it leads (`to`, in its frame), whether it is taken `both` ways, and the `sill` or rail climbed over. A drop goes one way.
- Every ladder with a floor at its top is one, without anything more in the level.
- Each walker has the ways it can take (`NavWays`), and paths go through those only. A way costs more than a walk as long: it is taken when it is shorter by enough.
- The crowd brings a body to where a link starts and says so (`CrowdStride::crosses`). The game carries it over, and the crowd takes it again on the other side.

**Going over.** On a ladder, the dead climb with the climb of ADR-0220, hand over hand. On the others, `scene::Crossing` places the body at each moment, and says when each step of the way begins, for its clip:

- a window: over the sill;
- a drop: over the rail, or off the edge, then down as anything falls, and a landing that is heard 9 m away and by her;
- a vent: down on its hands, along, and up again.

**The dead:**

- The house's people take every way. One without a leg only crawls. Dogs and the master take none.
- One at a time is on a link; the others wait for it. A wound has one on a ladder hold on where it is. One that dies there falls off it.
- On a ladder, one turns back when she is nearer the other end.
- They go up to her when they are right under her: before, they stood there, having arrived. If nothing leads to her floor, they give up.
- They strike nobody more than 1.4 m above or below them.
- A save keeps one on a ladder at its rung. One on another way is saved where that way starts.

**Clips:** `climb_over`, `fall` and `land`, keyed for the six people by `scripts/make_dead_clips.py`, as those of ADR-0222.

**In the manor:** three drops, over the balustrades of the entrance hall's landing (west and east) and of the library's gallery.

**In the editor:** a link and its handles in the inspector, its way drawn, the navigation built with them, and the map's checks: a window too wide, a drop that goes up, a sill too high, a `blocks` that never moves.

## Checked

- Unit tests: a tile built again beside ones that were not, doors kept through it, what is stepped over and walked under, links joined and those that are not, paths by who can take what, the crowd's crossings, a crossing's steps and heights, a body that lies still or moves, hunters under their prey, the level file, the map's checks.
- `manor.smoke.ways` plays `Manor/WaysGallery.level.json`: one of the dead comes down from a balcony, through a window and a vent, round a bookcase that fell, and up a ladder to her.
- Filmed: the four ways close by, with four of the six people, and the drops into the entrance hall and the library.
- A save made with one on the eighth rung, loaded: it goes on from there.
- In the manor, on a software renderer's machine, the mesh takes 0.68 s to build in release, beside another program.
- Not seen on a graphics card, nor played.

## Consequences

- The manor's mesh has 1,454 polygons where it had 1,242: the tiles' borders. A path across the house looks at a few more.
- A tile has its ground kept in memory for the whole game.
- The six people's files each grow by 80 kB.
- **For later:** light things pushed aside, furniture cut by its true footprint, and a pair of doors with one leaf shut are D12's. The library's ladder stays a prop until she can climb it too (B5): it would be a way for the dead alone.
- Whether a drop from the landing is fair, or comes too soon, is for a playthrough. Taking the three links out of the level is all it takes to undo.

## Alternatives considered

- **Detour's tile cache:** made for obstacles, but it has no detail mesh: heights on stairs would be off by up to a step, and the feet of ADR-0215 need them.
- **The whole mesh built again:** nothing new to keep, but most of a second in the manor, for one bookcase.
- **Detour's own animated links in the crowd:** they move a body in a straight line, in a time of their own, and know no clip, no waiting and no climbing.
- **Drops found by the engine** wherever a floor ends over another: they would let the dead jump the grand staircase's rail anywhere. Placed ones are chosen.
