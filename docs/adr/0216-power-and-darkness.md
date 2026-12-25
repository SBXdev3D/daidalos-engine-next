# ADR-0216: Power and darkness

- **Status:** Accepted
- **Date:** 2026-12-25
- Step D4 of the roadmap: 32.2 of `docs/proposals/manor-depth.md`. Uses ADR-0057's circuits, ADR-0183's switches and ADR-0070's senses.

## Context

The manor's rooms had circuits and switches, and any switch lit its room at once: the dark was a button away from being gone. The dead have taken the light on her into account since ADR-0070, on a scale where 100 lux is plain light. The manor's lamps give about a third of a lux where she walks, so to them every room was as dark as the next.

The owner chose fuses that light the wings one after another, with no choice between wings (answer 7 of the roadmap).

## Decision

- **A circuit is lit when it is switched on and supplied.** `PowerCircuits::Supply` is apart from `Set`. A switch moved in the dark is remembered, and its room lights when the supply comes.
- **A level entity tagged `fuse_box`** names its `wings` in the order they are lit, the circuits of each and the `item` it takes. A fuse goes into the next empty way, whichever fuse it is. `fuse_in_box` entities are the fuses seen in it, each with its `way`, drawn once it is there. All of it is in `apps/game` (`FuseBox.hpp`), for any game's level.
- **In the manor** the box is in the pantry, between the servants' corridor and the first safe room, and the three fuses are in the kitchen, the linen room and the library:

| Fuse | Lights |
|---|---|
| First | The west wing: dining room, servants' corridor, kitchen |
| Second | The upper floor: portrait gallery, upper corridor |
| Third | The east wing: drawing room, east corridor, library |

  The hall and the first safe room have their light from the start. Flames, and lamps on no circuit, are as before.
- **The proposal had the box in the boiler room.** She comes there past the middle of the game, with most of the house behind her: the wings would have stayed dark for as long as they mattered.
- **No fuse is needed to finish.** They are kept, as the crest is, and cannot be thrown away.
- **A switch on a wing without power** clicks, and she says that no power comes.
- **The house** cuts circuits as before, by their switch. It never takes a fuse back.
- **How lit "plain light" is, is the game's:** `litLux`, 100 in the factory, 5 in the manor. `Exposure` takes it. Her flashlight still shows her to them, as does a lamp she stands beside.
- **The map** bars the rooms she has been in that have no power, and marks the box, once seen, while it has an empty way.
- **Saves** hold how many fuses are in the box. One from before has none: the fuses are new things of the level (ADR-0204), and the switches of its dark rooms, which were off, are put on for them.

## Checked

How far the dead see her, of their sight in plain light, by the light 1.2 m over the middle of the floor (the median, from the level's lamps, without walls or bounced light):

| Room | Lux, lit | Lux, unlit | Seen at, lit | Seen at, unlit | Before, lit |
|---|---|---|---|---|---|
| Kitchen | 0.46 | 0.13 | 65% | 49% | 36% |
| Portrait gallery | 0.48 | 0.14 | 66% | 50% | 36% |
| Library | 0.29 | 0.03 | 59% | 37% | 34% |
| Upper corridor | 0.25 | 0.06 | 57% | 42% | 33% |
| Dining room | 0.20 | 0.00 | 54% | 30% | 33% |
| Drawing room | 0.20 | 0.10 | 54% | 47% | 33% |
| East corridor | 0.11 | 0.02 | 48% | 35% | 32% |
| Servants' corridor | 0.09 | 0.03 | 46% | 37% | 31% |

With her flashlight on it is 86% anywhere, as before.

Played in the real game by a script: three fuses taken, put in one after another, each with its wing's words, and the box then full. The map bars a room without power.

## Consequences

- The dead see farther than they did without her flashlight, most of all in a lit room. How far is to be judged by playing.
- Most of the house is darker until its fuse is found: the flashlight, the flames and the windows are what is left.
- The level's switches no longer say `"on": "false"` in these rooms: they stand at on, as they were when the fuses blew.

## Alternatives considered

- **Fewer fuses than wings, and a choice,** as the proposal had: the owner chose otherwise.
- **A fuse that turns its rooms' switches on:** it would undo what she switched off herself.
- **Raising the lamps to 100 lux:** the house is exposed for candles (ADR-0187), and the owner found it too bright once already.
