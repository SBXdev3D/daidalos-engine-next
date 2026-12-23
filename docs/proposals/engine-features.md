# Proposal: what the engine still lacks for interiors, Phase 35

*2026-12-17. Draft for the owner, who asked what to add to the engine's roadmap for indoor games: in the picture, in features, in physics. Read from the code, the ADRs, `ASSESSMENT.md`, the proposals for Phases 32 to 34 (`manor-depth.md`, `frame-performance.md`, `editor-whole-level.md`) and articles online. Nothing here is measured; sizes are guesses from reading the code.*

*It follows the owner's rule of 4 December 2026 (ADR-0185): every step lands in the engine or `apps/game`, and the manor only places it. It leaves out what Phases 32 to 34 already plan: marks that stay, glass that breaks, thrown things (32); DLSS Ray Reconstruction, opacity micromaps, the frame on more than one core (33); reflection, scripts and hot reload in the editor (34).*

## Where things are

The renderer covers what a dark interior needs (`ASSESSMENT.md`), and Phases 27 and 31 gave it skin, hair, blended surfaces and colour grades. What is left falls in four kinds:

- **Things the assessment listed that were never built.** Anisotropic and iridescent materials (its item 2 for the picture), the run on AMD, Intel and Linux (its item 4 for the engine). No ADR since ADR-0090 mentions an RDNA, Arc or Linux run.
- **One view a frame.** The renderer draws a single view (ADR-0108). The editor's live panes and the effect editor's preview wait on it (ADR-0108, ADR-0114), and so does any screen in the game that shows another place.
- **A player with no body.** "The player casts no shadow and shows in no mirror, as in the factory" (ADR-0177). The manor has a mirror in the hall, candles and a flashlight.
- **Bodies that are animated or ragdolls, never both** (ADR-0130, ADR-0131), and things that do not break except glass (32.1). `manor-depth.md` asks whether the dead get up again: they cannot, today, from a ragdoll.

## Plan

Nine steps, each one branch, one pull request and one ADR, stacked.

### 35.1 Her body, seen by rays

*Merged into 31.10 (`manor-feel.md`), which planned it first; what this step added (`RayVisibility`, the refit, the factory) is written there. See `docs/ROADMAP.md`.*

### 35.2 Materials that are still missing

The loader reads transmission, volume, IOR, emissive strength, clear coat and sheen (`ModelData.cpp`). It adds, in the one BSDF (`Bsdf.slang`) and the path tracer:

- **`KHR_materials_anisotropy`:** brushed brass and steel, satin, silk, the grooves of old wood. The hair cards' highlights (ADR-0155) move onto it.
- **`KHR_materials_diffuse_transmission`:** light through thin things, from behind: lampshades, paper screens, curtains and lace (the cloth of ADR-0186), leaves in the conservatory, and candle wax lit by its own flame. In a house lit by lamps and candles, this is the look most missing.
- **`KHR_materials_iridescence`:** oil on puddles (ADR-0061), old glass, beetles.
- **`KHR_materials_specular`:** the strength and tint of the reflection of non-metals, which the kit's ambientCG sets imply.
- **`KHR_materials_dispersion`:** cut glass and crystal, rainbow edges through it. On Ultra and in the path tracer only.
- The G-buffer's layer word (ADR-0056, ADR-0155) holds the anisotropy's direction and strength; diffuse transmission is shaded where glass and blended surfaces are, and at ray hits.
- Golden images against the path tracer for each extension, with Khronos' sample models.

**Size:** medium. About 1,500 lines, the golden images and the manor's lampshades, curtains and candles given the new values.

### 35.0 Linux CI that runs the GPU tests

**Done** (ADR-0201), with the loader and the layer from LunarG's SDK rather than built from source.

*Added 2026-12-22, from CI's own logs.* CI's Linux job (`.github/workflows/ci.yml`, Clang with ASan on Ubuntu 24.04) has never run a GPU test:

