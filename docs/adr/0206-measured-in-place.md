# ADR-0206: Measured in place

- **Status:** Accepted
- **Date:** 2026-12-24
- Step A2 of the roadmap: 33.1 of `docs/proposals/frame-performance.md`. Extends ADR-0015 and ADR-0168.

## Context

Five steps of the roadmap wait on knowing where the time goes. The proposal asked for a zone profiler; the engine already had Tracy and its zones (ADR-0015), and the GPU's times by pass (ADR-0133). What was missing is what neither gives: Tracy needs a build of its own and someone connected to it, the GPU's times were one average per launch, and nothing told which room a slow frame was in, or what loading spends its time on.

The frame log (ADR-0168) also put a frame's time on the row of the next one, beside the wrong work.

## Decision

- **The profiler's zones also sum their own time, in every build.** `DAI_PROFILE_SCOPE` feeds the `core::ZoneRecorder` of its thread, if one records. A zone's time leaves out that of the zones inside it, so the times of a frame add up to the frame.
- **The frame log has a column for each zone of the main thread and each group of passes on the GPU,** and each row's time is now that of its own frame.
- **`profile_flight.py` prints two more tables:** the GPU's groups by room, and what the slowest hundredth of the frames spent more on than the others, zone by zone. It runs on Linux as well.
- **Each level's loading ends with a line in the log** that says how long it took, and the longest zones of the main thread and of the workers, summed.
- **Waiting has its own zones,** `rhi::WaitForGpu`, `rhi::WaitForDisplay` and `rhi::Present`, so that a thread that waits is not taken for one that works.

## What it says so far

The house's loading on the cloud machine that builds the engine (4 cores, a software renderer, the smallest settings):

| | Seconds |
|---|---|
| Until the first frame is drawn | 50 |
| The three workers' work, of 151 they had | 110 |
| of it, transcoding KTX2 textures to the GPU's format | 90 |
| of it, the rest of reading and decoding images | 16 |
| The main thread, making mips and decoding images itself | 4.6 |

Most of the rest of the main thread's time is drawing the loading screen, and waiting. So F3's cooked assets should hold textures already in the GPU's format; the owner's machine has more cores and another disk, and has to confirm it.

**Not measured yet:** anything of a ray-tracing card. The tables of 33.1 (the hall, the dining room, the drawing room, the chapel, at 1440p on High) and the Nsight capture need one. One command makes the tables:

```
python scripts/profile_flight.py --sequences Manor/Sequences/hall_tour.sequence.json,Manor/Sequences/east_tour.sequence.json,Manor/Sequences/upper_tour.sequence.json,Manor/Sequences/cellar_tour.sequence.json
```

## Consequences

- A zone costs about 2.4 ns when nothing records and 76 when something does: nothing to a frame of a hundred zones.
- A zone is for a piece of work, not for each item of a loop.
- The GPU's times are of the last frame it finished, a few before the row they are on.
- Tracy stays, for what needs a timeline.

## Alternatives considered

- **Tracy alone:** it shows more, one frame at a time, to someone who sits at that machine.
- **Times that include the zones inside:** the outer ones always come first, and say nothing.
- **A tree of zones:** finer, and too much for a table; a name met under two parents is the same work.
