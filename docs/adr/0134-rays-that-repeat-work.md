# ADR-0134: Rays that repeat work: anchor rays that see only walls, a shader per number of bounces

- **Status:** Accepted
- **Date:** 2026-11-29

## Context

Step 23.2 of Phase 23 (`docs/proposals/gpu-performance.md`). ADR-0133 counted the radiance cache's anchor rays (`SeesAnchor` in `FindCell`, ADR-0040): nearly every lookup traces one, about 3 million a frame on High at 1080p. The proposal planned to skip the ray when the point is near the anchor or its cell was already checked on the same path, and to make the indirect light's settings specialization constants, so that the compiler unrolls the bounce loop.

Before changing either, a build that traced no anchor ray at all (wrong, it leaks light through walls) gave the most that cutting them could save, three launches each, frame and Reflections in ms:

| | Main | No anchor rays |
|---|---|---|
| High, start room | 9.39 and 9.73 | 10.03 |
| High, loading floor | 13.06 and 12.74; Reflections 2.09 and 2.03 | 12.56; Reflections 1.62 |
| Ultra, start room | 13.56 and 13.35 | 13.09 |
| Ultra, loading floor | 16.04 and 16.31; Reflections 2.40 and 2.51 | 15.10; Reflections 1.70 |

Main was measured twice, by accident: the two agree within the launches' spread. The anchor rays cost nothing measurable in the start room, and on the loading floor most of what they cost is in the reflections, whose rough rays look up the cache on the wet floor.

## Decision

- **Anchor rays see only walls.** `SeesAnchor` traced with the shadow mask, which holds particles, and ran the alpha test: smoke between a point and its cell's anchor sent the point to the cell's second variant, and every anchor ray ran the particles' intersection. It now traces only what casts shadows (`kMaskShadow`), every triangle as opaque, without procedural primitives. A grate between a point and its anchor now splits the cell in two, each with its own light, which cannot carry light through a wall.
- **Every lookup still tests its anchor.** Testing one lookup in eight in a cell no wall had been seen to split, and every one once a test failed, leaks: in the thin-wall test (`NoLightLeaksThroughAThinWall`), the dark room's brightest pixel was 0.27 after 8 frames instead of 0, and still 0.0001 after 200. Light read through the wall before a test finds the split stays in the denoiser's history. It leaked as much when the cache update, the only pass that stores light, tested every lookup. The proposal's own rules would not pay: few points of a flat surface lie near its cell's anchor, and a path never looks up the same cell twice.
- **One indirect light shader per number of bounces.** `GiTrace0.slang` to `GiTrace3.slang` define `DAI_GI_BOUNCES` and include the pass (`GiTrace.slangh`), so slangc unrolls the bounce loop and drops what that number never runs; `GiBounces()` is the define. The four pipelines are made at startup, as pipeline creation locks once a level has loaded (ADR-0052), and the pass binds the one of `renderer.gi_bounces`. The other passes never read it. The bounces' byte of `GiPushConstants::counts` stays, unread.
- **Not a specialization constant.** Built first, it left the loop to the driver: the driver's statistics (`renderer.log_pipeline_statistics`) gave the one-bounce pipeline 80 registers and 132 KB of code, against 72 and 120 KB for the same shader compiled with the number, and High's indirect light on the loading floor took 2.31 ms against 2.01 for the number written in. The RHI's support for them went with it.

## Measurements

RTX 3090, driver 621.01, `scripts/profile_gpu.py`, three launches each, main (c665111) and this step measured the same evening. Frame in ms, mean and in brackets the launches' lowest and highest:

| Preset | Start room | Loading floor | Workshop |
|---|---|---|---|
| Low, main | 3.17 (3.06–3.34) | 3.88 (3.76–4.04) | 3.70 (3.47–4.15) |
| Low, 23.2 | 3.21 (3.17–3.27) | 3.83 (3.81–3.85) | 3.47 (3.46–3.49) |
| Medium, main | 4.71 (4.52–4.84) | 6.16 (6.02–6.29) | 5.35 (5.33–5.36) |
| Medium, 23.2 | 4.55 (4.52–4.61) | 5.58 (5.53–5.62) | 5.11 (4.98–5.19) |
| High, main | 9.75 (9.58–9.84) | 14.43 (12.91–15.44) | 11.66 (11.20–12.33) |
| High, 23.2 | 9.56 (9.36–9.81) | 12.10 (11.65–12.46) | 11.51 (10.90–12.71) |
| Ultra, main | 13.04 (12.74–13.18) | 16.15 (15.91–16.54) | 14.13 (14.10–14.15) |
| Ultra, 23.2 | 13.31 (13.28–13.39) | 15.86 (15.77–15.96) | 14.11 (13.81–14.39) |

The groups that changed:

| Group | Main: start / floor / workshop | 23.2 |
|---|---|---|
| Medium, Indirect light | 0.61 / 0.89 / 0.78 | 0.48 / 0.62 / 0.66 |
| High, Indirect light | 1.84 / 3.34 / 2.96 | 1.66 / 2.26 / 2.37 |
| High, Reflections | 0.51 / 2.26 / 0.64 | 0.43 / 1.92 / 0.65 |
| Ultra, Indirect light | 3.62 / 5.96 / 4.70 | 3.89 / 5.75 / 4.83 |
| Ultra, Reflections | 0.91 / 2.47 / 1.19 | 0.90 / 2.38 / 1.08 |

- **Medium and High's indirect light** is what one bounce gains: 0.1 to 0.3 ms on Medium, 0.2 to 1.1 ms on High, beyond the launches' spread at every place but High's start room. High's frame on the loading floor is 12.10 ms, against the phase's target of 11.5 after 23.4. Main's 14.43 there is one slow launch (15.44) among three; its indirect light, 2.91 to 3.55 ms, is above every 23.2 launch either way.
- **Ultra's two bounces** gain nothing beyond the spread: the two- and three-bounce shaders are the same size, 149 KB, so slangc does not unroll a loop of two that holds a trace.
- **Low**, no bounce, reads the cache where its ray hits: 0.02 to 0.05 ms.
- **Reflections**, from the anchor rays: 0.34 ms on High on the loading floor, less elsewhere, within the spread on Ultra.
- **The image:** the anchor rays only change which variant of a cell a point behind smoke or a grate takes. The thin-wall test, and the indirect light against the path tracer in the Cornell box, its bounces (0 to 3) and the dark corridor, pass as before.

## Consequences

- The frame on High saves about 0.2 to 1 ms where the indirect light costs most, and Medium 0.2 to 0.6 ms; Ultra and Low about what they cost before.
- Four indirect light pipelines are made at startup instead of one, about 0.6 s each without the pipeline cache, which keeps them after the first launch.
- A setting the indirect light reads in a loop can become a shader per value the same way; one more `GiTrace` file per value.
- Anchor rays still trace on every lookup. Cutting them without leaking needs a test that knows the lookup's point is on the anchor's side, which 23.2 did not find.

## Alternatives considered

- **Sampling the anchor test** (one in eight in whole cells, every lookup once split): leaks, above.
- **Sampling only in the passes that read the cache**, with the cache update testing every lookup: leaks as much.
- **The proposal's rules** (near the anchor, same cell on the same path): too few rays to pay.
- **Specialization constants:** above.
- **Unrolling Ultra's two bounces by hand** (`[ForceUnroll]`): not tried; it would hold two traces' state at once, and the register count is where the gain came from.
