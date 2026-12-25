# ADR-0218: Movers

- **Status:** Accepted
- **Date:** 2026-12-25
- Step J2 of the roadmap: 37.2 of `docs/proposals/elevators.md`. Builds on ADR-0217, which made who stands on a floor go with it.

## Context

A floor could carry a character, but nothing in a level could be a floor that moves. A lift, a sliding wall or a bridge would each have needed its own code: its easing, what stands in its way, its saved state, its place in the editor.

## Decision

- **A level entity's `mover`:** its stops after the one where the level puts it (`offset` in its parent's axes, `turn` as a quaternion), `speed` (1.5 m/s), `acceleration` (1 m/s²), `wait` (2 s) and `cycle`, which makes it go back and forth by itself. Stop 0 is where it is placed.
- **Its way is one line through its stops.** It goes past a stop on the same line without slowing, and stands for an instant at a corner or where a turn begins. A turn counts as a meter a radian. Sent elsewhere on its way, it brakes at one and a half times its acceleration at most, and comes back if it had to go past.
- **It carries what hangs from it in the hierarchy:** models, lights, sounds, static boxes, blocks and walls. `KinematicBody` moves with its parents now. A static box under a mover becomes a kinematic one, and the game's level geometry becomes a kinematic mesh (`AddCarriedMesh`), with its surface and its movable acoustic mesh. A loose object stands on a mover; it does not hang from it, and the map check says so.
- **What is in its way has to have room.** Before each step, `PhysicsWorld::Crushed` puts its shapes where they would be: a character or a loose object they push is fine as long as it has somewhere to go, itself and what it pushes in turn, three deep. If not, the mover stops, waits `wait` seconds, and goes back to the stop behind it. A crate beside a rising floor is pushed; someone under a car stops it.
- **The game is told** what each mover did, as typed events (`Scene::TakeMoverEvents`): left, arrived, blocked, with the stop. `SendMover` and `HaltMover` drive one from code.
- **The `ride` cue:** `{"ride": {"entity": "lift", "stop": 2}}` sends it, `{"ride": {"entity": "lift", "halt": true}}` stops it where it is until it is sent again.
- **Drawn between fixed steps.** A mover and every loose object keep their last two places (`BetweenSteps`), and are drawn between them, as the camera is. What the simulation reads stays at the step's.
- **Saved on its way.** The proposal put a ride saved halfway at its stop, with its riders. It is saved where it is instead, with where it goes: its riders are saved where they are, so nothing has to be moved with it, and the ride goes on.
- **In the editor:** a section of the inspector for the stops, an outline at each stop with the way between them, and a slider, *Try the ride*, that takes it along while held. The `ride` cue is in the sequence editor.

## Checked

- In steps of a sixtieth of a second: through a stop and to the next (6 m in 5.5 s, never over 1.5 m/s), sent back halfway, sent to a stop it is about to pass, halted and sent on, round a corner and through a turn, cycling.
- A slab with a door hung from it, a crate and a character on it, up six meters and down: she stays within 3 mm of where she stood on it, the crate within 2 cm.
- A slab coming down on someone stops above her head, waits, goes back up, and comes down once she has gone.
- In a level: a box, a lamp and a prefab carried, drawn a quarter of the way between two steps, saved on the way up with a crate on it and loaded into the level made anew, and moved by an edit.
- In the manor's game, on a temporary platform of blocks that went up, across and back: filmed from her eyes, with a crate and a post on it. Run on a software renderer; not yet seen on a graphics card.
- The editor's inspector, outlines and slider are compiled and its rules tested, but nobody has used them by hand yet.

## Consequences

- The dead do not find their way over what a mover carries: it is not in the navigation mesh. They do not ride (answer 15 of the proposal).
- The baked sound paths stay as they were baked.
- A mover's own way is not checked against the level's walls: one that goes through a wall does so. The outlines show it.
- `AddCarriedMesh` takes the scale the entity has when it is made; a mover does not change it.
- Loose objects are drawn up to one fixed step (17 ms) late, as the camera already was; they no longer step when frames are faster than steps.

## Alternatives considered

- **A sweep along the step's way,** as the proposal had it: at 1.5 m/s a step is 25 mm, so the shapes where they would be find the same things, and a sweep cannot tell what may be pushed from what may not.
- **Reversing at once when blocked,** as a lift's door does: someone standing at its edge would make it tremble.
- **Movers run by Jolt's constraints:** a motor that meets a crate slows, and the ride is never quite the same twice.
