# ADR-0158: Interior light

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 27.4 (`docs/proposals/manor.md`):
- candles and oil lamps that flicker, shaded lamps with their light profiles, a fireplace;
- moonlight through windows, with shafts in the fog;
- lightning through the windows: a directional light pulsed by a sequence cue, thunder delayed by distance, the flash lighting the fog and the rain;
- rain on window glass, as an animated normal map;
- a measurement of the light grid and ReSTIR with many small lights.

**Most of it was already in the engine:**
- flickering lights (ADR-0057);
- light profiles from IES files (ADR-0057);
- candle and fire effects whose emitter lights flicker (step 9.21);
- volumetric fog lit by every light (ADR-0051);
- rain as weather (step 9.23);
- lightning (step 9.23): bolts, a light it flashes, and thunder whose delay follows the distance at the speed of sound;
- sequence cues for a light and a sound, for a scripted flash.

**What was missing:**
- **Thunder was never heard:** the scene computed it, but no game played it (the factory has no storm, at the owner's wish, 9.24), and there was no thunder sound.
- **Rain didn't run down glass.**
- **The grey-box house had one kind of lamp,** on its ceilings.

**A first attempt duplicated the engine:** a new light pattern, "lightning", was written before the existing `Lightning` component was found, and was removed.

## Decision

- **Thunder:**
  - **The sound:** `make_ambience_sounds.py` in the scripts repo synthesizes three variations (`thunder_0` to `thunder_2.wav`), with fixed seeds: a soft crack, then three to five rolls of low rumble.
  - **The game:** the factory rules, which the manor shares, play each rumble the scene hands over, on the ambience bus, fainter from farther (100% near, 30% at 3 km and beyond).
- **Rain on glass** (`MaterialDesc::rain`, from the extras `{"rain": 0.8}`, kept by the editor's saver):
  - **No texture:** the glass pass draws the water from noise on the pane, in meters across it and down it.
  - **Still drops:** at most one to a 2 cm cell, swelling and drying in turns.
  - **Running drops:** in some 7 cm columns, a drop runs down at 6 to 18 cm a second, wobbling, with its thin trail above it.
  - **What water does:** each drop bends the pane's normal, and so its reflection, and shifts what is seen through it by a few pixels, as a lens of water would.
  - **Flat panes:** they keep only the still drops.
- **The house is lit** by `light_manor.py` in the scripts repo, which edits `Manor.level.json` in place and can run again:
  - **Candles:** five on a dining table, six on the chapel's altar, two candelabras, and one on the study's desk.
  - **Oil lamps:** the corridors' and the tunnel's ceiling lamps become warmer, with a flame's shallow flicker.
  - **Shaded lamps:** two reading lamps over the library's tables, spot lights through the `downlight.ies` profile.
  - **The fireplace:** a hearth in the drawing room, with its fire and its sound.
  - **Rooms lit by flames:** their ceiling lamps are turned down to 30%.
  - **The storm:** far beyond the front court, flashing the moon 40 times over, every 9 to 22 seconds; rain over the court, and its sound.
  - **Haze:** thin level fog (density 0.006), for the shafts.
- **Not yet:**
  - **Windows:** the grey box's walls have none, so moon shafts through windows and rain-streaked panes wait for the kit's walls (28.1) and the slice (28.3). The rain on glass is shown by its test until then.
  - **Scripted flashes:** a flash for a scare needs no new code: a sequence with a light cue and a sound cue.

## Consequences

- **Tested:**
  - **Rain on glass:** a pane before a striped wall changes 0.0031 of the image (mean luminance) wet against dry, and 0.0016 between two moments three seconds apart, where the dry pane doesn't change (`PathTracerTest.RainRunsDownWindowGlass`).
  - **Material extras:** `rain` round-trips.
  - **The rest:** every renderer test passes.
  - **A mistake caught by the tests:** the shader's material struct was padded with a `float3`, which std430 aligns to 16 bytes, so it no longer matched its C++ twin and glass read garbage. The mirror room's glass test failed until the padding was three floats.
- **Measured** on High at 1080p (RTX 3090):
  - **Small lights cost little:** direct lighting 2.47 ms in the dining room with its five candles, 2.08 ms in the chapel with its eight, against 2.08 ms in the entrance hall without candles. The light grid takes 0.06 ms.
  - **Whole frame:** 8.4 and 7.4 ms.
- **Seen:** captures of the dining table's candles and the drawing room's fire, which now lights the room.
