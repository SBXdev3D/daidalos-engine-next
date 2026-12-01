# ADR-0169: The detail pass

- **Status:** Accepted (the owner, 2026-12-01: merged as the base of the architecture pass, ADR-0170, which replaces its doors, staircase and box mouldings and keeps its props, fixtures and clutter)
- **Date:** 2026-12-01

## Context

The owner reviewed the vertical slice (ADR-0161) and accepted it, but said its rooms lack detail. They asked for the density of the Resident Evil remake's mansion and Resident Evil Village's castle, even at a cost in frame rate. The slice's rooms were still the grey box's shapes with four to six pieces of furniture each: plain stairs and doors, flat ceilings, lights without lamps, few small objects, nothing that tells what happened. Manor step 28.4 (`docs/proposals/manor.md`).

## Decision

`dress_detail.py` (scripts repo) runs inside `dress_slice.py`, after its first dressing. Everything it adds is in the "Slice" folder, so it runs again cleanly. It changes some of the grey box's own entities in place, the same way on every run.

**Scripted pieces:** `make_detail.py` writes them to `assets/Manor/Props/Detail/`, textured with the kit's sets:
- panelled doors, one for each door size the slice has (a double leaf for the front door). A door entity can be a model (ADR-0141), so they slide like the slabs they replace;
- the grand staircase's balustrades (turned balusters, a sloped handrail, a newel post), the landing's, and a red runner on the steps with brass rods;
- a marble fireplace with its firebox, grate and hearth; ceiling roses; two-candle brass sconces; picture lights;
- heavy drapes on a pole for the kit's windows; rugs with borders; a tablecloth; place settings and plates; rows of crocks and bottles for shelves; a plate rack; a rail of kitchen utensils; broken crockery.

**Poly Haven (CC0):** `fetch_props.py` now fetches 58 models, up from 14; textures are sized by the object (1024 pixels from 1 m, 512 from 0.3 m, 256 below):
- chandeliers, a grandfather clock, a mantel clock, a wall clock, an oil lamp, lanterns, a marble bust, Gothic statues;
- vases, a tea set, goblets, wine bottles, jugs, pots and pans, bowls, buckets, baskets, barrels, crates;
- side tables, a commode, a painted cabinet, a work table, stools, a dining chair, a suitcase, small frames, a hatchet, a broom, a masonry stove.

Models without a glTF on Poly Haven (its book sets) are skipped; `make_props.py`'s books stand in for them.

**Architecture:**
- an architrave round each doorway on its slice sides, with plinth blocks; a stone surround and entablature on the front door's court side;
- plaster coffers in the hall's 8 m ceiling, dark beams in the dining room's and the kitchen's, beams in the gallery;
- a string course round the hall at the landing's height, and a fascia under the landing;
- the stairs in dark wood;
- the pickup stands and the portraits' dial pedestals moulded, in wood or marble, with caps and plinths.

**Fixtures:**
- a chandelier or lantern hangs at every ceiling lamp, from a rose;
- sixteen sconces with lit candles, each with its light;
- the hall's and the dining room's fireplaces lit, with their light and the hall's sound;
- an oil lamp by the hall's fire and two in the kitchen;
- picture lights over the gallery's portraits, which are made small enough to hang over their dials;
- lanterns on brackets at the front door and on the house's front.

**Rooms:**

| Room | What it has |
|---|---|
| Hall | Busts on marble pedestals at the stairs' foot, a rug, armchairs at the fire round a table with a lamp and spectacles, the *Isle of the Dead* over the mantel, a grandfather clock, a hall table with a vase, a suitcase under the landing, vases on the cabinet |
| Dining room | A tablecloth and seven place settings, goblets, wine, a tea set; a commode with a candelabra under a small painting; a painted cabinet; a wall clock; the drapes |
| Corridor | Sconces, a clock, a chair, a small painting |
| Kitchen | A masonry stove under the soot, crocks and copper on the dresser, jars and bottles on the shelves, plate racks, a work table with a pan, a basket, a lamp and the utensils over it, a bucket, a broom, crates, a barrel |
| Pantry | Every shelf filled, two barrels, a crate with a basket and a candle |
| Court | Two Gothic statues, urns at the door, a stone step, four lanterns |

**Story:**
- blood where the hall's zombie fed, drips down the stairs' runner;
- in the dining room, a head chair knocked over, a dropped plate and broken crockery, blood on the floor and on the cloth;
- a trail of blood and a handprint from the dining room's door to the kitchen's;
- in the kitchen, a hatchet on the bloodied table and a stool knocked over;
- blood in the pantry; damp, grime and cobwebs.

**Collision:** props collide as boxes. With their own triangles, the slice's props cost 4.5 ms of CPU a frame:

| Measured (dining room, Low, native 1080p, dynamic resolution off) | Frame time |
|---|---|
| Without the slice's props | 8.6 ms |
| With the props, no collision | 8.9 to 9.7 ms |
| Props colliding as their meshes | 13.1 to 14.1 ms |

Physics, the zombies' walk mesh and Steam Audio's scene all took every baluster's and every carving's triangles. Now no prop collides as its mesh: `prop_boxes.py` gives each placed prop that stands in the way a massless body, a static box round its bounds (ADR-0083). The box turns and scales with the prop. Physics, navigation and sound take it as twelve triangles. The frame is back to 8.9 to 9.1 ms. The kit room's props get boxes the same way.

## Consequences

- **Measured:** on High, at native 1080p with dynamic resolution off (RTX 3090), the slice runs 74 to 111 FPS. The GPU takes 7.6 to 13 ms, the dining room being the dearest, with 940 to 1,420 draws. Before the pass, the same rooms ran into the 120 Hz cap.
- **Tested:** `BlocksTest.TheManorsLevelsFindEveryFile`. The dressed house, the kit room and the test room parse, and every model and texture they name is there.
- **Recorded:** the slice tour (ADR-0161) again, for the owner.
- **Collision is coarser:**
  - a chair's box fills the space between its legs, and the stairs' balustrades are thin walls up their sides;
  - the zombies walk round the boxes, and the player can't step between a chair's legs, as before.
- **Known limits:**
  - many-light fog stays blotchy where sconces crowd (ADR-0051);
  - the Gothic chairs are 2.27 m tall;
  - the hall's plaster ceiling shows the known firefly speckle;
  - the rest of the house is still grey box. Phase 29 dresses it at this density from the start.
