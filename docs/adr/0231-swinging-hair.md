# ADR-0231: Hair that hangs and swings

- **Status:** Accepted
- **Date:** 2026-12-27
- **Amends:** ADR-0230 (the hair of the dead), ADR-0131 (a corpse's saved bones), ADR-0147 (a head that is off)

## Context

ADR-0230 grew the nurse locks, bound to her head and shoulders. The owner liked them and asked for hair that swings, to judge it in motion, and for the other five the same way. The dead stoop, lurch, crawl, fall and lose their heads: hair that keeps one shape through all of that looks like a helmet. The heroine's ponytail, seen from behind her, was as stiff.

## Decision

**Bones that no clip moves.** A model's nodes named `hair_<lock>_<link>` hang one under the other from the bone that holds them. Nodes named `hair_ball_<n>` are balls that hair stays out of, as wide as their scale. The engine finds both when it makes the model (`scene::AddHair`), whatever game or level it is for.

**One simulation, whatever moves the body.** `scene::MoveHair` runs once a frame, after clips, ragdolls, bodies and the drawing between steps, just before world transforms are computed. So the same hair follows a walk, a fall, a corpse, and a head that a shot took off. Each link:

- falls, and slows in the air and past the link above it;
- feels a fifth of its holder's movement and is carried by the rest: a run shakes a head harder than gravity pulls, and a ponytail that felt it all stood on end;
- keeps its length;
- goes a little of the way back to its rest, less towards the tip;
- bends only so far from the link above it, least at the scalp, or a head thrown about folds it back on itself;
- stays out of the balls and above the floor, and rubs on them.

It moves in steps of 1/120 s, between where the head was and where it is, so that a slow frame looks as a fast one.

- **At rest, no ball pushes.** Hair may come as near a ball as it was when it was made.
- **Put elsewhere at once** (a saved game, a cut-scene), it starts from rest and settles before it is seen.
- **Still for half a second,** it is left alone until what holds it moves.

**Not part of the body.** Ragdolls and saved corpses leave hair's nodes out, so a corpse saved before this still lies as it did.

**A head that is off** keeps its hair and no longer minds the chest it lay on; the body has none.

**Few bones, many locks.** The scripts (`scripts/hair_bones.py`) choose 22 of the nurse's and the maid's locks, spread over the head, and hang a chain of five or six bones along each. Every lock follows the two nearest, judged mostly by where it leaves the scalp: chosen by its tip, one from the crown followed a chain at the nape and rose off the head in a loop. A braid and a ponytail have one chain down the middle. The skin of the model does the rest, in the shadows and the reflections too.

**Grown for a head held straight.** ADR-0230 grew locks for a bowed head. That shape stood out stiffly once a head came up; gravity finds the way down now, so `"hangs"` is straight down, and hair keeps little of its shape.

**The other five** have locks now: the maid's a bob, the guest's drawn back to her braid with a few wisps loose, and short hair, combed and thinning, for the butler, the cook and the groundskeeper. Short hair has no bones: it lies on the scalp.

## Alternatives

- **Hair in the physics engine:** Jolt has soft bodies and a GPU hair of its own. Its bodies would push and be pushed, would need their own saves, and would cost more, for something nobody touches.
- **Every lock on its own:** some 300 chains for each of the dead, where 22 cannot be told from them.
- **Swinging clips:** the same swing each time, and none in a fall.

## Consequences

- The nurse's skeleton has 186 bones instead of 54, the maid's 164 and the guest's 101. Clips do not move the new ones, and cost no more; each costs a matrix a frame for the skin.
- Hair passes through arms and hands: they have no balls.
- **Tested:** a lock hangs at its length and out of the skull, on a head either way up; it comes late and swings past; it lies on the floor; it is left alone when still; long and short frames keep its length; it does not fold back on itself when thrown about; a head cut off ignores where the chest was.