- **It skips them.** It installs a recent Mesa (the kisak PPA) for lavapipe, but the Vulkan loader stays Ubuntu's 1.3.275 (its log prints `Vulkan Instance Version: 1.3.275`). The engine asks for 1.4 (ADR-0028), `rhi::Device::Create` answers `NotSupported`, and the GPU fixture (`tests/gpu/GpuFixture.hpp`) skips. On the last green run, 247 of 1,375 tests were skipped, and CI said "100% tests passed".
- **It was red for two weeks unseen.** From 9 to 22 December every Linux run failed to build (a missing `<algorithm>` in a test, fixed on 22 December).

The step:

- **A Vulkan 1.4 loader and a validation layer of the same version** in CI, built from Khronos' tagged sources (`Vulkan-Loader`, `Vulkan-ValidationLayers`) and cached between runs. The loader alone built in about two minutes on a cloud machine.
- **A skip that fails CI:** CI sets a variable that makes the GPU fixture fail where it would skip, so a missing device can never again pass as green. A developer's machine without a device still skips.
- **What then fails is sorted out.** A run on a cloud machine with a 1.4 loader and Ubuntu's older layer (22 December) gave, of 1,389 tests: 55 failing only on the count of validation messages (a write-after-write hazard between readback copies, likely the older layer's), 42 crashing inside lavapipe's compiled shaders, and 7 failing real checks. Each is fixed, or the test is marked as needing a real GPU, with the reason written in the ADR; none is skipped to get green.
- **The scene smoke tests** stay out of the ASan job, as now (too slow on lavapipe), and run in a job without ASan where they fit its time.

**Size:** small. About 150 lines of CI and fixture, and the fixes the failures need. **Before** everything else: until it is done, nothing guards the GPU code on Linux.

### 35.3 GPUs other than the RTX 3090, and Linux

Before more GPU work, and before 33.3 adds a path that only NVIDIA runs:

- The golden tests, the smoke tests and the presets' budget on an RDNA 2 or 3 card, an Arc A or B card and an 8 GB RTX 3060 or 4060.
- The run on Linux (`scripts/validate_linux.sh`, ADR-0074). Lavapipe in CI is 35.0's.
- What fails is fixed or written in the ADR as a known limit; the first launch's preset (ADR-0052) is checked on each card.

**Size:** small in code, but needs the hardware. About 300 lines of fixes expected.

### 35.4 A second view: screens, monitors and the editor's panes

- The renderer draws more than one view a frame: the main one, and up to two small ones (256 to 512 px) at a lower preset. Each has its own G-buffer, ReSTIR reservoirs and history; the scene's structures, the radiance cache and the light grid are shared.
- **A `screen` component** on a model's material: what a camera entity sees is drawn into it as an emissive texture, so it lights the room through the emissive triangles ReSTIR samples (ADR-0044). Security monitors, a painting that shows another room, a mirror that does not show what it should.
- **The editor:** the four panes drawn live, and the effect editor's preview in a viewport of its own, which `editor-whole-level.md` and ADR-0114 left out for this reason.
- Views not seen (out of the cells, ADR-0089) are not drawn; a screen's view runs at half the frame rate if it has to.

**Size:** large. About 2,500 lines. The render graph's passes become per view. **Risk:** the frame's cost, measured with 33.1's tables; on Low the screens show their last image.

### 35.5 Video on surfaces

- A video decoded on a worker (`core::WorkerPool`) into a texture, played on a material like 35.4's screens and with the same light: old television sets, a projector in the attic, a flickering film in a sequence.
- AV1 through dav1d (BSD) or Theora (BSD), sound through the scene's 3D sounds (ADR-0065).
- Sequences (ADR-0071) start, stop and seek a video; the menu's picture (ADR-0191) may be one.

**Size:** medium. About 1,000 lines. **Risk:** the decoder's weight in the release archive.

### 35.6 Things that break

32.1 breaks glass. This breaks the rest, the same way. *In `docs/ROADMAP.md`, 32.1's glass and this step are one step: one system of kinds, glass the first. A door broken through is part of the roadmap's Doors step, with 32.3's banging and 36.6's things pushed in front.*

