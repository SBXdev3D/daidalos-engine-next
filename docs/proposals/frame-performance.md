# Proposal: a faster frame without a worse picture, Phase 33

*2026-12-15. Draft for the owner, who asked whether there is still room for performance without lowering the picture's quality, on the GPU and on the CPU. Read from the code, the ADRs and articles online; nothing here is measured yet. Savings are estimates.*

## Where things are

**The GPU sets the frame rate.** On the RTX 3090 at 1440p on High, the house runs at 77 to 84 frames a second with 10.5 to 12.9 ms of GPU passes, at a render scale of 0.65 to 0.90 (ADR-0168). Dynamic resolution holds the GPU near 90% of the frame on purpose, so **every millisecond saved on the GPU comes back as pixels**: a higher render scale, a sharper picture at the same frame rate.

**The CPU sets the stutters.** The slowest hundredth of frames is 52 to 68 frames a second, in rooms whose GPU time is steady. ADR-0168 found two CPU causes (sound's geometry, joint matrices) and fixed them; it left unexplained a fall in render scale a few seconds into each flight.

**There is no per-pass table for the manor.** The last one is the factory's, in Phase 23 (ADR-0133). The first step measures.

## Already done well

Compaction of static acceleration structures, refits instead of rebuilds, refits of unseen bodies once in 8 frames (ADR-0156), async compute (ADR-0095), half precision in the passes that allow it, checkerboarded GI and rough reflections (ADR-0093, ADR-0096), cell culling (ADR-0159), sound's geometry in one mesh and shared joint matrices (ADR-0168).

## Plan

### 33.1 Measure

*Done (ADR-0206), but for the tables of a ray-tracing card and the Nsight capture. Tracy and its zones were already there (ADR-0015), which this page missed.*

- **GPU:** per-pass times (`renderer.log_gpu_times`) at native 1440p on High in the hall, the dining room, the drawing room and the chapel, and one Nsight Graphics capture of the hall: which passes, and in them how much time goes to alpha tests and to traversal.
- **CPU:** a zone profiler (Tracy, BSD) around the frame's parts: input, game rules, AI and paths, physics, animation, `ExtractScene`, the render graph's recording, sound. Kept in the code, off by default. The tours of ADR-0168 recorded with it, to find what the slowest hundredth is.
- **Loading:** the 35 s of the house split into its parts: files, decoding, uploads, acceleration structures, pipelines, sound's scene, navigation.

**Size:** small. About 400 lines. Decides the order of the rest.

### 33.2 Bodies that do not move (GPU and CPU)

*Done (ADR-0207), but for bodies no ray can reach: the cells of doorways stay open when their doors shut, so the cells cannot say it. Animation at rest was measured and left alone.*

- A skinned draw whose pose has not changed since last frame is neither skinned nor refit: frozen ragdolls (ADR-0130), the dead lying in wait, a zombie standing still. Today they are skinned every frame and refit at least once in 8.
- A body no ray can reach is left out of the scene's structure (ADR-0168's leftover): the cells (ADR-0159) say which rooms rays can reach from the player's, as they do for the camera.
- On the CPU, the same bodies skip their animation (below, 33.5).

**Saves** up to the 1.1 ms ADR-0168 gives for skinning and refits, and their CPU work. **Size:** small to medium. About 500 lines.

### 33.3 DLSS Ray Reconstruction on NVIDIA (GPU, and a better picture)

- On RTX GPUs, DLSS Ray Reconstruction replaces both the engine's denoiser (`Denoiser`, spatial and temporal) and its FSR 3 upscaler: one model denoises and upscales. It runs on every RTX GPU, the 20 and 30 series included, which matches the engine's minimum.
- The engine's own denoiser and FSR 3 stay for AMD and Intel, and as a setting.
- Inputs it asks for: the noisy colour, motion vectors, depth, normals and roughness, the diffuse and specular albedo, the specular hit distance. Most exist in the G-buffer and the GI.
- The licence of NVIDIA's SDK is read before anything is built: the engine is MIT or Apache, the SDK is not, and it is shipped as a binary beside the game.

**Saves** most of the denoiser's time (about 1.6 ms in the factory, ADR-0133) and the upscaler's, for the model's own cost; the picture is expected to be cleaner in motion. **Size:** medium. About 1,200 lines, and a comparison of stills and films against the engine's path.

### 33.4 Opacity micromaps (GPU), if 33.1 says so

- Every ray that meets an alpha-tested triangle samples its texture in the shader (`PassesAlphaTest`, `RayQueries.slangh`). An opacity micromap (`VK_EXT_opacity_micromap`, ratified) stores which parts of each triangle are opaque or clear in the acceleration structure, and the hardware skips the test there.
- In the manor: hair cards (ADR-0155), lace and curtains, plants in the conservatory and the garden. Built once per mesh at load from its alpha texture; skinned hair keeps its UVs, so its micromap stays valid through refits.
- Indiana Jones halved the time of its main trace with it, in scenes full of leaves. The manor has fewer: done only if the capture shows the alpha tests matter.

**Size:** medium. About 900 lines.

### 33.5 The frame's work on more than one core (CPU)

Today the frame's work runs on the main thread. `core::WorkerPool` exists but only loads assets; Jolt steps with `JobSystemSingleThreaded`.

