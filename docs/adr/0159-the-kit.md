# ADR-0159: The manor's kit

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 28.1 (`docs/proposals/manor.md`):
- the Blender scripts for the kit, and the trim sheets;
- materials from ambientCG, upgraded to KTX2;
- a test room showing every part.

The house is a grey box of coloured blocks (ADR-0141). The slice (28.3) needs:
- rooms of a Victorian manor: papered walls over a wood wainscot, mouldings, windows, floors of boards, marble, tiles and carpet, brick cellars;
- textures that hold up to a third-person camera close to a wall.

## Decision

**Materials:** nine sets from ambientCG, CC0, fetched and converted by `fetch_kit_materials.py` in the scripts repo into `assets/Manor/Kit/Materials`:
- wallpaper, plaster, dark wood, floorboards, marble, tiles, carpet, bricks, paving;
- each set is `_d` (colour), `_n` (OpenGL normals) and `_mr` (metalness and roughness) KTX2 at 2048, from the 2K archives;
- four sets also carry a height in alpha with its baked occlusion (ADR-0064): plaster, floorboards, tiles, bricks and paving;
- each set's tile (metres it spans) and relief are in `sets.json`, and its credits in `LICENSE.md`;
- the archives go to `build/downloads`, outside the repository, and only the four maps used are read from them.

**Blocks take a set** (`LevelBlock::material`, `tile`, `relief`):
- a grey-box block's metre-laid texture coordinates are divided by the tile, and its colour tints the set;
- floors, ceilings, plain walls, cellars and courts stay blocks, which the editor already places, sizes and walks on;
- the editor's inspector gets the three fields;
- `AssetLibrary::AddModel` now reads the image files of a model made in code, once: blocks share the textures.

**Modelled pieces for what blocks can't be:** walls with their dressing, windows and doorways (`make_kit.py`).
- **The four pieces:**
  - `wall`, 2 m: a dark-wood wainscot with raised panels up to a dado rail at 1 m, wallpaper above, a two-step plaster cornice and a skirting board;
  - `wall_window`, 2 m: the same around a window 1.2 m wide: architrave, sill, frame, glazing bars, and a pane of glass with rain (ADR-0158);
  - `wall_doorway`, 2 m: the same around a doorway 1.2 by 2.4 m with its architrave (the doors are the game's);
  - `wall_1m`, to fill.
- **Colourways:** green, burgundy and ochre: the wallpaper's tint.
- **Collision:** pieces collide (`.import.json`, ADR-0117).
- **Layout:** a piece stands on the floor, 3.6 m high like the grey box's storey, its room towards +Z.
- **Texture coordinates:** laid in metres as the blocks' are, so neighbouring pieces' textures run on.

**Two departures from the plan:**
- **No Blender:** the pieces are boxes and extruded profiles, written as glTF directly by Python, which is deterministic and needs nothing installed. Blender stays for what needs sculpting or a rig.
- **No baked trim sheets:** the mouldings (skirting, dado, cornice, architraves, sill) are modelled, a few boxes each. Close to a third-person camera, real profiles catch the light where a trim sheet is flat, and nothing has to be baked.

**The test room:** `KitRoom.level.json`, from `make_kit_room.py`. It has every piece and colourway, every set (the floor and ceiling as blocks, samples of the others, a brick pillar, a paved yard outside the window), lit as the house is: a lamp turned low, a candle, the moon, a storm and rain outside.

## Consequences

- **Tested:**
  - a block covered with a set takes its three textures from the level's folder, its tint and relief, and texture coordinates over the tile;
  - it keeps all of that through the level file;
  - every renderer test passes.
- **Seen:** a capture of the test room: the green wall's window with its bars onto the night, the panelled wainscot under the papered walls, the cornice, the floorboards, and the samples.
- **Size:** 93 MB of KTX2 in the repository, which already holds the factory's 575 MB.
- **Not yet:** stairs, balusters, fireplaces and ceiling roses as pieces. They come when the slice's rooms ask for them (28.2, 28.3).
