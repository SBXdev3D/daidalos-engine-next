# ADR-0157: Blended surfaces

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 27.3 (`docs/proposals/manor.md`): "a sorted forward pass for blended surfaces, lit by the same reservoirs", for the house's dirty and rain-streaked windows, lace curtains, cobwebs and smoke sheets.

**Until now** a glTF material with `alphaMode: BLEND` was drawn opaque, with a warning. The engine had:
- alpha-tested cards (hair, leaves);
- glass, drawn forward over the finished frame (ADR-0042);
- particles, blended in their own pass.

**Why not "the same reservoirs":** ReSTIR's reservoirs belong to the G-buffer's pixels, the surfaces behind a sheet. A light chosen for the wall behind a curtain is a fair guess for the curtain, but its weight is the wall's, and a sheet seen from the side has no pixel of its own in the G-buffer.

## Decision

- **Blended materials** (`MaterialDesc::blend`, from `alphaMode: BLEND`, and saved back as such by the editor, which gets a "Blended" checkbox):
  - leave the G-buffer;
  - are drawn by a forward pass after glass, over the finished frame, each pixel blended by its alpha (`Blended.slang`, `MeshPass::RecordBlended`);
  - have no depth target: like glass, they test the G-buffer's depth themselves, and write none.
- **Order:** draws are sorted farthest first, by the distance to the center of their bounds. Within a draw, triangles keep their order. A thin box drawn on both sides is two layers; the test's sheets are one-sided.
- **Lit as thin sheets,** which send what reaches either side of them both ways, as the particles' puffs are lit:
  - **Direct light:** two light samples per pixel, each chosen among candidates from the light grid as everywhere else, with a shadow ray. A sheet has no denoiser; temporal antialiasing averages the samples.
  - **Indirect light:** the indirect light of the surface behind the pixel, averaged over a cross of five pixels. For most of the house's uses that surface is close behind: a curtain before its window, a cobweb in its corner, grime on a pane.
  - **Fog and emission:** the fog in front of a sheet veils it, and its emission shows.
- **Rays don't see blended surfaces, and they cast no shadow,** as glass. A curtain's shadow, or a cobweb's, is left for later.
- **Not emissive lights:** a blended material's emission is seen, not sampled as a light.

## Consequences

- **Tested:** a far blue sheet and a near red one, each at alpha 0.5, before a green wall. Alone, the red sheet lets 50% of the wall through (0.021 of 0.043). Both let 25% through (0.011), and the near red one shows over the blue one (`PathTracerTest.BlendedSheetsShowOverTheFrameFarthestFirst`). The material's `BLEND` survives the editor's saver.
- **Cost:** only on frames with blended draws in view, for the pixels they cover: two shadow rays each.
- **Not yet:**
  - **Temporal antialiasing:** blended surfaces don't mark the reactive mask, so one that moves fast can trail.
  - **Content:** the house's blended surfaces come with its props (28.2): lace, cobwebs, grime and rain on windows, smoke sheets.
  - **Hair:** stays cut-out cards (ADR-0155). Sorting its strands would cost more than the dither does.
