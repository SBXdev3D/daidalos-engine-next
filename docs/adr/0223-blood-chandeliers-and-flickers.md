# ADR-0223: Blood that runs, chandeliers that sway, lights that falter

- **Status:** Accepted
- **Date:** 2026-12-25
- **Amends:** ADR-0060 (decals that flow), ADR-0126 (a ball joint with a limit), ADR-0057 (circuits and lights that falter), ADR-0195 (three more acts of the house)

## Context

The roadmap's E6, step 31.11 of `docs/proposals/manor-feel.md`: the owner asked for blood running down the walls, chandeliers moving a little, and lights that flicker. The house's mind and its acts exist (ADR-0194, ADR-0195). Each of the three needed something the engine lacked.

## Decision

**In the engine:**

- **A decal that flows.** A `decal` may name a `flow` image: when what it shows reaches each texel, black at once, white at the end.
  - It shows each texel once its time has come, over `flow_seconds`, with a soft front. The game simulates nothing.
  - Fresh, it is smooth and bright; it dries over `dry_seconds` to the decal's own colour and roughness.
  - It starts when the decal is first enabled. Rays see it as the screen does, since both read the same function.
- **What hangs.** A `point` joint may have `limits`: how many degrees its body swings from straight down. It turns freely about itself, and its `friction` brings it to rest.
  - The top of a slow swing is as still as rest, and the physics put it to sleep there, tilted. Such a body may now sleep only where it hangs straight.
  - `scene::Swing` sets one swinging to an angle asked for, and `scene::HangingAngle` says how far it is.
- **Lights that falter.** `PowerCircuits::Falter` makes a circuit dip and stutter for a while, then steady. `LightFalter` does it to one light, by less than all of it: a guttering flame.

**The house's acts** (`event` tags, beside ADR-0195's):

- `bleed`: its `target` decal starts to flow, out of her sight unless `unseen` is false, so that she turns and finds it running. When it reaches the floor, its `show` emitters drip there for 25 s. It happens once and stays: a save keeps it, dry (the owner's answer 22).
- `sway`: something that hangs, and is still, swings by `swing` degrees. It creaks as it turns back, by how far it swung, whoever moved it. With a `circuit`, those lights falter too.
- `flicker`: a `circuit` falters for `seconds`, or for two to six, and with `ends` at `dark` its lights die at the end, as `circuit` does. With a flame for `target`, the flame's light gutters.

**In the manor:**

- Three walls bleed: the servants' corridor under its crack, the upper corridor, and, only when the house is hostile and even before her eyes, the east corridor.
- The nine chandeliers hang from joints and weigh 15 to 60 kg. They sway by 2 degrees when the house watches, 5 when it is awake, and 14, with their room's lights faltering, when it is hostile. A shot moves them.
- The nine wired rooms falter, and any candle near her may gutter.

**Made by `scripts/make_house_acts.py`:** two runs of blood with their flow, a chain with its crystals, a failing lamp's buzz, and a flame's gutter. All are the project's own.

## Checked

- Unit tests: the swing's limit and its rest, a circuit and a flame that falter, a decal's flow advanced and kept, the three acts, the level file's new keys, the saves' list.
- On a software renderer: a decal that flows shows nothing before it begins, all of it at the end, half between, the same in rays; a chandelier swings as far as asked, and settles.
- Filmed in the manor: the three walls bleeding down over the panelling, and the dining and drawing rooms' chandeliers swinging. `manor.smoke.acts` plays all three acts in a gallery of their own, `Manor/HouseGallery.level.json`.
- Not seen on a graphics card, nor played: how often the house does each, and how loud the chain is, are for the owner's playthrough.

## Consequences

- The chandeliers' places are in saves now. An older save says nothing of them, and they hang still (`Manor.saves.json`, revision 4).
- The proposal's small sway in time with the house's breath became a sway of its own. Fuses never fail by themselves in the manor, so there is no flicker before one.
- The lamps and lanterns with a flame inside stay fixed: only the chandeliers move.

## Alternatives considered

- **Blood simulated on the wall:** it would follow every moulding, and costs a pass and memory for something seen three times in a game. An image made once costs one more read in a decal that flows.
- **An animated texture:** a hundred images for what one more channel says.
- **The chandeliers moved by a clip or a sine:** simpler, but a shot would not move them, and their light would need its own.
