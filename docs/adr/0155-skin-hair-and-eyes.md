# ADR-0155: Skin, hair and eyes

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 27.1 (`docs/proposals/manor.md`): the characters' skin, hair and eyes, moved there from 24.3 because they change how the characters look, not how they play. Everything in the engine shaded as one layered BSDF (ADR-0056). The manor's people, made by MPFB2 (ADR-0143, ADR-0148), have one material for the body, one for both eyes (one texture holds the two eyeballs, irises included), and alpha-tested cards for hair, eyebrows and eyelashes. The plan asked for:
- skin with a subsurface approximation, kept within the ray-traced lighting;
- hair as alpha-tested cards with anisotropic highlights, dithered and smoothed by TAA;
- eyes with refraction and a wet highlight;
- a test head beside the path tracer's.

## Decision

**A material names how light behaves under it** in its glTF extras: `{"shading": "skin"}`, `"hair"` or `"eye"`, with what each kind needs (`"scatter"` in meters for skin; `"irises"`, `"irisRadius"` and `"irisDepth"` in texture coordinates for eyes).
- **In code:** `MaterialDesc::shading` (`Shading::Standard`, `Skin`, `Hair`, `Eye`), read by the importer and written back by the editor's material saver.
- **The G-buffer:** the layers target's fourth word, unused until now, holds the kind in two bits. Above them, hair's strand direction (octahedral, 12 bits a side) or skin's scatter distance (tenths of a millimeter).
- **The characters:** `tag_character_shading.py` in the scripts repo tags them. `characters.py` tags them whenever it writes a character: the body is skin; hair, eyebrows and eyelashes are hair; MPFB2's eye material is an eye, with its irises measured on its texture.

**Skin: the denoised diffuse light is blurred by a skin's profile** (`SkinScattering`, after Jimenez's separable subsurface scattering, 2015).
- **Where:** a pass across, then a pass down, between the denoiser and the composite. The diffuse light is per unit of diffuse color there, so the blur spreads light, not texture.
- **The profile:** d'Eon and Luebke's six Gaussians for skin (2007), red reaching farthest, scaled by the scatter distance (4 mm by default).
- **Distances:** measured between the pixels' points in the world, so the blur keeps its width in meters at every distance.
- **Its edges:** a tap that leaves the skin, or lies far in front of or behind it, takes the center's light, so nothing bleeds in from behind a head or out of it.
- **Kept within the ray-traced lighting:** every light, shadow and bounce is computed as before; only what reaches the skin is spread under it. It runs only on frames that show skin and are denoised.
- **Not done:** wrapped diffuse lighting. The blur already softens the terminator, and wrap would add light the path tracer doesn't have.

**Hair: two highlights stretched across the strands** (Kajiya and Kay, shifted as Scheuermann did).
- **The strands:** run along the cards' v (the bitangent).
- **The first lobe:** white and sharp, shifted towards the tips.
- **The second lobe:** broader, tinted by the hair's color (stored in the sheen's slot, which hair doesn't use), shifted towards the roots.
- **Normalization:** each lobe as a Phong lobe of its exponent, the exponent from the roughness.
- **Diffuse light:** Lambert's, from the cards' normal.
- **Edges:** the cards' alpha keeps each pixel with that probability, a different noise each frame, which temporal antialiasing averages into soft strands. Shadow rays keep the alpha cutoff.

**Eyes: a wet cornea over a deeper iris.**
- **Wet highlight:** a sharp clear coat (roughness 0.05) over the whole eye, unless the material has its own coat.
- **Refraction:** over an iris, the G-buffer reads the base color where the view, refracted by the cornea (index 1.376), meets the iris. The iris is a disc that lies deepest at its center (`irisDepth`).

**Rays see all three as standard surfaces.** Reflections, bounced light and the path tracer show them, and what the three add shows on screen, up close.

## Consequences

- **Tested on the GPU:**
  - **Skin:** a lit ball. As skin, 1.32 times the red light reaches past the terminator, red over green 1.33 there, and 1.000 of the light is kept.
  - **Hair:** a dark card's highlight is 88 × 18 pixels against a standard surface's 14 × 14.
  - **Eyes:** an iris seen from 45 degrees shifts 2.7 pixels from where the flat texture has it, and 0 head on.
  - **Material extras:** round-trip through the editor's saver.
  - **The rest:** all the renderer's tests pass.
- **Cost:** the skin passes take 0.10 ms at 1080p on an RTX 3090, with seven people in view in the test room.
- **The path tracer has no subsurface scattering,** so "beside the path tracer's" is a check of energy (the blur keeps it), not of the profile's shape.
- **Not in the editor's material panel yet:** the shading is set in the files. The panel keeps it when it saves.
- **Hair is still cut-out cards:** blended hair waits for 27.3's blended surfaces.
