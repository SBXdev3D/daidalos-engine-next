# ADR-0133: Seeing inside the GPU groups: pass times, cache counters, a profile script

- **Status:** Accepted
- **Date:** 2026-11-29

## Context

Step 23.1 of Phase 23 (`docs/proposals/gpu-performance.md`): before any shader is changed for speed, each later step needs to say which pass it changed and by how much, measured the same way each time. The developer tools and `renderer.log_gpu_times` showed one time per group of passes ("Direct lighting" was four passes), a frame could write 32 timestamps, and nothing counted the anchor rays (`SeesAnchor` in `FindCell`, ADR-0040) that step 23.2 means to cut.

Measuring for the proposal also showed two traps. The build copies `daidalos.cfg` beside the executable once and never refreshes it, and the copy in `build/windows-msvc` came from before the presets (ADR-0052): it set `renderer.reflections`, `renderer.reflection_roughness 0.6` and `renderer.indirect_light`, which every preset then kept, so Low measured 8 ms instead of 3.9. And the player's `user.cfg` there pins `renderer.render_scale 1.00`, which is not Low's or Medium's scale.

## Decision

- **Pass times, on request.** With `renderer.pass_times` (`Renderer::SetTimePasses`), the render graph writes a timestamp after every pass instead of after every run of passes of one group, and returns what it timed (`TimedPass`, a pass and its group). `Renderer::GpuTimes` stays one entry per run of a group, its time now the sum of its passes', and `Renderer::GpuPassTimes` gives the passes, empty without the setting. The developer tools open a group into its passes, and `renderer.log_gpu_times` logs them under their group. It is off by default: a timestamp between two passes keeps the second from overlapping the first, which cost 0.5 to 1.2 ms on Ultra in the start room (two launches each, 12.47 and 12.76 ms off, 13.30 and 13.64 ms on) and nothing beyond the launches' spread on High. A frame can now write 256 timestamps (`rhi::kMaxTimestamps`).
- **Cache counters, on request.** With `renderer.count_rays` (`Renderer::SetCountRays`), `FindCell` adds one per lookup, and one per anchor ray, to a small buffer, per pass: the cache update, the indirect light and the reflections. A pass clears it before the cache update, on whichever queue the update runs, and another copies it for the CPU after the reflections; `FrameStats` returns the counts once the GPU has finished that frame, the developer tools show them and the GPU times' log adds them. Each count is an atomic add, so counting slows the passes it counts: their times are read without it. Counts of frames still in flight when counting stops are dropped.
- **Settings files that fix a preset's setting are named.** After each config file loads, each setting the presets decide that it set is logged as a warning, once, with the file, and listed in the developer tools under the GPU times (`Application::PresetSettingsFromFiles`). The player's `user.cfg` is not listed: the options menu writes it, and shows Custom for it (ADR-0052).
- **`scripts/profile_gpu.py`** measures the frame as every step of the phase will: the Release sandbox at 1920 × 1080 in a window, no vsync, no dynamic resolution, no menu, no flashlight, each preset at its own render scale, at three places (`start` `0 1.6 -7 180 -5`, `floor` `0 1.6 -30 0 5`, `workshop` `40 1.6 -31 0 -5`), three launches each, 100 frames after 900. It keeps each launch's lines and prints a table per preset, each place's mean with the runs' lowest and highest. `--pass-times` and `--count-rays` add the breakdowns, `--extra` any setting to compare. It stops if the game warns that a settings file fixes a preset's setting. It runs a copy of `sandbox.exe` under another name, which a validation error on this machine needs.

## Measurements

RTX 3090, driver 621.01, the dressed factory on main plus this step; group times are the mean of three launches, with their lowest and highest.

| Preset | Start room | Loading floor | Workshop |
|---|---|---|---|
| Low (0.58) | 3.35 (3.16–3.70) ms | 3.91 (3.90–3.92) ms | 3.57 (3.48–3.72) ms |
| Medium (0.67) | 4.78 (4.72–4.88) ms | 6.02 (6.01–6.02) ms | 5.44 (5.33–5.56) ms |
| High | 10.51 (9.89–11.63) ms | 12.93 (12.73–13.14) ms | 11.57 (11.33–11.98) ms |
| Ultra | 13.09 (12.87–13.23) ms | 16.58 (15.94–17.07) ms | 14.36 (14.07–14.60) ms |

**The groups on High and Ultra** (start room / loading floor / workshop, means):

