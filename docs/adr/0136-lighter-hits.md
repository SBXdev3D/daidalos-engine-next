# ADR-0136: Lighter hits, and the denoiser's tile

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 23.4 of `docs/proposals/gpu-performance.md`, run as the manor's step 27.0. The step had two parts, with these estimates:
- **A smaller vertex stream for shading ray hits:** 48 bytes of fp32 per vertex packed to about 16, positions from the acceleration structure (`VK_KHR_ray_tracing_position_fetch`). Estimated 0.2 to 0.5 ms.
- **A shared-memory tile for the denoiser's 1-pixel iteration,** deferred in ADR-0097. Estimated 0.2 to 0.3 ms.

**The baseline:** measured on main (0467bae), High on the loading floor took 11.26 ms, already under the 11.5 ms the plan set for after this step.

**How it was measured:**
- **The problem:** two profiles an hour apart differed by about 0.6 ms for the same build, the denoiser alone by 0.26 ms. Sessions can't be compared.
- **The method:** main's build was copied aside, and both builds were profiled in interleaved rounds (main, then the change, three times) on High and Ultra at the plan's three places, with `scripts/profile_gpu.py --runs 1`.

## Decision

- **The denoiser's tile is dropped.**
  - **What was built:** the 1-pixel iteration loaded the 12 by 12 texels its 8 by 8 group's taps reach into shared memory. A texel beyond the image kept the nearest one's light for the variance's blur, and no depth, so that no tap took it. A GPU test showed the same image to the bit.
  - **The measurement, interleaved against main:** High 1.52 / 1.78 / 1.63 ms against 1.53 / 1.78 / 1.64 (start, floor, workshop, medians); Ultra 1.84 / 1.66 / 1.60 against 1.57 / 1.74 / 1.64. No gain beyond the noise. The texture cache already serves the 25 reads of each texel.
  - **A false first reading:** it looked 0.2 to 0.4 ms faster against itself switched off, but the switch's branches made the "off" path slower than main.
  - The patch is kept outside the repository.
- **The packed vertex stream is not built.**
  - **The probe:** ray hits skipped loading the tangent, 16 of the 48 bytes, to see what the hit's vertex reads cost.
  - **On Ultra:** it saved 0.3 ms of indirect light in the start room and 0.6 ms in the workshop, where two bounces make twice the hits.
  - **Elsewhere:** nothing beyond the noise on High, nor in reflections or direct lighting.
  - Packing all of it would touch the rasterizer's vertex reads, skinning and every ray shader, for about as much again on Ultra only.
- **Instead, bounced light shades its hits without normal maps.**
  - **Which hits:** the bounces of indirect light and the radiance cache's update.
  - **What they skip:** reading the tangent, and sampling the normal map.
  - **Why it doesn't show:** a bounce's light is a blurred average of many hits, where a normal map can't be seen.
  - **Kept as they were:** reflections, glass and the path tracer keep normal maps.
  - **In code:** `ShadeHit` and `Interpolate` take a flag; the vertex's normal is used as it is.

## Consequences

- **Measured, interleaved against main** (medians of three rounds; start / floor / workshop):

  | | main | this step |
  |---|---|---|
  | High, indirect light | 1.67 / 2.37 / 2.50 ms | 1.49 / 2.51 / 1.87 ms |
  | High, radiance cache | 0.53 / 0.51 / 0.65 ms | 0.47 / 0.49 / 0.49 ms |
  | Ultra, indirect light | 3.22 / 5.82 / 4.27 ms | 3.27 / 5.23 / 4.15 ms |
  | High, whole frame | 8.72 / 12.31 / 10.38 ms | 8.34 / 11.16 / 9.40 ms |
  | Ultra, whole frame | 11.84 / 15.21 / 12.94 ms | 11.80 / 14.92 / 12.70 ms |

  About 0.2 to 0.6 ms off indirect light and the cache where it shows. The loading floor on High is within the noise.
- **The image:** all 158 renderer GPU tests pass, including the comparisons with the path tracer, which keeps normal maps.
- **Later:** the packed stream can come back if Ultra's two bounces matter again. The probe says what it would save.
