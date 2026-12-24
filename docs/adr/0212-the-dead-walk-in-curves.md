# ADR-0212: The dead walk in curves

- **Status:** Accepted
- **Date:** 2026-12-24
- Step D9 of the roadmap: 39.1 of `docs/proposals/walking.md`. Extends ADR-0210.

## Context

The dead went from corner to corner. Each headed straight for the next one, as near to the wall as the navigation mesh lets it; it walked only while it faced within 45° of where it went, so at a sharp corner it stopped, turned on the spot and set off again, at once at its full speed. Running, some hit a corner of a doorway and stayed there.

## Decision

**The crowd steers (`navigation::Crowd`),** in place of Detour's own steering. Detour still keeps the way valid and finds its corners.

- **A point ahead:** a body steers for the point of its way 0.35 m ahead and 0.45 s of its speed more, by way of the middle of that stretch. Both are moved 0.4 m off the mesh's edge, or to the middle where there is less room. So it swings out for a corner, keeps off the walls, and goes through the middle of a doorway. It never steers for a point it cannot walk straight to.
- **Speed by what is ahead:** down to 55% round a right angle, 85% in a doorway, and to a stop at the end of its way. A body that chases does not slow at the end: it runs into who it chases.
- **Doorways are found by the room there is,** and not by their doors or a tag, as the proposal had it: one without a door needs nothing in the level.
- **With others near, the middle is given up,** between 3 m and 1.5 m from them: two that kept to the middle of a corridor stood face to face.
- **Avoidance is asked after the steering,** with Detour's own query, so that it knows where each would go. Alone, a body skips it, and goes exactly where it steers.

**The hunters turn while they walk (`scene::WalkAmongOthers`).** It now gives the way the body faces and its speed, which the game applies.

- It turns by the angle left, eased, at most at its breed's speed, and walks slower the more it has to turn.
- On the spot only when it stands and its way is more than 120° behind it.
- Half a second to its pace, and 0.3 s to a stop. A hit or a blow of its own stops it at once, as before.

## Measured

The same 27 ways through the manor, between the places where the dead stand, with the physics and every door open:

| | Before | Now |
|---|---|---|
| Walking (0.9 m/s): stops to turn | 28 | 0 |
| Running (3.5 m/s): stops to turn | 46 | 0 |
| Walking: ways not finished | 2 | 1 |
| Running: ways not finished | 7 | 1 |
| Walking: mean speed | 0.74 m/s | 0.72 m/s |
| Running: mean speed | 1.9 m/s | 2.6 m/s |
| 12 bodies | 0.04 ms | 0.07 ms |
| 24 bodies | 0.08 ms | 0.13 ms |
| 48 bodies | 0.25 ms | 0.36 ms |

The way that neither finishes begins in a closed place. The times are a step's, on the cloud machine.

## Consequences

- A dog no longer loses her at a doorway: it is more dangerous over a long chase. The dead that walk are a little slower. The balance is to be judged by playing.
- The feet still slide while a body turns or changes speed: the clips play in place until D10.
- Runs recorded before play otherwise.

## Alternatives considered

- **Detour's `DT_CROWD_ANTICIPATE_TURNS`,** used until now: it bends the way a little before a corner, and knows nothing of walls or speed.
- **Moving each corner of the way off its wall:** the offset vanishes as the body comes near and the corner is seen round; it cut the corner after all, with a jerk.