| Group | High | Ultra |
|---|---|---|
| Direct lighting | 3.31 / 3.18 / 3.18 | 3.16 / 2.80 / 3.26 |
| Indirect light | 2.11 / 3.04 / 2.92 | 3.55 / 6.30 / 4.93 |
| Reflections | 0.46 / 2.06 / 0.61 | 0.97 / 2.48 / 1.19 |
| Denoiser | 1.75 / 1.65 / 1.68 | 1.53 / 1.57 / 1.58 |
| Volumetric fog | 0.19 / 0.10 / 0.09 | 1.34 / 0.51 / 0.43 |
| G-buffer | 0.62 / 0.74 / 0.66 | 0.61 / 0.77 / 0.67 |
| Radiance cache | 0.51 / 0.48 / 0.57 | 0.46 / 0.47 / 0.51 |

**Inside the groups**, one launch on Ultra with `--pass-times` (start / floor / workshop):

| Pass | Time |
|---|---|
| ReSTIR candidates | 1.35 / 1.23 / 1.33 ms |
| ReSTIR spatial reuse | 1.23 / 1.02 / 1.08 ms |
| Lighting (shading) | 0.40 / 0.42 / 0.44 ms |
| ReSTIR temporal reuse | 0.32 / 0.28 / 0.28 ms |
| Reflections, trace | 0.61 / 2.19 / 0.87 ms |
| Reflections fill | 0.44 / 0.24 / 0.30 ms |
| Denoiser spatial filter | 0.91 / 1.07 / 0.94 ms |
| Denoiser temporal accumulation | 0.55 / 0.59 / 0.62 ms |
| Fog lighting | 1.26 / 0.45 / 0.39 ms |
| Radiance cache update | 0.45 / 0.44 / 0.47 ms |

In ADR-0102 the candidates took 0.80 ms and spatial reuse 1.00 ms: the light grid (ADR-0124) made the candidates the costlier of the two, since each one now finds a lamp that lights it and the pass traces its shadow ray.

**The radiance cache's counts per frame**, one launch each with `--count-rays`:

| Preset, place | Cache update | Indirect light | Reflections |
|---|---|---|---|
| High, start | 363 k lookups, 380 k anchor rays | 1.42 M, 1.48 M | 679 k, 666 k |
| High, floor | 518 k, 521 k | 2.07 M, 2.09 M | 203 k, 202 k |
| High, workshop | 517 k, 525 k | 2.06 M, 2.09 M | 284 k, 286 k |
| Ultra, floor | 518 k, 521 k | 2.09 M, 2.11 M | 895 k, 898 k |

Nearly every lookup traces an anchor ray, and some trace two (a cell whose anchor is hidden, then its second variant): about 3 million rays a frame on High at 1080p, as many as the indirect light's own bounce rays. That is what 23.2 cuts.

**How much launches vary:** the same build moves by up to 1.7 ms on High in the start room and 1.1 ms on Ultra on the loading floor between launches, and single launches with `--pass-times` on High disagreed with the groups' means by more than that (reflections on the floor at 0.85 ms against 2.06). The start room switches between two states about 1.5 ms apart (ADR-0097), and the factory's zombies and lights move. The proposal's rule (keep a step that saves more than about 0.3 ms) assumed less: a step is now compared by its means over three launches or more, and kept if they move by more than the runs' spread on at least the places it claims.

## Consequences

- Every later step of Phase 23 quotes `scripts/profile_gpu.py`'s tables, old against new, and says which pass moved with `--pass-times`.
- Without the two settings, a frame is timed and drawn as before: the groups' timestamps are the same, and the counters' passes and atomics are not there.
- An old settings file beside the executable is now visible, in the log and the developer tools, instead of silently fixing a preset's setting.
- Tested: each group's time is its passes' sum, on both queues, and no pass is timed without the setting; the counters report lookups and anchor rays in a lit room with a floor, at most two rays per lookup, and nothing once counting stops (`RendererTest`). The path tracer's timing tests read the passes' groups.

## Alternatives considered

- **Pass times always on:** simpler, but the frame that measures would not be the frame that ships, by up to a millisecond on Ultra.
- **Wave-aggregated counters** (`WaveActiveSum`, then one atomic per wave): cheaper while counting, but the shaders use no wave intrinsics yet and counting is only for diagnosis.
- **Nsight Graphics:** still not installed; downloading it needs an NVIDIA developer account (ADR-0102).
- **Refreshing the build's `daidalos.cfg` from the template:** it would overwrite a developer's edits, which its header says to make there.
