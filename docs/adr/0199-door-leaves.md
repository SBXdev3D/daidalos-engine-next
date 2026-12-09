# ADR-0199: Each leaf of a door used by its own hand

- **Status:** Accepted
- **Date:** 2026-12-09
- **Amends:** ADR-0170 (a pair's second leaf followed its first), ADR-0180 (where a door is used), ADR-0193 (the mark)

## Context

The owner's playtest:
- **The hand mark showed on the door frame after the door was opened.** A door used by hand offered two places: its doorway's middle, always, and its leaf while it stood open. With the leaf swung away, the doorway's middle (the frame, or the empty opening) took the mark. Doors were also left out of the sight test, so a mark could show through a wall.
- **A double door opened both leaves at once.** The owner wants each leaf to open on its own, with its own mark.

## Decision

- **A door is used at its leaf's handle,** four fifths of the way from its hinge to its free edge, where the leaf stands now: closed, opening or open. There is no longer a place at the doorway's middle. A door that rises or slides is still used at its middle.
- **The mark needs the handle in sight.** The ray from the eyes must reach within 0.2 m of the handle, which is the leaf's own face. A leaf swung back behind a jamb is out of sight and cannot be used from there.
- **Each leaf of a pair is a door of its own.** The second leaf (`door_leaf` in the level) becomes a `Door` with its first leaf's id. Once both are made, it takes the first's lock, key, card reader, closing and use by hand. Each leaf has its own mark (half the radius of a single door's, so the two don't overlap), opens on its own, and swings away from whoever opened it.
- What the pair shares:
  - **Key:** a key that unlocks one leaf unlocks both. It is thrown away when it has opened its last door, and a pair counts as one door.
  - **Seal:** a sequence seals or lets go both leaves, whichever one it names.
  - **The house:** it opens, closes and slams both leaves together (ADR-0195).
  - **The map** shows the pair once.
- **Each leaf** keeps its own navigation box (zombies pass where a leaf stands open), its own saved state and its own cinematic opening (the camera's way through its doorway).

## Measured

A scripted run (`input.script`, filmed) at the hall's double door to the dining room:
1. The mark is on the left leaf, by its knob. E opens only that leaf.
2. The right leaf keeps its own mark. E opens it.
3. Looking back, with both leaves swung behind the walls, there is no mark on the frame or in the opening.

CPU tests pass. GPU tests can't run on this PC (Epic overlay loader message).

## Consequences

- **Old saves** don't hold the second leaves: a pair loaded open from one has its second leaf closed.
- **To close a leaf** that swung behind a wall, the player must go through and see it.
