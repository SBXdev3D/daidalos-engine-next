# ADR-0198: The manor's palette

- **Status:** Accepted
- **Date:** 2026-12-09
- **Amends:** ADR-0197 (the manor's grades: greener, the safe rooms' own), ADR-0158 and ADR-0183 (the colours of the manor's lamps)

## Context

Step 31.6 of the manor's feel (`docs/proposals/manor-feel.md`), the content pass the grades of 31.5 are seen through. The proposal:
- the house is cold; only flames are warm;
- faded materials: gold to dull brass, red velvet to oxblood brown, whites to nicotine yellow;
- the house's own colour, a deep bruised red, used rarely;
- one kind of dread per wing, in its light and colour.

31.5's pictures showed why a grade alone could not do it: every room was lit by candles and warm lamps, so every wing came out the same muted brown.

## Decision

**`palette_manor.py`** (content scripts), run after the manor's builders and model makers. It sets values rather than scaling them, so it runs again cleanly, and `--check` lists what it would change.

**Faded materials,** by material name in every glTF under `assets/Manor` (134 models): the base colour factors over the textures, and the roughness of what lost its shine.
- gilt, gilt's inner, gold damask, brass: dull, tarnished brass, rougher;
- red velvet, red and rose damask, red blankets, the red cloths: oxblood brown;
- plaster, linen, cream paint, enamel, china, marble, tiles, white iron, dust sheets, cloths, white bricks, pages, paper: nicotine yellow;
- the cellars' stone, brick and earth: damp and greener.

**The upper floor's papers** (illness: pale and washed out), by room model: the portrait gallery's red damask, the master bedroom's rose, the upper corridor's green and the nursery's blue all go to a sick, pale grey. Materials are shared by name, so these changes are made per file.

**The lamps by wing:**

| Wing | Lamps | Colour |
|---|---|---|
| Servants' wing | servants' corridor, kitchen, pantry | sick yellow-green bulbs |
| Upper floor | portrait gallery, its picture lights, upper corridor | cold white |
| Cellars | boiler room | a green bulb |
| Hall and the formal rooms | unchanged | candle pools, the lure |
| Safe rooms | unchanged | warm: they stay safe |

**The house's colour** (editor folder "Palette"): three bruised red lights, rare and deep: behind the chapel's altar, at the tunnel's far end by the boathouse door, and at the dark end of the upper corridor. 7.5, 6 and 3 cd: under the 8 cd every lamp of the house keeps to (the owner's darkness).

**The grades of 31.5, tuned** (`place_grades.py`):
- **More green tint** in every grade: cooling orange light with the white balance alone tipped it to mauve;
- **a colder chapel**: temperature 0.5, saturation 0.45;
- **the safe rooms get their own grade**, a refuge: warm, nearly full colour, the flames kept, no extra grain or vignette.

## Measured

`compare_grades.py`, ungraded beside graded, and 31.5's graded images beside 31.6's:
- the kitchen: a sick green-yellow under its lamp, where it was brown;
- the portrait gallery and upper corridor: pale grey papers, washed out, where they were red;
- the hall and the bedroom: oxblood and black, with warm pools at the candles;
- the chapel: from orange to a dark, colder brown; not yet the blue-black of the brief;
- the house's red: plain ungraded; through the grade, a dull bruised pink at the altar and the tunnel's end. The grade takes most colour from everything that is not bright warm light, and the red with it.

## Consequences

- **The builders still write the old colours.** A model or a level rebuilt by its maker loses the palette until `palette_manor.py` runs again; the scripts' README says so.
- **Review on the HDR display** before merging, with 31.5 (the owner). To judge:
  - whether the house's red should show more (brighter lights, or the grade sparing it as it spares warm light);
  - the chapel's colour;
  - the strength of the green tint;
  - whether the safe rooms' warmth reads as a refuge.
- **Wallpaper water stains** come from the wear decals already on the walls (ADR-0176); none were added.

## Alternatives

- **Changing each maker's colours at the source:** a dozen scripts, some of which go through Blender, for one look; a pass over their output does it in one place.
- **Cold fill lights in every room:** they would light the rooms the owner wants dark. The cold comes from the grade and the lamps' colours instead.
- **A red that only shows when the house is hostile:** a fine idea for later; it would need the house's mood to drive lights, as it drives its grade.
