# ADR-0175: The slice's other rooms, and a plain shell for every room

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

Manor step 28.8, second part (`docs/proposals/manor.md`). The owner approved the rebuilt hall (ADR-0173), found it not dark enough, and asked for its level of detail in the other rooms. The slice's five other rooms still had the first dressing: textured blocks, kit wall pieces and box mouldings. The house's other rooms were grey boxes, seen through every door the slice opens.

## Decision

**The slice's five rooms get shells of their own** (`manor_plan.ROOM_STYLES`, built by `kit2/rooms.py` as the hall's is):

| Room | Walls | Ceiling | Floor |
|---|---|---|---|
| Dining room | green damask over oak panels, gilt frames, picture rail, cornice | nine coffers with roses | worn boards |
| Servants' corridor | drab paint over black panels, picture rail, plain cornice | plaster ribs | worn boards |
| Kitchen | cream paint over white tiles, a plate rail | six beams over fourteen joists | tiles |
| Pantry | cream paint over boarded panels | two beams over joists | tiles |
| Portrait gallery | red damask over oak panels, picture rail, cornice | one coffer, gilt moulding | worn boards |

- **Windows** come from the plan, as the hall's do: two in the dining room onto the court, with green drapes, and one in the kitchen onto the night. Each has its pane, its visibility cell (ADR-0173) and the rain's sound.
- **Fireplaces:** the dining room's and the drawing room's are the kit's chimneypieces. Their fires burn on the grate, with a steady light before them.
- **Ceilings** gain a kind: beams one way, with or without joists across them.
- **New materials:** worn floorboards and a painted wall (Poly Haven, CC0); the damask in green, red, blue and rose; tiles; green velvet.
- **The first dressing of these rooms is retired:** their textured blocks, cut windows, box beams, ceiling roses and the dining room's box fireplace.

**Every other room that has no stairs in it gets a plain shell by its kind**, so that no grey box shows through a door:

- **painted** (the office, the east and upper corridors, the conservatory, the bathroom, the linen room): paint over black panels;
- **papered** (the drawing room, the study, the master bedroom): damask over oak panels, a picture rail and a cornice;
- **bare stone** (the kennels and the eight rooms below ground): the house's blocks, paler indoors, with beams where the room is wide.

The library, the nursery, the attic and the two stairwells wait for Phase 29: their galleries, flights and floor holes need shells of their own.

**The garden** has the house's stone on its walls and mud and dead leaves on its ground, until its own step.

**Darker, as the owner asked:**

- The ceiling lamps above ground give half the grey box's light. Below ground they keep it and hang lower: bare stone gives little back.
- The servants' corridor's sconces and lamp are far dimmer. Its walls stand a metre from them, so little light makes the same pool.
- The gallery's picture lights are halved, and its pedestals are wood: marble sparkled with noise under them.
- Paint and paper are darker.

**The drawing room's box hearth is gone.** Its full-size fire lit the room by its particles alone, which showed as speckle on every wall once the walls were dark.

## Consequences

- **Seen:** captures of the five rooms, of the drawing room, study, bedroom, upper corridor, cellar corridor, wine cellar, boiler room, chapel and boathouse, and of the garden.
- **Tested:** the level's audit passes (216 checks), and `BlocksTest`'s manor tests.
- **Size:** 23 room models, 203,000 triangles in all; the dining room's is 33,000. The kit is 258 MB, 37 MB more.
- **GPU time** at native 1080p, dynamic resolution off, one run each. The quality was Ultra, the setting saved on the owner's machine, and not High as first written here (found and corrected with ADR-0176, which measures both):

  | Place | Before (main) | Now |
  |---|---|---|
  | Hall, from the front door | 17.1 ms | 14.4 ms |
  | Court, from the gate | 9.3 ms | 11.2 ms |
  | Dining room | not measured | 15.4 ms |
  | Kitchen | not measured | 14.0 ms |

  The court pays for its width, the front and more rain. Why the hall gained is not looked into.
- **Known limits:**
  - the plain shells are a floor, walls and a ceiling. They have no windows and no furniture of their own: Phase 29 dresses them;
  - five rooms are still grey boxes;
  - the dining table's candles burn the cloth out to white from close by;
  - the conservatory is a painted room, not a glass house.
