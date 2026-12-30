# ADR-0232: A head that bursts, and a dot to aim by

- **Status:** Accepted
- **Date:** 2026-12-30
- **Amends:** ADR-0147 (a head taken off is thrown), ADR-0185 (what a wound bleeds), ADR-0193 (no reticle without the sights), ADR-0231 (the hair of a head that is off)

## Context

Enough damage to a head took it off whole and threw it along the shot (ADR-0147), which looked like a ball knocked off a stand. The owner asked for the head to burst and for blood to stream out of the neck, as in the first Resident Evil, and for a small, discreet white dot to aim by: the manor drew nothing in the middle of the view without the sights (ADR-0193).

## Decision

**The head bursts.** Nothing of it is thrown as a piece. Where it was: a mist that opens at once and thins, a spray, drops, lumps of flesh and shards of skull, half of them up and half on the way the shot went. They fall, stain where they land, and lie there some 25 s. Its hair goes with it. Two of the wet hits are heard at once, one of them deep. Other parts still come off whole.

**The neck bleeds with a heart that fails.** For 6 s, blood leaves it in beats (`NeckJet`): each is weaker and later than the last, and blood wells between them. It follows the neck wherever the body goes, so it paints the floor as the body falls and lies. The body's pool spreads from the neck.

**The body stands a moment.** One on its feet, with both legs, reels for 1.1 s under its own blood before it goes limp; falling at once hid all of it. While it stands, the stream goes up more than the bowed neck points. One that crawls, leaps, climbs or lies falls at once, as before. No shot finds it while it stands. A game saved in that second loads it lying by its `die` clip, as saves from before ragdolls do.

**The neck and head are found among the bones that clips move.** A mesh of the model is named for the head too, and its node is at the feet: the first try burst there.

**A dot.** White, three units wide on the 1080-line canvas, four fifths opaque, with a faint dark edge so that it shows on white. It is there with a weapon out, and goes as the sights come up, in cut-scenes and at death. `manor.dot` turns it off. `manor.hip_reticle` still adds the ticks that spread with the aim.

## Alternatives

- **The head cut into pieces beforehand:** real pieces of that face, for six characters to cut again, seen for a tenth of a second behind the mist.
- **Thrown whole by weak weapons, burst by the rifle:** two outcomes to learn. The owner asked for one.

## Consequences

- `scene::KeepHairOfHead` has no user left in the games. It stays in the engine, with its test, for one that throws heads.
- The meshes of flesh and skull are made by `scripts/make_gore.py`.
- `manor.smoke.headshot` bursts the head of the test room's target. Its sequence no longer took the head off since the dead stoop: its shots now sweep down through where the head is.
