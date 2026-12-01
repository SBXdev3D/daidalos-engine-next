# ADR-0172: Kit 2: room shells, worn materials and age

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 28.6 (`docs/proposals/manor.md`), the second of the architecture pass (ADR-0170): what a room's walls, floor and ceiling are made of and with, so that the entrance hall can be rebuilt (28.7).

The owner added, while the pass started: the manor must not look clean. It must look old, used, abandoned.

## Decision

**A room's shell** (`kit2/rooms.py`) is one model in the level's own space, made from the house's plan and the room's style (`manor_plan.ROOM_STYLES`). The room's blocks stay under it, hidden (ADR-0170).

**Walls are dressed in bands** (`kit2/walls.py`), each wall in its own frame, from the floor up:
- a skirting; a row of raised and fielded panels between stiles and rails; rails (dado, picture rail, string course);
- the field, a flat surface of paper, cut round the doorways and round the windows' arches;
- thin gilt mouldings that frame the paper into panels; flat boards; pilasters;
- a cornice under the ceiling, with dentils under its corona.

Doorways and windows interrupt what crosses them, and each keeps the room its casing takes. Mouldings of neighbouring walls run into the corner, where they meet as a mitre would.

**Windows** (`kit2/windows.py`): level or arched at the head, with reveals through the wall, a sill board on an apron, an architrave round the arch, a sash with glazing bars, and glass that rain runs down (ADR-0158). The plan lists them (`manor_plan.WINDOWS`); the grey box opens the wall, and the wall of the room outside, and shuts each opening with a thin hidden block of glass.

**Ceilings** (`kit2/ceilings.py`): flat, or coffered: beams both ways, a moulding round each coffer, a rose in its middle.

**Materials** (`kit2/materials.py`), chosen worn:
- from Poly Haven (CC0), which `fetch_kit_materials.py` now fetches beside ambientCG: worn oak for all the joinery, scuffed black and white marble tiles, flaking plaster, rusted iron;
- made by `make_kit_textures.py`:
  - a silk damask, tone on tone, so that each room's tint is its colour. Its pattern is drawn by the script: an ogee lattice, a palmette between scrolled leaves in each cell, repeated with a half drop;
  - the stair carpet, its borders across its width;
- brass and gilt are tarnished: darker and duller than polished metal;
- a set may span different lengths across and up (the oak is 1.0 by 0.5 m).

**Age** (`renderer/shaders/Age.slangh`): a material's `age`, from 0 to 1, in its glTF extras (`MaterialDesc::age`). The G-buffer's shader lays over the material:
- stains: broad blotches that darken and dull it, and a finer mottle that breaks up its texture's repeats;
- runs: streaks down upright faces, in groups;
- dust: on faces that look up, in drifts, greying the colour and hiding the shine, the coat and the metal.

The pattern is fixed to the object: its own space, moved by where it stands. Two copies of a model differ, and a door's stains swing with it. Rays' hits take the stains and the dust without the fine mottle and runs. Every material of the kit has an age; the factory's have none.

**The entrance hall** is the first room with a shell: marble tiles, an oak wainscot under gold damask in gilt frames, a string course level with the landing, two arched windows 5 m tall either side of the front door, a dentil cornice and a ceiling of twelve coffers. Its first dressing's boxes (wainscot, cornice, beams, kit windows) are gone. 28.7 finishes it.

## Consequences

- **Measured** (the hall, High, native 1080p, dynamic resolution off, RTX 3090): the G-buffer takes 0.86 to 0.91 ms with the age, 0.75 ms without. The frame's 14.7 ms does not move by more than its noise.
- **Tested:**
  - `PathTracerTest.AgeStainsUprightFacesAndDustsLevelOnes`: an old wall is 22% darker than a kept one, an old red floor loses 43% of its redness, and a slab turned with its light and camera shows the same pattern;
  - `GltfMaterialsTest.AgeLoadsBack`; the editor's material panel has the slider;
  - the level's audit (ADR-0171) passes with the shell and the windows.
- **Seen:** Blender's previews from inside the shell, and captures of the hall from six stations (`capture_stations.py`, which films a level from fixed cameras with no key pressed).
- **Size:** the kit is 172 MB, 49 MB more: six sets and the hall's shell (38,000 triangles).

**Not done of what the plan listed for this step.** Each comes when a room needs it, as the first kit's pieces did (ADR-0159):
- beamed and vaulted ceilings, columns, fireplaces with overmantels: 28.7 and 28.8;
- the other material sets (the plan said about 25; six are in): fetched with the rooms that use them, so that no unused texture is committed;
- an ornament sheet: dentils, roses and beads are modelled instead. Carved ornament is still open;
- damaged variants of pieces: the age is in the materials; breakage comes with each room's dressing;
- a test room showing every piece: the hall is the kit's proving room, and Blender's previews show each piece alone. The first kit's test room is unchanged.

## Alternatives

- **Dirt baked into each texture:** it repeats with the texture, every meter. The age layer never repeats, and one clean set serves every room.
- **Decals alone:** right for a stain that tells something; hundreds would be needed to age every wall.
- **Age in world space:** simpler, but it slides over anything that moves, and a door is the first thing a player watches move.
- **Walls from kit pieces of fixed length** (ADR-0159): see ADR-0170.