- **Physics:** Jolt's `JobSystemThreadPool`. One line to change and a determinism check: ragdolls, glass shards and thrown things (`manor-depth.md`) all land here.
- **Animation:** each skeleton's pose is evaluated on the workers, then the main thread gathers. Skeletons far away and unseen update at a lower rate; those whose pose cannot change (33.2) not at all.
- **Paths:** `FindPath` calls are queued and spread over frames (a few per frame), so a gunshot heard by six zombies does not cost six paths in one frame.
- **`ExtractScene`:** only draws whose transform changed are written again; the house's thousand static models are kept from frame to frame. To check in 33.1 first: it may already be cheap.

**Saves** milliseconds on the CPU, which show in the slowest hundredth, on weaker CPUs, and as room for Phase 31 and 32's systems. **Size:** medium. About 1,500 lines, with the race checks (ThreadSanitizer in CI on the tests).

### 33.6 Loading (CPU)

*Built with 36.10 (cooked assets) and 36.5's navigation mesh cache as one loading step (`docs/ROADMAP.md`).*

Not a frame's cost, but what a player waits for.

- What 33.1 finds dominant is spread over the workers: decoding textures and building meshes already are; acceleration structures can be built in batches on the GPU while the next files are read; pipelines kept in a pipeline cache on disk.
- The loading screen stays drawn while the house builds, with progress, instead of one frame before a build in one frame (ADR-0167).

**Size:** medium. Aim: under 15 s for the house on the owner's machine.

### 33.7 Textures streamed under the card's memory budget (GPU and loading)

*Added 2026-12-22 at the owner's request.*

**Where things are:** every texture of a level is loaded whole, every mip, when the level loads (`scene::AssetLibrary::LoadTexture`). The device turns on `VK_EXT_memory_budget` (`rhi/src/Device.cpp`), so the allocator knows the budget, but nothing acts on it. A dense manor at the high texture setting will outgrow 8 GB cards, the tier 35.3 tests on.

**The step:**

- **Small mips always there:** each texture keeps its smallest mips (up to 128 px) loaded from the start; the rest is streamed.
- **What the shaders ask for:** with ray tracing, reflections and indirect light sample textures the camera does not see, so residency cannot be decided by visibility alone. The shaders that sample a material (the G-buffer, and the hit shading of reflections and GI, by the ray cone's footprint, ADR-0101's mip by ray cone) write the finest mip they wanted into a small feedback buffer, one value per texture, read back a few frames late. This is what Unreal's and id Tech's streamers do in place of sampler feedback, which Vulkan does not have.
- **Ahead of time:** the visibility cells (ADR-0089) next to the camera's request their textures' mips at a coarser level before she walks in, so a door opened does not show blurred walls.
- **Under the budget:** a streamer on the workers reads the mips from the cooked archives (36.10, F3), uploads them on the transfer queue, and swaps the texture's view when they are in; it fades the finer mip in over a few frames (a mip bias that falls), so nothing pops. When the budget the driver reports is near, it drops the mips seen least recently first.
- **Settings:** the texture quality setting becomes a budget, not a resolution; the first launch's preset (ADR-0052) sets it from the card's memory.
- **Measured:** memory in use and mips waiting, in 33.1's tables; a test walks the manor under a 2 GB texture budget, and the stills of the four rooms, taken once streaming settles, match those taken with everything loaded.

**Size:** medium to large. About 1,500 lines. **Risk:** the feedback arriving late, so a mip is blurred for a few frames when a reflection first sees a wall; the cells' prefetch and the fade hide most of it.

### Not now

- **Shader Execution Reordering.** Now cross-vendor in Vulkan (`VK_EXT_ray_tracing_invocation_reorder`), but it needs ray-tracing pipelines and the engine traces with inline ray queries in compute. Moving GI and reflections to a pipeline is a project of its own; considered after 33.1 shows traversal divergence.
- **Wave intrinsics** in ReSTIR's spatial reuse and the denoiser: a few tenths of a millisecond, after 33.3 decides whether the denoiser stays.
- **Recording command buffers on several threads:** most of the frame is compute and ray queries, few draws; little to gain.

## Order

*The order across all proposals is now in `docs/ROADMAP.md`; what follows is this proposal's own reasoning, kept for reference.*

33.1 first, then 33.2 (small and sure), 33.5 (the stutters), 33.3 (the biggest GPU gain), 33.6, 33.7 after it (it reads the cooked archives), and 33.4 only if the capture asks for it. Each step one branch, one pull request and one ADR, stacked; each measured before and after in the same places as ADR-0168.

## What must not change

The picture at the same render scale: stills of the four rooms compared before and after each GPU step (the compare tool of Phase 31). Only 33.3 changes the picture, by design, and is a setting.

## Sources

- Vulkan, `VK_EXT_opacity_micromap`: https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_opacity_micromap.html
- NVIDIA, *Path Tracing Optimizations in Indiana Jones: Opacity MicroMaps and Compaction of Dynamic BLASs*: https://developer.nvidia.com/blog/path-tracing-optimizations-in-indiana-jones-opacity-micromaps-and-compaction-of-dynamic-blass
- Vulkan, `VK_EXT_ray_tracing_invocation_reorder`: https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_ray_tracing_invocation_reorder.html
- DLSS 4.5 Ray Reconstruction on all RTX GPUs: https://www.tomshardware.com/video-games/pc-gaming/dlss-4-5-ray-reconstruction-update-arrives-in-august-for-better-ray-tracing-visuals-broader-training-data-set-and-second-gen-transformer-architecture-combine-for-improved-image-quality

