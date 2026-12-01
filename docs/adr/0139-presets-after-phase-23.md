# ADR-0139: The presets after Phase 23

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Step 23.7 of `docs/proposals/gpu-performance.md`, the last of Phase 23, run as part of the manor's step 27.0. With the frame measured again, the presets are balanced again. The plan made it the owner's decision; under the manor's mandate (`docs/proposals/manor.md`), the choice is made here and recorded. The plan offered three ways:
- High traces every other pixel's indirect light: about 1.2 ms when the plan was written.
- High and Ultra at 77 to 85% of the resolution.
- Keep both, and spend the time on the manor's lights.

**What Phase 23 changed:**
- High's indirect light now takes 0.8 to 1.1 ms (ADR-0137), so halving its pixels would save about 0.4 ms, not 1.2.
- The radiance cache, read where it writes, is as close to the path tracer as a lit bounce in the test rooms (ADR-0137).
- Ultra's second lit bounce costs up to 1 ms (ADR-0138) and changes no FLIP that the tests measure beyond the noise: 0.123 against 0.125 in the Cornell box, 0.208 against 0.205 in the mirror room.

## Decision

- **High is kept as it is.** Its image is the one the engine is tuned for, and the time saved goes to the manor's lights (step 27.4: candles, lamps, lightning).
- **Ultra loses its second lit bounce.** It keeps four rays where a surface comes into view, reflections up to roughness 0.9 and the finer fog.
- **Low and Medium are kept.** Their indirect light comes from the cache alone, which the fix in ADR-0137 made as good as a bounce in the tests, at no cost.
- **The full resolution stays the default** on High and Ultra. Dynamic resolution still lowers it when the frame rate needs it.
- **The first launch's automatic choice** uses each preset's new share of High's frame time:

  | | start room | loading floor | share of High |
  |---|---|---|---|
  | Low | 3.06 ms | 3.69 ms | 0.36 |
  | Medium | 4.42 ms | 5.27 ms | 0.52 |
  | High | 7.90 ms | 10.73 ms | 1.0 |
  | Ultra | 9.70 ms | 11.60 ms | 1.15 |

  Measured with `scripts/profile_gpu.py`, two launches each at 1080p on an RTX 3090.
  - **The shares moved up** (Low from 0.28, Medium from 0.43, Ultra from 1.1) because High got cheaper, while Low and Medium were not touched by Phase 23.
  - **The choice on this machine:** Ultra at 60 fps, as before.

## Consequences

- **The factory at 1080p on an RTX 3090, against the start of Phase 23** (ADR-0133, at main 26cf128):
  - **High:** 7.9 / 10.7 / 8.9 ms (start, loading floor, workshop), against 9.7 / 13.1–13.5 / 11.2–11.4. The plan's target of 10.5 ms on the loading floor is within this run's spread (9.9 to 11.5), not under it.
  - **Ultra:** 9.7 / 11.6 / 9.9 ms, against 12.8 / 15.9–16.4 / 14.3–14.5, under the plan's 13.5.
- **Phase 23 is done.**
