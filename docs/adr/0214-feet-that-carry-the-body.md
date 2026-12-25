# ADR-0214: Feet that carry the body

- **Status:** Accepted
- **Date:** 2026-12-25
- Step D10 of the roadmap: 39.2 of `docs/proposals/walking.md`. Builds on ADR-0142's animation and ADR-0212's curves.

## Context

The dead walked in curves (D9), but slid. Their walk was played as if every model's clip covered 1.155 m/s, the factory zombie's; the maid's and the guest's cover a fifth less. The clips themselves drag a planted foot by 8 to 10 cm. Measured in the game, a foot meant to stand moved by 18 cm (the median of 41 steps). They turned on the spot like statues on a plate, and stopped with a foot in the air.

## Decision

- **The feet are fitted to the body, and not the body moved by the clip.** The proposal had the clip's root move the body. The crowd (ADR-0210) and the steering (ADR-0212) already say where each body goes, in fixed steps, the same on every machine. The walks' roots go at a constant speed, so nothing of their motion is lost.
- **`Animator::SetFootwork`** (`Footwork.hpp`, in the engine) is given the legs' nodes, the walk and the clips a body stands in. It finds from the walk's own motion how fast it goes and when each foot is down. A model without the nodes or a travelling walk gets none, and plays as before.
- **A foot that is down stays where it is** in the world, place and direction, until the walk lifts it. In the air it goes from there to where the walk puts it. The legs reach by two-bone IK; the heel rises first, then the hips come down by 12 cm at most. One left too far behind or twisted, in a sharp turn, takes an extra step.
- **The stride follows the speed:** half of the difference (its square root) is a longer or shorter stride, half a faster or slower clip, whatever speed the game plays the walk at.
- **Starts, stops and turns are stepped,** without clips for them, which the dead's models do not have. A start lifts the foot that is behind. Standing, a foot more than 14 cm or 26 degrees from its place steps to it, one at a time; once settled, 5 cm or 9 degrees.
- **The body leans into its curves** by its speed and its turning, 6 degrees at most.
- **The head turns first,** to who it sees or to what it heard, by up to 60 degrees and not to what is behind it.
- **They are drawn turning between two fixed steps,** as they already were moving.
- **The manor's people have it,** the master too. The dog and the factory's dead, on other rigs, walk as before; so do the master's charge, and every blow, hit and fall: the feet pass to those clips in 0.15 s.

## Checked

Four of the dead on their patrols in the game, before and after, over the same ways:

| | Before | After |
|---|---|---|
| A foot on the ground moved by, median | 18 cm | 0.1 cm |
| The most a foot moved between being put down and lifted | 46 cm | 0.2 cm |

"Before" has no footprints of its own: it is measured while the walk has the foot down. In tests, the seven models walk straight and in curves at each of their paces, start, stop and turn on the spot, and no foot slides by 2 cm or is thrown faster than 6 m/s. Posing one of them takes 18 microseconds in all, on the machine it was made on.

## Consequences

- How it looks is to be judged by playing: a turn is stepped by moving the legs only, where a clip would swing the shoulders.
- The proposal asked for starts and stops within 0.1 m of where they were asked. The steering still says where a body stops, so that did not change and is not tested here.
- On stairs the feet are at the height of the clip: D11.
- A breed's `walkClipSpeed` no longer matters to a model with footwork.
- Saves are not touched.

## Alternatives considered

- **Moving the body by the clip's root:** the crowd would have to follow bodies it does not steer, for no gain with roots that go at a constant speed.
- **Clips for starts, stops and turns:** none for these models under fit terms was at hand, and each breed would need its own. They can be added over this.
- **Only correcting each clip's speed:** the clips' own 8 to 10 cm would stay, and all of it in curves and turns.