- **Pieces cut in advance:** a Blender script (beside the kit's, ADR-0170) cuts a model into Voronoi pieces, with an inside material for the cut faces, and writes them into the model's glTF.
- **The break:** when a hit, a blast (ADR-0127) or a joint's break force (ADR-0126) passes the model's strength, it is swapped for its pieces as loose objects (Phase 21), with dust and sound by surface (32.1's effects).
- **Kinds:** `"breaks": "wood"`, `"china"`, `"plaster"`. Chairs, crates, boards over a window, vases and plates, a door the dead break through (the banging of `manor-depth.md`'s 32.3 given an end).
- The pieces sleep and freeze after a few seconds; the save keeps that a thing is broken, not where its pieces lie.

**Size:** medium. About 1,200 lines and the cutting script. **Risk:** pieces in the acceleration structure; the frozen ones are merged into one draw after they sleep.

### 35.7 Bodies between animation and ragdoll

*Built with 32.3 (`manor-depth.md`) as one step in `docs/ROADMAP.md`: the dead as the genre has them need these bodies.*

*Corrected on 2026-12-18: the motors exist. `PhysicsWorld::DriveRagdoll` turns a ragdoll's joints toward a pose (ADR-0131), and `scene::Ragdolls` drives it from a clip; the clip-driven fall was tried and not kept, so the dead fall limp and a file's `drive` stays available. What is missing is their use on a body that lives.*

- **Hit reactions on living bodies:** a zombie hit while it stands becomes, for a moment, a ragdoll driven by `DriveRagdoll` toward its animated pose, with a strength per bone (the one strength today becomes a list), weaker where the shot landed. The shot bends the body there and the animation takes it back: hit reactions without a clip per hit. Today a living body is never a ragdoll.
- **Getting up:** a ragdoll at rest is matched to the nearest of two clips (face up, face down), blended from the ragdoll's pose into the clip's first frame, and played. This answers `manor-depth.md`'s first question either way: the dead can get up if the owner wants them to.
- **Partial ragdolls:** a cut limb (ADR-0147) or a dead arm hangs as ragdoll while the rest animates.
- The dog (ADR-0149) and the master (ADR-0165) take the same.

**Size:** medium to large. About 1,400 lines (the motors exist) and two get-up clips retargeted from Quaternius' set, or keyed by script. **Risk:** motors that fight the animation; tuned in the physics gallery (ADR-0128), with a new room for it.

### 35.8 Stochastic texture filtering

- Textures read once per pixel at a point chosen by blue noise, filtered by the temporal resolve and the upscaler after shading, instead of four to eight reads before it (Pharr et al. 2024, Wronski et al. 2025).
- In the G-buffer, at ray hits (where ADR-0101 already chooses the mip by cone) and in relief mapping (ADR-0064), which reads the most.
- A setting; the golden images say whether the noise left after TAA is visible.

**Size:** small. About 400 lines. Measured before and after like Phase 33's steps.

### 35.9 ReSTIR PT, on Ultra

- Path reuse (ReSTIR PT) replaces the one bounce and its radiance cache on Ultra only, with the shared reservoir of DI and GI from *ReSTIR PT Enhanced* (Lin, Kettunen, Wyman, 2026), which reports a speed-up of two to three over the first ReSTIR PT.
- What it adds in a house: light through two or three bounces in the rooms lit only from a doorway, reflections in reflections (a mirror that sees another), caustics through glassware and the conservatory's glass.
- The path tracer is the reference; ADR-0045 measured and dropped ReSTIR GI, and this step is measured the same way. If it is not better than High at the same time, it is written down and dropped.

**Size:** large. About 3,000 lines. The last step.

## Not now

- **Strand hair** through linear swept spheres: `VK_NV_ray_tracing_linear_swept_spheres` is NVIDIA's, and fast only on RTX 50. The cards stay.
- **Mega geometry** (`VK_NV_cluster_acceleration_structure`, `VK_NV_partitioned_acceleration_structure`): NVIDIA's. The partitioned top-level structure would help only if 32.1's and 35.6's pieces make its build costly; 33.1 says.
- **Neural texture compression:** NVIDIA's SDK is a beta on `VK_NV_cooperative_vector`, and no game had shipped with it by GTC 2026. Texture streaming by cell comes first, if a level does not fit.
- **AMD FSR Redstone** (ray regeneration, radiance caching): DirectX 12 and RDNA 4 only in SDK 2.4. Whether FSR 4's upscaler runs on Vulkan is checked in 35.3, as AMD's side of 33.3.
- **`VK_EXT_descriptor_heap`** (ratified February 2026): only if the descriptors start to cost.
- **Motion matching:** it needs more motion capture than the free libraries have.

## Order

*The order across all proposals is now in `docs/ROADMAP.md`; what follows is this proposal's own reasoning, kept for reference.*

35.1, 35.2 and 35.3 first: small or medium, seen in every room, and 35.3 lowers the risk of everything after. Then 35.6 and 35.7, which finish the fight of `manor-depth.md`. Then 35.4 with 35.5, then 35.8, and 35.9 last.

If only two steps are done: 35.1 and 35.2.

## Sizes

9 steps. About 12,000 lines of C++ and Slang, the cutting script, two get-up clips, the golden images of the new materials, and time on three other GPUs.

## Risks

- **Ultra's cost.** 35.4 and 35.9 add the most GPU time; both are measured with `frame-performance.md`'s tables and can stay off.
- **Content.** 35.2 and 35.6 need values and cuts on the manor's models; the palette script (ADR-0198) and the kit's script carry them, so nothing is set by hand.
- **The other GPUs.** 35.3 may find work that pushes the rest back. That is its point.

## Questions for the owner

1. **The other GPUs** (35.3): which cards can be borrowed or bought, and is a cloud machine acceptable for the runs?
2. **Screens** (35.4): needed by the manor (a mirror or a painting that shows another room), or for the editor first?
3. **Video** (35.5): AV1 (smaller, a larger decoder) or Theora (older, light)?
4. **The dead getting up** (35.7 with `manor-depth.md` 32.3): the same answer covers both.

## The owner's answers (2026-12-18)

1. **The other GPUs** (35.3): none borrowed; rented cloud machines.
2. **Screens** (35.4): for the editor first.
3. **Video** (35.5): AV1.
4. **The dead getting up** (35.7): yes, as in `manor-depth.md`.

## Sources

- NVIDIA, *ReSTIR PT Enhanced: Algorithmic Advances for Faster and More Robust ReSTIR Path Tracing* (2026): https://research.nvidia.com/labs/rtr/publication/lin2026restirptenhanced/
- Capcom, *Implementing real-time path tracing in RE Engine*, GDC 2026: https://docswell.com/s/CAPCOM_RandD/5DM2NL-gdc2026-implementing-real-time-path-tracing-in-re-engine.md
- Pharr, Wronski, Salvi, Fajardo, *Filtering After Shading With Stochastic Texture Filtering* (2024): https://arxiv.org/html/2407.06107v1
- Wronski, Pharr, Akenine-Möller, *Improved Stochastic Texture Filtering Through Sample Reuse* (2025): https://arxiv.org/pdf/2504.05562
- *Fracture Modes for Realtime Destruction* (on pieces cut in advance in games): https://arxiv.org/pdf/2111.05249
- Vulkan, `VK_NV_ray_tracing_linear_swept_spheres`: https://docs.vulkan.org/features/latest/features/proposals/VK_NV_ray_tracing_linear_swept_spheres.html
- Vulkan, `VK_NV_partitioned_acceleration_structure`: https://docs.vulkan.org/features/latest/features/proposals/VK_NV_partitioned_acceleration_structure.html
- NVIDIA, RTX Neural Texture Compression SDK: https://github.com/NVIDIA-RTX/RTXNTC
- AMD, FSR SDK 2.4 "Redstone": https://gpuopen.com/manuals/fsr_sdk/
- Vulkan, `VK_EXT_descriptor_heap`: https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_descriptor_heap.html
