# ADR-0201: CI runs the GPU tests

- **Status:** Accepted
- **Date:** 2026-12-23
- Amends ADR-0014: CI runs several jobs. Step A0 of the roadmap (35.0).

## Context

CI's Linux job had never run a GPU test. It installed a recent Mesa for lavapipe, but Ubuntu 24.04's Vulkan loader is 1.3.275, the engine asks for 1.4, and the fixture skipped: 247 of 1,375 tests, under "100% tests passed".

## Decision

- **The loader and the validation layer come from LunarG's SDK,** the same version of both (1.4.370.0), pinned by checksum; the few files kept of its 400 MB are cached. The proposal planned to build them from Khronos' sources: the SDK has the same binaries, without a build to maintain. Mesa still comes from the kisak PPA.
- **`DAI_REQUIRE_GPU=1` makes a missing device fail** where it would skip (`tests/gpu/GpuRequirement.hpp`), and the absence of validation too. CI sets it; a developer's machine without a device still skips. A test that needs what a device may lack (an async compute queue) still skips, in CI as well.
- **Four jobs share the tests,** one in four each, in Debug with AddressSanitizer: one after another they take most of an hour. Each builds everything, 10 minutes.
- **Two more jobs play the 19 scene smoke tests,** in Release: the sandbox's scenes, the manor and the editor, which CI had never run. They take a window of 320x180, the Low preset and up to 20 minutes each (`DAI_SMOKE_ARGS` and `DAI_SMOKE_TIMEOUT`, which CMake reads); elsewhere they keep the window, the preset and the 5 minutes they had. *(Three jobs and up to 30 minutes each since 24 December 2026: A4 added its replays, and the longest scene took 18 of its 20 minutes.)*
- **CI can be started by hand on chosen tests** (`tests`, a regular expression, and `preset`, the build), to look into one without the others.

## What failed, and why

The first run that found a device failed 246 tests of 1,389, with no validation error. None was skipped or marked as needing a real GPU.

- **42 crashes, a defect of the engine:** `TraceClosest` read the instance, primitive and barycentrics of rays that met nothing, which Vulkan leaves undefined. GPUs returned something; lavapipe reads them through a null pointer. They are read only of a hit.
- **5 particle tests, a defect of the engine:** `ParticleFinish` reset the count of particles alive in its first thread, while its other groups read it. A group that started after the reset saw none alive and wiped its sort keys: of 500 particles, 8 kept theirs. A GPU that starts the groups together hides it, though not surely when many are alive. The next frame's sub-emission resets it instead, where nothing reads it.
- **197 leaks, the driver's:** one global that lavapipe makes once per process, 128 bytes, or 240 with what it holds. The loader unloaded the driver before LeakSanitizer looked, which left no module to name: `VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING` keeps it, and `tests/lsan.supp` names `libvulkan_lvp.so`.
- **Compaction:** lavapipe has nothing to compact, and the engine then keeps the structure it built. The test expects that of lavapipe, and a smaller one elsewhere.
- **`BouncesWeighSeveralLights`, a poor test:** it compared one denoised frame per number of light candidates, each with other random numbers, while the image still converged. Settled, one, four and eight candidates are within 1% of each other (FLIP about 0.10), in no steady order. Before the denoiser, more candidates are always less noisy, from three starts of the random numbers: 4 to 6% less variance with eight than with one. The test now measures that.

The scenes logged no error, but were too slow. Tests that passed, of 19:

| Window | Preset | Limit | Passed | All of them took |
|---|---|---|---|---|
| 1280x720 | its own | 5 min | 4 | 81 min |
| 320x180 | its own | 5 min | 12 | 53 min |
| 320x180 | Low | 20 min | 19 | 39 min |

The house alone takes a minute to load. The longest, `manor.smoke.first`, plays 900 frames in 11 minutes.

## Consequences

- What breaks the GPU code on Linux fails a pull request.
- Lavapipe is stricter than the owner's GPU about what is undefined, and says nothing of speed, nor of how other vendors' drivers behave (35.3).
- The scenes in CI do not play what Low leaves out, such as reflections on rough surfaces; the GPU tests check the passes one by one, and the scenes at their full settings are still played on the owner's machine.
- The suppression hides any leak whose stack crosses lavapipe, such as memory the driver holds for a Vulkan object that is never destroyed.
- The light candidates matter little to the denoised image in the room measured: `renderer.gi_light_candidates`, 4 by default, is worth timing in A2.

## Alternatives considered

- **Leak detection off for the GPU tests:** it would hide the engine's own leaks too.
- **A looser limit for the light candidates' test:** it would pass, and check nothing.
- **The GPU tests in Release only:** faster, but without the asserts and the memory checks.
