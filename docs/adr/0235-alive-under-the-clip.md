# ADR-0235: Alive under the clip

- Status: Accepted
- Date: 2026-12-31
- Step D19 of the roadmap: 42.4 of `docs/proposals/natural-movement.md`. Builds on ADR-0214's feet and ADR-0228's walks.

## Context

The dead stand and walk as recorded people do, but a recording is a loop. A body that waits plays the same seconds again, at the same pace. And what the game does to a body, starting it, stopping it, turning it, no recording knows of: the head and the arms went with it like parts of a statue.

## Decision

- **`Animator::SetLiveliness`** (`Liveliness.hpp`, in the engine) lays small turns over whatever the layers play, after the look-at and under what the physics turns. It is given the nodes of the chest, the neck, the head and the arms, and a seed: two bodies are not alike, and one body is the same each time a level is played.
- **Breath:** the chest leans back and the shoulders rise, 3 to 6 seconds a breath, no two as long or as deep, and still in between. While it hunts, twice as fast, and for some seconds after.
- **Twitches:** every 2 to 8 seconds, of the head or an arm, sometimes two or three in a row. Each body has the one it twitches with most.
- **Weight:** the head and the arms swing on springs that only the body's own motion through the world moves, from the game: as it starts the head falls back and the arms trail, as it stops they go on, as it turns the head comes last. At a steady pace they are at rest, since the recordings already have the weight of their own movement.
- **The head sinks** now and then on one that stands, and is caught up.
- **Uneven time:** what it stands and walks in plays up to a tenth slower or faster, by turns. The strides are as much longer or shorter, so it still goes where the game puts it, as fast, and its feet hold the ground. Blows, falls and what else the game times are left alone.
- **The game says how much of it shows.** The dead of the manor and the master have it. None while they fall, leap, hold her or lie in wait: one that lies must not be told from a body by its breath. No arms while they crawl, strike or bang on a door.
- **A foot that its leg no longer reaches is lifted** and steps up. Looking for why a foot slid by 4 cm in a test showed that this was so before, in rare changes from the walk to the hurry (the guest, 1 moment in 40): the foot was held on the ground farther behind than the leg is long, and was dragged. The most is now 2.3 cm, in one frame.

## Checked

- In tests: the breath's pace, the twitches' number, the springs' ways and their return to rest, the same at 30 and 144 frames a second, no swing for a body put elsewhere, and the same pose as before at no weight.
- The manor's 13 looks walk, turn, climb stairs and change pace with it on, and their feet hold as before (2 cm at most).

## Consequences

- A shot is aimed at a head that may twitch: it moves by some centimeters.
- The factory's dead and the dog, on other rigs, do not have it.
- Nothing is saved: after a load they breathe from another moment.

## Alternatives considered

- **Clips of breath and twitches on an additive layer:** loops again, and none knows how the body is moved.
- **Springs on the recorded pose itself:** what a recorded arm does already has its weight; a spring behind it delays it and swings it twice.
- **The ragdoll's motors for the arms** (ADR-0221): the physics for every one of the dead in every frame, for less control.
