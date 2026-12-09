# ADR-0197: Colour grading

- **Status:** Accepted
- **Date:** 2026-12-09
- **Amends:** ADR-0048 (the output pass grades after the tone map), ADR-0063 (a place scales the grain and vignette)

## Context

Step 31.5 of the manor's feel (`docs/proposals/manor-feel.md`). The plan wants:
- a 3D colour table after the tone map, for SDR and HDR10;
- one grade per zone, blended at doorways;
- the house's mood shifting the grade: less colour, colder, when it is awake;
- a tool to compare before and after from fixed viewpoints;
- the grain, vignette and black level tuned for the manor.

Until now the image went from the tone map straight to the display: the manor's colour was only its lights and materials. Step 31.6 changes those; this step gives the engine the grade they are seen through.

## Decision

**A grade is a colourist's controls** (`renderer::ColorGrade`), on the display's colours after the tone map, linear Rec. 709 from 0 to 1. In order:
- white balance: `temperature` (-1 warmer to 1 colder) and `tint` (magenta to green), at the same brightness;
- `lift`, `gamma` and `gain` per channel, on the gamma-encoded image;
- `contrast` about the encoded mid-grey;
- `saturation`, from 0 (grey);
- `keepWarm`: how much bright warm light, a hue from orange to yellow, coloured and bright, is spared the saturation and the white balance. A flame and its pool stay warm in a cold grade; a wall it lights dimly goes cold with the room. The brightness test came from the first pictures: without it, every candle-lit surface counted as warm, and the rooms, lit by nothing but candles, stayed orange.
- `shadows` and `highlights`, multipliers: split toning;
- `black`, the level of black in linear light;
- `grain` and `vignette`, which scale the player's settings.

Every default changes nothing. Grades blend field by field (`Lerp`).

**Baked on the GPU** (`ColorGradeTable`, `shaders/ColorGrade.slang`): a compute pass writes a 32³ table, rgba16f, of the graded colour at each gamma-encoded place; a second pass applies the overlay to what the first gives. It bakes only when a grade changes. The output pass looks the tone-mapped colour up, encoded, between the entries, then adds the grain and spreads HDR10's highlights from the graded image, so one grade holds in SDR and HDR. `ColorGrade.cpp` is the CPU twin, for the tests.

**Where the camera is** (`scene::ColorGradeVolume`, a level entity's `grade`):
- a volume is a box, the entity's unit cube, or `everywhere`;
- `ColorGradeWeight`: a box weighs 1 deeper inside than half its `blend` (metres), 0 farther out than half of it, smoothly between, half at a face. Two rooms whose boxes meet at a doorway are half and half there.
- `BlendColorGrades`: the everywhere grades blend by weight, then the boxes' come over them by theirs, those that overlap shared out by weight;
- an `overlay` volume is blended among the overlays only, over no grade, and applied after the place's grade: a mood's;
- `weight` scales a volume, for a game to fade it.

`ExtractScene` puts the camera's grade and overlay in `SceneView::grade` and `gradeOverlay`. The editor has the component (inspector, "Colour grade volume" in the create menu, boxes drawn).

**The house's mood:** a level entity tagged `"kind": "house_grade"` with a grade overlay is faded in over 8 s (`UpdateHouseGrades`) once the house's mood reaches its `needs` (awake by default), and out as it sleeps again or she dies.

**Comparing:** `renderer.color_grading false` shows the image ungraded. `compare_grades.py` (content scripts) captures the same viewpoints both ways with `capture_stations.py`, one per map room or from a file, and lays each pair side by side, with a sheet.

**In the manor** (`place_grades.py`, content scripts, folder "Grades"), first grades:
- the house, everywhere: a little colder and greener, saturation 0.78, warm light kept, green-black shadows, grain ×1.3, vignette ×1.3;
- one grade per wing on each map room's box, blending over 1 m: the hall and the formal rooms (oxblood shadows), the servants' wing (yellow highlights, green), the upper floor (pale, cold, low contrast), the cellars (green), the chapel, tunnel and boathouse (cold blue-black), outside (a cold night);
- the house awake: colder, saturation ×0.78 again.

Step 31.6 tunes them with the palette.

## Measured

- **Before and after** (`compare_grades.py`, the hall, kitchen, master bedroom, wine cellar, chapel and front court): the flames and the pools beside them stay warm; the candle-lit walls lose their orange to a muted brown; black stays black.
- **The first black levels** (0.006 in linear light) showed as a grey haze in the chapel: 0.006 is about 1/14 of white once encoded. They are a quarter of that now, and the field says so.
- **The wings barely differ yet:** a grade can only turn the light there is, and the manor is lit by candles alone. The kitchen's sick yellow and the upper floor's cold need the palette's lights (31.6).
- **Tests:** 9 unit tests of the grade (identity, grey, keep warm with a flame and a dim wall, colder, split toning, black level, contrast, lerp), 3 of the blend (the weight at a face, two rooms at a doorway over the level's grade, an overlay by its weight), the level file's round trip, the house's grade over its moods; a GPU test that grades, overlays, moves the grade each frame and turns grading off without a validation error or a new pipeline.

## Consequences

- **Grading costs one 3D texture sample per pixel** in the output pass, and a 32³ bake on the frames where the grade changes (walking through a doorway, the house's mood fading).
- **A grade cannot make a room's light cold that has no cold light in it:** it is the frame, not the picture. The palette (31.6) does the rest.
- **The overlay is a weighted average of overlays, not a stack:** two moods at full weight give their average. The manor has one.
- **Photo mode and recordings are graded**, as the player sees them.

## Alternatives

- **The grade's maths in the output pass, no table:** every pixel would pay for every control; the table costs the same whatever a grade does, and could hold a colourist's `.cube` later.
- **A table per zone, blended in the output pass:** two or more 3D samples per pixel, and a texture per zone; blending the controls on the CPU and baking one table when they change costs nothing per pixel.
- **Grading before the tone map, in light:** the controls would act differently on every exposure, and HDR10 would need its own grade.
- **The house's mood as a second set of grades per zone:** twice the content for one idea, "the house is awake", which one overlay says everywhere.
