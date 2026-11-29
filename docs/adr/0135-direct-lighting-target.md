# ADR-0135: Direct lighting: a cheaper target for resampling

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 23.3 of Phase 23 (`docs/proposals/gpu-performance.md`). Direct lighting (ReSTIR DI, ADR-0044) was High's largest group, about 3 ms everywhere. With `renderer.pass_times` on main (f7c3440), High's candidates took 1.17 to 1.27 ms, the spatial reuse 1.03 to 1.09, the lighting 0.32 to 0.47 and the temporal reuse 0.25 to 0.32. The proposal planned a packed surface for the spatial reuse's neighbours, the spatial reuse and the shading in one pass, and last frame's visibility instead of the final shadow ray.

Probes on High, loading floor and workshop, before any change:

- **The candidates' number** (`renderer.restir_candidates`): 1.22 ms with 8, 0.73 with 4, 0.36 with 1. About 0.12 ms a candidate, and 0.24 ms for the rest of the pass, its shadow ray included.
- **The candidates weighed by the light's luminance times the cosine** instead of the whole BSDF: 1.22 and 1.27 ms became 0.84 and 0.93. The BSDF was about 0.35 ms of the 0.85 that weighing eight candidates took; choosing and reaching each light the rest.
- **One spatial neighbour instead of three:** 1.03 and 1.09 ms became 0.45 and 0.42, about 0.3 ms a neighbour, which reads the neighbour's surface and evaluates the light and the BSDF three times.

## Decision

- **A cheaper target value for surfaces** (`TargetValue` in `Lights.slangh`). Resampling may weigh lights by any function that is positive wherever the light reaches, as the shading uses the whole BSDF and the reservoir's weight corrects for the difference; only the noise depends on how close the two are. For a surface, the target is now the base BSDF in luminance: Lambert and GGX with Schlick's Fresnel on the luminances of the diffuse color and of F0, Smith's visibility at its implicit 1/4, which needs no square root, and no clear coat, sheen or relief. Every ReSTIR pass uses it, so the candidates, the temporal and spatial reuse and the pairwise MIS weights stay consistent; the lights that reflections and glass draw at their hits use it too. The indirect light's bounce points, matte, and particles keep their own responses, unchanged.
- **Dropped, measured:** the face normal of the temporal reuse, spatial reuse and lighting read from the candidates' guides instead of four more depths (no change beyond the launches' spread); and the packed surface for the neighbours, one `uint4` per pixel written by the candidates (normal, base color, roughness, metalness), which took a neighbour's reads from five to three: once the target was cheaper, the spatial reuse took the same time with it, 0.66 to 0.73 ms, and the candidates 0.06 to 0.11 ms longer to write it.
- **Not done:** the spatial reuse and the lighting in one pass saves one read of the G-buffer, about 0.1 ms; last frame's visibility for the temporal sample would leave shadows behind the factory's moving zombies and flickering lamps, the risk 23.6 takes on for indirect light. Fewer neighbours (two, about 0.3 ms with the old target) trade quality for time: that is for the presets, step 23.7.

## Measurements

RTX 3090, driver 621.01, `scripts/profile_gpu.py`, three launches each; main is the profile of f7c3440 taken the same evening (ADR-0134's 23.2 build). Frame and direct lighting in ms, start room / loading floor / workshop:

| Preset | Frame, main | Frame, 23.3 | Direct lighting, main | Direct lighting, 23.3 |
|---|---|---|---|---|
| Low | 3.21 / 3.83 / 3.47 | 3.10 / 3.70 / 3.58 | 0.51 / 0.51 / 0.53 | 0.41 / 0.42 / 0.53 |
| Medium | 4.55 / 5.58 / 5.11 | 4.34 / 5.57 / 4.88 | 1.07 / 1.05 / 1.13 | 0.85 / 0.82 / 0.89 |
| High | 9.56 / 12.10 / 11.51 | 8.99 / 11.60 / 10.67 | 2.99 / 3.07 / 3.43 | 2.27 / 2.28 / 2.68 |
| Ultra | 13.31 / 15.86 / 14.11 | 12.44 / 14.75 / 13.35 | 3.13 / 2.84 / 3.20 | 2.39 / 2.17 / 2.54 |

High on the loading floor is three more launches (11.45 to 11.74 ms): in the full run one of the three took 13.59, the start room's slower state (ADR-0133). With pass times on High, the candidates took 0.93 to 1.06 ms and the spatial reuse 0.61 to 0.71, against 1.17 to 1.27 and 1.03 to 1.09.

**The image:** every FLIP score the renderer's tests record against the path tracer moved by less than 1% (the thousand lights 0.2285 to 0.2277, the emissive panel 0.1308 to 0.1313, the soft shadows 0.0385 both, the mirror room 0.2015 to 0.2014, the rough reflections 0.0177 both), and screenshots of the loading floor's wet floor and of the workshop at 16 times the brightness show the same noise as main's.

## Consequences

- Direct lighting costs 0.5 to 0.7 ms less on High and Ultra, 0.2 on Medium and 0.1 on Low. High on the loading floor is 11.60 ms, Ultra 14.75; Ultra in the start room and the workshop is under the phase's 13.5 ms.
- Surfaces with a clear coat or sheen are weighed without them: their highlights are found less often and may be noisier. No test or place in the factory showed it; the clear-coat materials of later levels should be checked.
- The proposal's other parts for 23.3 are written up here as measured and dropped, so that they are not tried again for the same reason.

## Alternatives considered

- **Light's luminance times the cosine** (the probe): cheaper still, but blind to highlights, which the wet floor needs.
- **The whole BSDF, unchanged:** the reference, 0.35 ms more in the candidates alone.
- **A packed surface, merged passes, reused visibility:** above.
