# ADR-0162: The east wing and the garden, with the dogs

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

Manor step 29.1 (`docs/proposals/manor.md`), the first of the whole house. The slice (ADR-0161 to ADR-0176) finished the hall, the west wing, the gallery and the court. East of the hall, the rooms had the plain shells of ADR-0175, blocks for furniture, and lamps with no fixture. The library and the two stairwells had no shell at all, and the garden was bare ground between grey walls. The dogs (ADR-0149) had only been seen in a test room.

The owner wants every room at the hall's finish: dense, old, used and abandoned, dark, with candlelight as pools.

## Decision

**Each room gets a shell of its own** from the plan and its style (`manor_plan.py`, `kit2/`):

- **the drawing room:** damask over painted joinery, a coffered ceiling, windows onto the court;
- **the east corridor:** a beamed ceiling, a runner on its floor;
- **the library:** two storeys of bookcases round the room, a gallery on columns along its west and north sides with steps up to it, tall windows over the gallery, a coffered ceiling 7.6 m up. Its books are drawn from one atlas of spines; each shelf is filled by a seeded script;
- **the study:** panelled to above a man's head, cases of books beside the conservatory's door, a fireplace back to back with the library's;
- **the conservatory:** glass on white iron, a low wall under tall windows, a lean-to roof of glass against the library;
- **the kennels:** bare stone, cobbles, beams, openings with bars and no glass, and five cages of iron bars along the north wall, three with their gates open;
- **the two stairwells** to the cellars: stone walls round their flights, and landings in the same stone.

**The garden is one model** (`kit2/exterior.py`): paths of worn paving with kerbs between beds of earth, a dry basin, piers and copings on its walls, two stone benches, a pergola over the cross path with one bay fallen, three dogs' graves, and the roofs and the chimney seen over its walls. The yard east of the house, which the study and the conservatory look onto, is part of it.

**Furniture the props did not have is made by script** (`kit2/furniture.py`, 30 models under `assets/Manor/Props/Made`): a desk, a library table and its reading lamp, a ladder for the cases, a globe, a lectern, piles of books and books thrown down, a piano and its stool, fire irons, plant pots and a staging for them, an urn, a garden table, a lamp post, straw, chains, bones and hooks for the kennels, and the clock of the study's puzzle. Those that stand in the way are static boxes (`prop_boxes.py`).

**The rooms are dressed** by `dress_east.py`, after the slice's own dressing: about 300 props, 97 decals and 37 lights in the nine places.

- Every light has a fixture: chandeliers, sconces, oil lamps, lanterns on brackets and on chains, lamp posts.
- Each room says what happened in it: tea left on the drawing room's table and a chair knocked over; books thrown down in the library; the study's desk as its owner left it; pots dead on the conservatory's staging; a keeper's table, a hatchet and blood in the kennels.
- The wear of ADR-0176 (cracks, torn paper, damp, stains) is laid in the east rooms by the same script as the slice's.
- Rain falls on the garden and on the yard, as on the court.

**What the player picks up lies on the furniture,** not on stands: rounds on a console, a first aid kit on the conservatory's table, the rifle on the library's mantel, the valve's handle in the kennels' end cage.

**The study's puzzle is a wall clock.** Its hand is the dial: it turns about the wall's axis, a twelfth of a turn at each press. A note under the library's reading lamp says the hour.

**The dogs:** three in the garden as one pack, two in the kennels, and one that comes through a window of the conservatory.

- A zombie with a `wakes` tag is asleep: not drawn and not updated. A sequence's event `wake <name>` wakes those that wait for the name. Each then stands where its `wakes_at` tag says, faces the player and comes.
- That window's glazing is a model of its own. The trigger's sequence hides it and shows a broken one, throws glass, plays three hits of glass and the stinger, shakes the camera, and wakes the dog.
- A save keeps whether such a zombie had woken.

**A tour** (`east_tour.sequence.json`, `make_east_tour.py`), 135 seconds: from the hall through the drawing room, the corridor, the library up to its gallery's height, the study and the conservatory, then a cut into the garden, whose doors stay locked, and into the kennels.

## Consequences

- **Seen:** captures of every room from 38 stations, and the tour, recorded on Ultra at 1080p as `build/recordings/east_wing_tour.mp4`. The window's trigger was played, with no key sent, from a start inside it: the sash breaks, and the player is hit from the window's side and from the dead man's. The dog itself does not show in those dark captures.
- **Tested:**
  - the level's audit passes (651 checks): every prop rests on something or hangs from something;
  - `BlocksTest.WhatSleepsInTheManorHasSomethingToWakeIt`: every `wakes` name is said by a sequence that one of the level's triggers plays, and none is said for nothing;
  - `BlocksTest.TheManorsLevelsFindEveryFile` loads the new models.
- **Not tested:** the wake itself has no unit test, since it needs a scene with a renderer. Loading a save made after the dog woke was not tried in play.
- **Size:** the made props are 1.7 MB, the library's shell 6.4 MB, a plain velvet set 12 MB, the books' atlas 3.7 MB. The level has 1,923 entities, 201 decals and 96 lights.
- **Found on the way:** Blender's exporter left a preview's source images beside the models (six files, 22 MB, in the made props; three older ones in the doors' and stairs' folders). No model named them. `make_kit2.py` now removes them.
- **The green and blue velvets are green and blue.** Their set's colour map is red, and a tint over it gave maroon: they now use a copy of the set with its colour taken out. The dining room's drapes changed with it.
- **Also found:** in the portrait gallery, the cap and the plinth of the rifle rounds' stand stood 2.3 m from it, inside the map's stand, in the level as merged. The dressing moved the stand after it had made them. It moves it first now, and a level built from nothing is the same as one dressed twice.
- **GPU time** (RTX 3090), logged over a hundred frames from the level's 600th, at native 1080p with dynamic resolution off:

  | Place | High | Ultra |
  |---|---|---|
  | Drawing room, from the hall's doors | 12.6, 14.8 ms | 18.2 ms |
  | Library, from its doors | 13.2 ms | 17.0 ms |
  | Study, from its door | 13.9 ms | 20.0 ms |
  | Conservatory, from the study's door | 10.5 ms | 13.6 ms |
  | Garden, from the conservatory's doors | 6.8 ms | 10.2 ms |
  | Kennels, along the aisle | 9.7 ms | 12.1 ms |
  | Hall, from the front door | 12.8 ms | |

  High holds 60 frames a second in every place. Ultra does not in the drawing room, the library and the study, as in the hall (ADR-0176): for the release's step (30.3). The hall reads as before.
- **Light:** the library's two chandeliers are 9 cd each. At 4 cd its upper cases were black. The kennels' two lanterns are 5 cd each, and a lantern burns in the end cage: without it the valve's handle there was not seen.
- **Known limits:**
  - the corner under the library's gallery, the west cages and the stairwells' lower flights are dark;
  - a picture hung on panelling must stand off it by the panelling's depth, or only its frame shows. The study's two do; the script does not check it;
  - the garden's paving and the roofs shine pale under the sky at a low angle. The paving's tint went from 0.62 to 0.17, since the paths lay like snow, and the garden's dressed stone (kerbs, copings, the basin, benches, urns) is a stained set where the front's is plain; the sheen at a low angle stays;
  - the garden's dead trees are the court's, with the kerbs of their pits;
  - the kennels' dogs walk the aisle: no cage holds one;
  - a player who stands still by the conservatory's window dies in about five seconds, between the dog and the dead man already there. For the balance step (30.2);
  - the tour's camera passes through who stands in its way.
