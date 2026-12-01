# ADR-0138: No screen reuse for bounces

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Step 23.6 of `docs/proposals/gpu-performance.md`, run as part of the manor's step 27.0: where an indirect or rough-reflection hit projects into last frame's G-buffer with a matching depth, read the light already computed there, as Lumen and AMD's GI-1.0 do. Estimated at 0.5 to 1.2 ms, with the risk of lagging behind lights that move or flicker; the factory has many failing lamps.

The estimate was made before step 23.5 (ADR-0137). Since then, a ray that travels farther than a cell of the radiance cache reads the cache where it hits. Only short rays, into corners and contacts, still light their hit and bounce on, plus the rays in the flashlight's reach.

## Decision

**The step is not built.** What it could save at most was measured first.

- **The bound:** screen reuse would replace the lit hits of short rays with a read of last frame's image, which costs about what a read of the cache does. A build where every ray reads the cache (`kLongRay` = 0) therefore saves at least as much as screen reuse could.
- **Measured against step 23.5,** interleaved, medians of two rounds (start / floor / workshop):

  | | step 23.5 | every ray reads the cache |
  |---|---|---|
  | High, indirect light | 0.76 / 1.08 / 0.93 ms | 0.67 / 0.92 / 0.88 ms |
  | Ultra, indirect light | 1.00 / 2.04 / 1.54 ms | 0.69 / 1.04 / 0.88 ms |

- **On High:** at most 0.05 to 0.16 ms, within the launches' noise, for a new pass, a copy of last frame's light and the lag the plan feared.
- **On Ultra:** up to 0.3 to 1.0 ms. That is the cost of Ultra's second lit bounce, which ADR-0137's tests show adds nothing measurable (FLIP 0.123 against 0.125 in the Cornell box, 0.208 against 0.205 in the mirror room). Whether Ultra keeps it is a preset choice, for step 23.7 (ADR-0139), not a reason to build screen reuse.

## Consequences

- No code changes. The lag behind failing lamps that screen reuse would bring is avoided.
- Step 23.7 weighs Ultra's second bounce.
- **If short rays ever cost more** (a scene of many small rooms, where most rays are short), the same bound measures it again first.
