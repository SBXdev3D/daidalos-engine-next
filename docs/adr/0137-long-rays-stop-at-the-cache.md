# ADR-0137: Long rays stop at the cache

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Step 23.5 of `docs/proposals/gpu-performance.md`, run as part of the manor's step 27.0. SHaRC's rule: a ray that travelled farther than a cell of the radiance cache reads the cache where it hits, rather than lighting the hit and bouncing on. Short rays, into corners and contacts, where the cells would show, keep their lit bounce. Estimated at 1.0 to 1.8 ms on High, more on Ultra's two bounces.

**How it was measured:** as in ADR-0136, main's build and the change were profiled in interleaved rounds, on High and Ultra at the plan's three places, with `scripts/profile_gpu.py --runs 1`, and the image was checked with the renderer's GPU tests against the path tracer, the dark corridor's above all.

## Decision

- **Rays that travel farther than a cell of the cache at their hit read the cache there** (`kLongRay` = 1 cell), in the indirect light's first ray and in each bounce after it.
- **A bug fixed on the way: reads from ray hits now land in the cell the cache wrote.**
  - **What was wrong:** reads of the cache at a ray's hit computed the point from the ray (origin plus distance). The update writes from the hit's vertices. On a wall that lies on a cells' border, as the corridor's and the test rooms' do, the two fall on either side, and the read found the neighbouring cell, empty or another surface's.
  - **The fix:** `HitPlaceOf` blends the hit's vertices, as `ShadeHit` does, without the material. Indirect light, the bounce's last ray and rough reflections use it.
  - **What it changed:** reading the cache with no bounce (Low and Medium) went from FLIP 0.164 to 0.130 in the Cornell box, 0.261 to 0.206 in the mirror room and 0.22 to 0.10 in the dark corridor: as close to the path tracer as one lit bounce there.
- **First measured as SHaRC has it, the rule broke the flashlight.**
  - **Speed:** High's indirect light went from 2.3 to 1.0 ms on the loading floor, Ultra's from 4.7 to 2.0.
  - **The image:** in the dark corridor, the cache lags the flashlight. The light the beam left after a turn rose from 0.36 to 0.45 (the test allows 0.42), and the bounce lagged 3 frames. Before the read was fixed, it was worse: no threshold up to 16 cells kept the corridor's FLIP under 0.13.
- **Leaving the flashlight out of the cache, and adding its light fresh at every read, was built and dropped.** FLIP 0.53 in the corridor: most of the flashlight's light there is bounced more than once, which only the cache holds.
- **What is kept: the cache knows which lights change.**
  - **The list:** each frame, `MeshPass::DynamicLightsIndex` lists up to 8 point and spot lights that change, with where they reach (position, range, cone).
    - **Carried lights** (`Light::moves`, set on the player's flashlight and the corridor's): first in the list.
    - **Lights that travel or turn** (more than 5 cm or about a degree in a frame): while they live.
    - **Lights switched on or off, or whose brightness jumps by a quarter, and the place a light jumped from:** for 16 frames.
    - **Not a change:** a candle's flicker. Its bounced light, averaged, is all the cache needs.
  - **Long rays and carried lights:** a long ray whose hit a carried light reaches is lit, as a short one is.
  - **The cache forgets faster:** its cells that any listed light reaches forget in about 2 frames instead of 8, and keep doing so for 16 frames after. The light a beam left fades, and a light switched off leaves less behind.
  - **First tried for every light that changes:** two beacons that turn over the loading floor, 28 m in reach, then kept most of its long rays lit. Only carried lights do so now.

## Consequences

- **Measured, interleaved against main** (medians of three rounds; start / floor / workshop):

  | | main | this step |
  |---|---|---|
  | High, indirect light | 1.67 / 2.18 / 1.92 ms | 0.80 / 1.12 / 1.07 ms |
  | Ultra, indirect light | 3.32 / 4.99 / 4.32 ms | 1.03 / 2.08 / 1.80 ms |
  | High, whole frame | 8.61 / 12.58 / 10.01 ms | 7.90 / 11.22 / 8.96 ms |
  | Ultra, whole frame | 12.30 / 14.49 / 13.16 ms | 9.71 / 11.98 / 12.27 ms |

  About 1 ms off indirect light on High and 2.3 to 2.9 ms on Ultra. The loading floor's whole frame varied by 1.2 ms between rounds of main alone, so the plan's 10.5 ms there is not shown met.
- **With the flashlight on** (one launch each, High): indirect light 1.83 / 2.07 / 1.85 ms against main's 1.77 / 2.21 / 2.00. Most of what is ahead lies in the beam's cone and range, which take no shadow into account, so most long rays there are still lit. A reach that ends where the beam grows faint would give some of the saving back; left for later.

- **The image:** all 158 renderer GPU tests pass.
  - **The dark corridor:** FLIP 0.105 (main 0.105), lag 1 frame (main 0), the light the beam left after a turn 0.33 (main 0.36), and with no bounce 0.103 (main 0.22).
  - **A light turned off:** 1.1% of its bounced light left after 30 frames (main 2.7%).
  - **Three tests whose premise changed are restated:**
    - **The bounce no longer beats the cache by 15%:** the cache, read where it wrote, is as close.
    - **Light candidates matter less:** fewer hits are lit. FLIP 0.141 with one, 0.126 with eight, where it was 0.173 to 0.131.
    - **The corridor's bounce is no longer far better than the cache.**
- **Later:** step 23.7 can weigh fewer bounces on High, now that the cache is read right.
