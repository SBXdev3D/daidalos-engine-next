# ADR-0170: The manor's architecture, modelled

- **Status:** Accepted (the owner, 2026-12-01)
- **Date:** 2026-12-01

## Context

After the detail pass (ADR-0169) the owner asked for more: walls, ceilings and doors with real detail, better textures, a finish close to Resident Evil Village's castle, and an end to badly placed parts ("doors with holes on top", the staircase). Then: the house must not look clean. It must look old, used, abandoned.

**What was wrong,** from captures of the hall, a door, the stairs and the landing, and from the scripts that made them:

- **Doors:** every doorway was cut 2.40 m high for a leaf 2.30 m high and 4 cm narrower than its doorway. No frame stood in the wall, so the next room's light showed through the slot. Doors slid sideways into their walls.
- **The staircase:** one stairs block, with a straight balustrade model set beside it. Balusters stood on nothing, the block's stepped side showed under the rail, and the landing was a bare slab.
- **Walls and ceilings:** flat blocks with one repeating texture. Mouldings were stacks of square boxes, with no curved profile and no bevel to catch the light.
- **Textures:** their resolution was not the weak point (1,000 to 2,000 texels a meter). The choices were: a "wallpaper" that is a stain pattern, one dark wood for panelling, doors, stairs, beams and tables, no gilding, no cloth, no wear.

The method was the limit: boxes covered with tiling textures. More dressing would not change it.

## Decision

**The architecture is modelled by Blender scripts.** This reverses ADR-0159's "no Blender, mouldings as boxes".
- `kit2/` in the scripts repository runs inside Blender (headless): profiles carried along paths with mitred corners, boards with eased edges, turned pieces, textures laid in meters along each piece's grain, normals weighted by face area.
- `make_kit2.py` runs it, then writes each material as the engine reads it: a set's three KTX2 textures from `Kit/Materials`, a tint, a surface (`kit2/materials.py`).
- With `--preview`, Blender also renders each model with the sets' source images, so a shape is judged in seconds, before the game shows it.

**A room's shell is drawn by models, over blocks that are not drawn.** This reverses ADR-0161's "walls stay the grey box's blocks, covered with sets".
- The grey box's blocks stay what feet, shots, zombies' paths and sound meet. A block marked `hidden` is not drawn in a game (`LevelBlock::hidden`); the editor draws it.
- The cost: such walls and stairs are no longer sized in the editor. The plan is their source.

**One plan.** `manor_plan.py` holds the rooms, doors, stairs and landings. The grey box, the kit and the audit read it, so a doorway, its frame and its leaves come from the same numbers.

**Doors swing on hinges** (ADR-0171), away from who opens them.

**An audit** (`audit_manor.py`, ADR-0171) measures the level as written: doors that fill their doorways, stairs that land, props that rest on something. `build_manor.py` makes the level and stops if it fails.

**The house is old.** Age is built into the kit, not added last: worn and stained sets, tarnished metal, a layer of dust and damp, damaged variants of pieces, and the dressing of an abandoned house. It comes with the kit's materials (28.6).

**The steps** (`docs/proposals/manor.md`):

| Step | What | ADR |
|---|---|---|
| 28.5 | Doors, stairs and the audit | 0171 |
| 28.6 | Kit 2: walls, ceilings, windows, fireplaces, the materials and their age | 0172 |
| 28.7 | The entrance hall rebuilt, then the owner's review | 0173 |
| 28.8 | The rest of the slice, the house's front and the court | 0174 |
| 28.9 | Finish: wear, clutter, measures, a new tour | 0175 |

Phase 29's rooms are then built with the kit from the start.

## Consequences

- **What to expect:** close to that castle in architecture, materials, light and density at play distance. Hand-sculpted carving seen close is where scripts fall short; CC0 scanned ornaments and statues cover part of it.
- **Original designs:** the level of finish is the target. Layouts and designs stay the project's own (`docs/proposals/manor.md`).
- **Blender is needed** to rebuild the kit (5.3 here, found by `find_blender`), not to build or run the game: the models are committed.
- **Size:** the repository grows with the kit's models and sets. 28.5 adds 30 MB.
- **The editor** shows hidden blocks over the models drawn in their place. A switch to hide them there comes when a room needs editing by hand.

## Alternatives

- **More dressing on the box rooms** (the detail pass again): it does not change what the walls, doors and stairs are.
- **Kit pieces of fixed length** (ADR-0159's 2 m walls): the house's walls come in lengths they don't fit, which is why 28.3 fell back to blocks. Shells are generated to each room's measure instead.
- **Geometry written by Python alone:** enough for boxes; bevels, weighted normals, booleans and baking are Blender's.
