# ADR-0219: Elevators

- **Status:** Accepted
- **Date:** 2026-12-25
- Step J3 of the roadmap: 37.3 of `docs/proposals/elevators.md`. Builds on movers (ADR-0218) and on the interactions every game shares (ADR-0202).

## Context

A mover goes between its stops, but nobody could call it: a lift needs buttons, an order in which it serves them, doors that let it go only when they are shut, and a way out when something goes wrong. The factory's legacy level had a lift room whose platform was part of the static walls, with two switches that did nothing.

## Decision

In `apps/game` (`game/world/Lifts.hpp`), for every game, made from the tags of level entities:

- **`lift`,** on an entity with a `mover`: its landings are the mover's stops. Tags: `power` (the circuit it runs on), `key` (as a door's lock) and `wait` (seconds its doors stand open, 4).
- **`lift_button`:** on a landing it names its `lift` and its `stop`; under the car in the hierarchy it is the panel's, with a `stop` and a `label`, a text key the prompt says. Without a `stop` it goes to the next landing: the one button of a platform between two. If the entity has a light, it is lit while the call waits.
- **`lift_door`:** a leaf that slides by its `travel`, in meters. The car's hang from the car; a landing's name their `lift` and their `stop`. Both open together, and only where the car stands at that landing. A landing's leaf is a kinematic mesh, as what a mover carries is, not part of the level's static walls.
- **Calls are remembered,** and served as lifts do: those on its way first, nearest first, then those on the way back. One it can no longer brake for is left for the way back. A `ride` cue on a lift is a call as any other, and waits for its doors.
- **`MoverState::held`** is the engine's part: a mover held at a stop does not leave it, wherever it is sent.
- **Its doors close on no one:** feet in the doorway keep them open or open them again, and so does an object with no room to give way (`PhysicsWorld::Crushed`).
- **No one is shut in.** Something in its way: it goes back to the landing it left, forgets its calls and opens. Its power cut on the way: it stands, and goes on once there is power. Halted by a sequence, any button sends it on.
- **A platform without doors** waits for the same time after it arrives before it answers another call, so who rides can step off.
- **Heard:** the motor's loop follows the car, louder the faster it goes; its stop, a chime, the doors, the button; captions for its start and arrival. The motor, stop and button are CC0 recordings, the chime is synthesized.
- **The map** marks each landing in the rooms seen.
- **Saved:** the calls, the doors, the way it was going. Its place is the mover's to save.
- **The factory's lift room:** the platform is cut out of `Factory.gltf` into `Props/lift_platform.gltf`, between the workshop's floor and its walkway. The legacy level's own two switches call it, and a copy of them stands on it. Three barrels stood under it and were moved along the wall; two rails show what it runs on.
- **A test level,** `Factory/LiftGallery.level.json`: a car with doors between three floors, a panel, a loose crate. `sandbox.smoke.lift` rides it from an input script and fails unless the player ends on the second floor.

## Checked

- In steps of a sixtieth of a second: called, opened, shut and called again where it stands; two calls made on its way; someone in the doorway, before and while it closes; a crate against the jamb; power cut halfway; a key; blocked by a crate under a beam; a `ride` cue with its doors open and one on its way; saved on its way. It never moved with its doors open.
- In the factory, from the player's eyes: called down, ridden up, left on the walkway. In the test level: called, entered, ridden to the second floor, left. Filmed on a software renderer; not yet seen on a graphics card.
- The mark on the map is compiled, and its places tested, but no level has both a map and a lift yet. Nobody has listened to the sounds in the game yet.

## Consequences

- The dead do not ride (answer 15 of the proposal): a platform is in no navigation mesh, and they reach another floor by its stairs.
- `import_legacy_level.py` in the scripts' repository still puts the platform into `Factory.gltf`: running it again would give the factory two.
- A model's node whose name is a tag's kind is still read as that thing when its entity has no tags of its own: the switch post's node is called `post`, because `switch` made it a light switch.

## Alternatives considered

- **Calls served in the order they were made:** a lift that passes someone waiting looks broken.
- **The lift as a sequence of cues:** the doors, the order of calls and what blocks them would be written again in every level.
