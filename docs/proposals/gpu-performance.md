# Proposal: a faster GPU frame, Phase 23

*First written 2026-11-19 after Phase 19, set aside. Measured again on main and made a phase on 2026-11-29: Phase 23, before the manor (`manor.md`, whose phases move to 24 to 30). Approved on 2026-11-29. Step 23.1 done (ADR-0133), 23.2 done (ADR-0134), 23.3 done (ADR-0135), 23.4 done differently (ADR-0136). On 2026-11-30 the manor started: 23.4 to 23.7 run as the manor's step 27.0, before its renderer work. Savings are estimates from reading the code, not measurements.*

## Where the time is now

RTX 3090, 1920 × 1080 window, main at 26cf128, the dressed factory without the flashlight, dynamic resolution off, each preset at its own render scale (Low 0.58, Medium 0.67, High and Ultra 1.0). Two launches per cell, each the average of 100 frames after 900, from `renderer.log_gpu_times`:

| Preset | Start room | Loading floor | Workshop | ADR-0102, start room / loading floor |
|---|---|---|---|---|
| Low | 3.27 to 3.67 ms | 3.89 to 3.90 ms | 3.47 to 3.56 ms | 3.10 to 3.21 / 3.66 to 3.71 ms |
| Medium | 4.74 to 4.77 ms | 6.00 to 6.03 ms | 5.33 to 5.35 ms | 4.77 to 4.84 / 5.50 to 5.55 ms |
| High | 9.68 to 9.85 ms | 13.06 to 13.47 ms | 11.24 to 11.42 ms | 10.99 to 11.79 / 11.57 to 11.72 ms |
| Ultra | 12.80 to 12.94 ms | 15.88 to 16.41 ms | 14.31 to 14.49 ms | 13.54 to 14.43 / 13.24 to 13.39 ms |

Places, as `sandbox.start`: start room `0 1.6 -7 180 -5`, loading floor `0 1.6 -30 0 5`, workshop `40 1.6 -31 0 -5`. ADR-0102 didn't record its loading-floor camera, so that column is a guide, not an A/B. Low and Medium haven't moved. High and Ultra on the loading floor cost 1.5 to 2.7 ms more, which matches what the relight and the light grid added (ADR-0124: points now find a lamp that lights them, and trace the ray to it).

