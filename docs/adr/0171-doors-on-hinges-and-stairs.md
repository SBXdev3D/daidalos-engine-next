# ADR-0171: Doors on hinges, stairs, and the audit

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 28.5 (`docs/proposals/manor.md`), the first of the architecture pass (ADR-0170): the doors and the stairs put right through the whole house, and a check that keeps them right.

## Decision

**Doors** (`kit2/doors.py`, `manor_plan.py`):
- **Kinds:** single (a 1.10 by 2.30 m leaf of four panels), narrow, double (two leaves of 0.90 by 2.60 m), the front door (two of 1.20 by 2.90 m), and the cellars' plank doors, single and double, with iron straps and a ring.
- **A leaf** has stiles, rails, muntins, raised and fielded panels with their mouldings, and a brass knob on each face. Both faces are finished.
- **A frame** lines its doorway through the wall's 0.4 m: jamb and head linings, a threshold, and on each face a casing. The casing is an architrave on plinth blocks; a frieze and a cornice over a double door; stone round the front door on the court's side; none on bare masonry.
- **The fit:** a doorway is cut for its leaves, 3 mm of clearance round them, 10 mm over the floor and the 30 mm linings. The grey box cuts it, the kit makes the frame and the leaves, from the same numbers.

**Hinges** (`apps/sandbox/src/Factory.cpp`):
- A door with a `swing` tag (degrees) turns about the upright through its entity, where its model has its hinge. It opens away from who opens it, starting and stopping gently.
- A pair's second leaf is an entity tagged `door_leaf` with its door's id. It swings with it on its own hinge.
- Each leaf carries its kinematic box, its part of the navigation mesh and its acoustic mesh, as doors did.
- A door is used, heard and mapped at the middle of its doorway.
- A cinematic camera opens hinged doors that are not locked, so a tour goes through the house.
- Doors that rise or slide (the factory's) are unchanged.

**Stairs** (`kit2/stairs.py`):
- A flight lies exactly as its stairs block does, which stays under it, hidden (ADR-0170): the same steps, each tread's top where the block's is.
- **The grand staircase:** cut strings, treads with rounded nosings returned over them, a bracket under each, two turned balusters a tread, a moulded handrail between panelled newels, risers, a runner held by brass rods, spandrels down to the floor.
- **The others:** timber flights to the attic and the library's gallery, stone steps to the cellars.
- **Landings:** a balustrade of the same balusters, between newels, in place of each low wall, which stays as the hidden block that stops who walks.
- **Sides:** static boxes two treads long and as high as the handrail keep feet on the flight.

**The audit** (`audit_manor.py`), run by `build_manor.py` after the level is made:
- **Doors:** the doorway each wall leaves, measured on its blocks, against the leaves' own bounds as placed. Beside, over and under, the gap must be what a lining and its clearance take, within 1.5 mm; the frame must cover the doorway.
- **Stairs:** each flight starts on a floor and ends level with a floor or landing that touches its head; its model covers its block.
- **Props:** each rests on a floor or on furniture, or hangs on a wall or from a ceiling.

## Consequences

- **Found by the audit and fixed:**
  - the attic's staircase ran into the north wall. It now lands on the attic's floor a meter before it;
  - the hall's mantel vases stood half off the mantel's ends, the spectacles and a jug beyond their tables' edges;
  - the kitchen's broom was sunk 13 cm into the floor, a stool floated 11 cm over it;
  - the court's lanterns hung 20 cm under their brackets.
- **Tested:**
  - `BlocksTest.TheManorsDoorsFillTheirDoorways`: no leaf of the committed level leaves more than 34 mm beside or over it, or 12 mm under it. On the level before this step it fails with 100 mm over every door;
  - `BlocksTest.AHiddenBlockKeepsItsFlagInTheLevelFile`;
  - `BlocksTest.TheManorsLevelsFindEveryFile` now reads the kit's models.
- **Seen:** captures of the hall's double door shut and open, the landing's door, and the staircase from the hall and from its side.
- **Size:** 22 models, 293,000 triangles (the flights and balustrades 270,000), 30 MB.
- **Frame time:** the hall's two capture views read 6.5 and 7.5 ms of GPU on High in a 1280 by 720 window, against 7.1 and 7.7 ms before. Not a profile: within the noise of a capture.
- **Known limits:**
  - leaves swing through whoever stands behind them: a zombie is not pushed;
  - leaves have no hinges to show, since they swing both ways;
  - the doors and stairs are new joinery. Their wear comes with the kit's materials (28.6);
  - the slice's first dressing (wainscot and cornice boxes) still stands beside the new frames. 28.7 and 28.8 replace it;
  - what stands on a shelf inside a piece of furniture is not audited: the model's box hides its shelves.

## Alternatives

- **Leaves that swing one way, against a stop:** real, but the player would pull half the doors towards herself, through her own body. Leaves that swing both ways, hung in the middle of the wall's thickness, open away from her on either side.
- **One door entity for a pair:** its two leaves turn about different hinges, and each needs its own box for physics and sound.
- **The stairs block wrapped by the model, still drawn:** it needs no engine change, but anything of the block that shows through is the fault this step removes.