**The passes on High and Ultra** (the developer tools' groups):

| Group | High: start / floor / workshop | Ultra: start / floor / workshop |
|---|---|---|
| Direct lighting (ReSTIR DI) | 3.02–3.11 / 3.15–3.27 / 3.11–3.19 | 3.10–3.29 / 2.77–2.81 / 3.29–3.33 |
| Indirect light | 1.80–1.86 / 3.15–3.65 / 2.67–2.75 | 3.36–3.39 / 5.75–5.96 / 4.88–4.93 |
| Reflections | 0.42–0.48 / 2.02–2.07 / 0.62–0.66 | 0.88–0.91 / 2.42–2.60 / 1.18–1.32 |
| Denoiser | 1.54–1.61 / 1.61–1.63 / 1.63–1.66 | 1.46–1.51 / 1.53–1.57 / 1.55–1.59 |
| G-buffer | 0.60–0.61 / 0.74–0.75 / 0.67–0.68 | 0.60–0.61 / 0.74–0.77 / 0.66–0.67 |
| Radiance cache | 0.48–0.49 / 0.46 / 0.55–0.57 | 0.47–0.48 / 0.46–0.50 / 0.48–0.49 |
| Volumetric fog | small / small / small | 1.32–1.36 / 0.50–0.55 / 0.44–0.45 |

What changed since the first proposal:

- **Direct lighting is now High's largest group, everywhere: about 3.1 ms.** It was 2.5 ms over its four passes in ADR-0102. The light grid's points find lit lamps and trace their shadow rays.
- **Indirect light on Ultra is the largest single cost: 5.8 to 6.0 ms on the loading floor** (two bounces, `gi_new_rays`). It's where stopping at the cache pays most.
- **Reflections on the loading floor take 2.0 to 2.6 ms**, from its wet floor. ADR-0090 called that a choice of look. Its rough rays also look up the cache and its anchors.
- **The denoiser is a flat 1.5 to 1.7 ms** at full scale, whatever the room.

## Plan: Phase 23, seven steps

Each step is one PR, measured old against new with the same script, places and launches as above, on all four presets. A step is kept if its means over three launches or more move by more than the runs' spread where it claims to, and every renderer GPU test passes. ADR-0133 found that launches of the same build vary by up to 1.7 ms, not the 0.3 ms first assumed. The image is checked with screenshots of the showcase's places at 16 times the brightness, and steps that change the image (23.5, 23.6) are also checked with FLIP against the path tracer in the dark corridor tests. A step that doesn't pay is written up in its ADR and dropped, as ReSTIR GI was (ADR-0045).

**Targets, on High on the loading floor:** under 11.5 ms after 23.4 (same image), under 10.5 ms after 23.5. On Ultra, under 13.5 ms.

### 23.1 Seeing inside the groups (ADR-0133)

- **Timers per pass** inside the developer tools' groups: direct lighting as candidates, temporal reuse, spatial reuse and shading; indirect light as trace and filter; reflections as trace and fill. `renderer.log_gpu_times` logs them too.
- **Counters:** `SeesAnchor` rays per frame, and cache lookups per frame from indirect light, reflections and the cache update. Both are in the developer tools.
- **`scripts/profile_gpu.ps1`**: the measurement above as a script. It runs the presets × places × launches and writes the table, so every later step quotes the same thing.
- **Stale settings files:** the build copies `daidalos.cfg` beside the executable once and never refreshes it. An old copy in the build folder set `renderer.reflections`, `reflection_roughness 0.6` and `indirect_light`, which override every preset, so the first run of this profile had Low at 8 ms instead of 3.9. The log will name each preset setting that a file overrides, and the developer tools will show them.
- No shader changes. This ADR records the baseline per pass.

### 23.2 Rays that repeat work (ADR-0134)

*Done: anchor rays now see only walls, but every lookup still traces one, as skipping them leaked light through walls; one indirect light shader per number of bounces saved 0.2 to 1.1 ms on High and 0.1 to 0.3 on Medium, nothing on Ultra's two bounces. High on the loading floor: 12.10 ms.*

- **Fewer anchor rays** (`FindCell` in `GlobalIllumination.slangh`): skip `SeesAnchor` when the query point is within a fraction of the cell size of the anchor, and when the same cell was already checked on the same path. The counter from 23.1 says what it saves before the timing does. Estimate: 0.3 to 0.8 ms on High, more on Ultra and in rough reflections.
- **Shader variants per preset:** `GiBounces()`, `GiRays()`, the spacing and the mode become specialization constants, so the compiler unrolls the bounce loop and drops the dead branches. Indirect light used 72 registers and spilled 32 bytes in ADR-0102; `renderer.log_pipeline_statistics` shows the change. Estimate: 0.1 to 0.4 ms.

### 23.3 Direct lighting (ADR-0135)

*Done differently: probes showed the BSDF in the candidates' and neighbours' weights, not the neighbours' reads, was the cost. A cheaper target for resampling saved 0.5 to 0.7 ms on High and Ultra; the packed surface and the face normal from the guides were measured and dropped. High on the loading floor: 11.60 ms.*

The largest group on High, and it costs about the same on every preset at full scale.

- **A packed surface buffer for the neighbours** (as RTXDI's packed surface data): the candidates pass writes depth, an octahedral normal, roughness and diffuse color into one `uint4` per pixel. Spatial reuse then reads one load per neighbour instead of a guide texel and a full `ReadGBuffer`. ADR-0102 found that pass bound by reading its neighbours, not by its lights.
- **Spatial reuse and shading in one pass**, and reusing last frame's visibility for the temporal sample instead of always tracing the final shadow ray (RTXDI's shortcut).
- Estimate: 0.4 to 0.8 ms on High and Ultra. 23.1's timers say which pass to start with.

### 23.4 Lighter hits and the denoiser (ADR-0136)

*Done differently: the denoiser's tile and the packed vertex stream were measured against main in interleaved rounds and gained nothing on High; bounced light now shades its hits without normal maps, 0.2 to 0.6 ms off indirect light. High on the loading floor: 11.16 ms (main 12.31 in the same rounds).*

- **A smaller vertex stream for shading hits:** 48 bytes of fp32 per vertex become about 16, with an octahedral normal and tangent and half-precision UVs. Positions come from the acceleration structure with `VK_KHR_ray_tracing_position_fetch`, which the RTX 3090's driver 621.01 exposes. A fallback keeps the current stream for drivers without it. The alpha test reads at the cone's mip instead of mip 0. Estimate: 0.2 to 0.5 ms.
- **A shared-memory tile for the denoiser's 1-pixel pass**, deferred in ADR-0097. Estimate: 0.2 to 0.3 ms, out of a flat 1.6 ms.

### 23.5 Long rays stop at the cache (ADR-0137)

*Done: long rays read the cache, except where the flashlight reaches, and the cache forgets fast where lights change; reads of the cache at ray hits now land in the cell it wrote, which made the cache alone about as close as a bounce. Indirect light about 1 ms less on High, 2.3 to 2.9 ms on Ultra; with the flashlight on, little gain. High on the loading floor: 11.22 ms (main 12.58 in the same rounds).*

SHaRC's rule: a path keeps tracing only while its segment is shorter than the cache cell at its hit. Short rays are the contacts, where the cache looks blocky, so they keep their lit bounce. Long rays read the cache. This changes the image slightly, so FLIP against the path tracer decides, with the dark corridor tests and the showcase's places. Estimate: 1.0 to 1.8 ms on High, more on Ultra's two bounces (5.8 to 6.0 ms of indirect light on the loading floor).

### 23.6 Last frame's light for hits on screen (ADR-0138)

*Not built: after 23.5, every ray reading the cache, the most this could save, saves 0.05 to 0.16 ms on High. Ultra's larger gain is its second bounce, which 23.7 weighs.*

Where an indirect or rough-reflection hit projects into last frame's G-buffer with a matching depth, read the light already computed there, as Lumen and AMD's GI-1.0 do. That also adds bounces, which brings the image closer to the path tracer. Risk: lag behind lights that move or flicker, and the factory has many failing lamps. The step is dropped if ADR-0121's turn tests or the failing lamps show it. Estimate: 0.5 to 1.2 ms.

### 23.7 Presets with the time saved (ADR-0139)

*Done: High kept, Ultra without its second lit bounce, Low and Medium kept, the first launch's shares measured again. High 7.9 / 10.7 / 8.9 ms, Ultra 9.7 / 11.6 / 9.9 ms. Phase 23 is done.*

With the frame measured again, the presets are balanced again. This is the owner's decision, made from a table and screenshots:

- High traces every other pixel's indirect light (`gi_pixels_per_ray 2`; since ADR-0097 the denoiser accounts for repeats): about 1.2 ms.
- High and Ultra at 77 to 85% render scale with TAAU or FSR 3.1: 67% saved 3.9 ms in ADR-0052.
- Or keep both as they are, and spend the time on the manor's lights.

The first launch's automatic choice (`renderer.quality auto`) is checked against the new costs.

## Not recommended now

- **Software ray sorting:** ADR-0102 found the warps already coherent.
- **Neural radiance caching, meshlets:** they don't fit the factory's scale.
- **FP16 arithmetic:** fp16 runs at the fp32 rate on GA102.
- **Already measured and ruled out:** GPU-driven rendering and Hi-Z (ADR-0098), LODs (ADR-0090), async compute (ADR-0095).

## Sources

- SHaRC integration guide: https://github.com/NVIDIAGameWorks/Spatial-Hash-Radiance-Cache/blob/main/docs/Integration.md
- RTXDI: https://raw.githubusercontent.com/NVIDIA-RTX/RTXDI/main/Doc/Integration.md and its ChangeLog
- Rearchitecting Spatiotemporal Resampling for Production (2021): https://research.nvidia.com/publication/2021-07_rearchitecting-spatiotemporal-resampling-production
- VK_KHR_ray_tracing_position_fetch: https://docs.vulkan.org/features/latest/features/proposals/VK_KHR_ray_tracing_position_fetch.html
- GI-1.0: https://ar5iv.labs.arxiv.org/html/2310.19855
- Lumen, SIGGRAPH 2022 Advances: https://advances.realtimerendering.com/s2022/
