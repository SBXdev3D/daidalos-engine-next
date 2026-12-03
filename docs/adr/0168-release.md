# ADR-0168: Release

- **Status:** Accepted
- **Date:** 2026-12-03

## Context

Manor step 30.3 (`docs/proposals/manor.md`), the last of the manor: "Performance at 1440p High on the RTX 3090, aiming for 60 fps with TAAU. The release package with the factory, and a trailer recorded in the engine."

The slice was measured at four places when it was finished (ADR-0176): 9.8 to 12.6 ms on High at 1440p with dynamic resolution, "High holds 60 frames a second in the four places". That is the GPU's time for its passes, averaged over a hundred frames at one place (`renderer.log_gpu_times`): it says what a frame costs the GPU, not how many frames are late, nor where, and nothing measured the house as a player meets it, walking through it. At 2560x1440 on High the GPU takes 16.8 to 21.4 ms a frame at native size (the court, the hall, the dining room, the chapel), which is 47 to 60 frames a second, and 10 to 13 ms at two thirds of it: dynamic resolution (ADR-0049), on by default, was expected to hold 60.

## Decision

**A frame log** (`app::FrameLog`). With `renderer.log_frames <file>`, the application keeps every frame of the level played: the time from the frame before on the clock, the GPU's time for its passes, the render scale, where the camera is, and what the frame's parts took on the CPU (the fixed steps, the update, the rendering). When the game stops it writes them as CSV and logs their summary: frames a second, the rate of the slowest hundredth of the frames taken together, the share of frames a tenth over the budget, the GPU's mean and 99th percentile, the render scale. The first 60 frames of a level, paused frames and recordings are left out. A game started with a sequence and a frame log quits where the sequence ends.

**`scripts/profile_flight.py`** flies the game through sequences, one run each, and prints a table by room: each frame's room is the smallest map cell (ADR-0151) the camera is in. The house is measured by its five tours (ADR-0162 to ADR-0164, ADR-0173, ADR-0176), which pass through every room but the groundskeeper's office and two flights of stairs.

The first flight said what the averages could not: over the hall's tour **one frame in ten was late**, in pairs four times a second, the slowest hundredth at 31 to 35 frames a second, while the GPU's passes stayed at 12 ms. Dynamic resolution took the late frames for the GPU's and gave up pixels for nothing. Timers put inside the frame's parts found two causes, both on the CPU, both in the house's size.

**The static geometry sound meets is one mesh.** Steam Audio's own tracer tries every static mesh of a scene in turn for each ray (`Scene::closestHit`: "if there are many objects in the scene, it would be better to use some sort of acceleration structure"), and the level gave it one mesh per wall part and per prop's box: 1,000 meshes for 13,284 triangles. Every ray cost 1,000 tests. The direct simulation, 16 occlusion samples and 2 transmission rays for each of 52 voices, took 12 ms on the game's thread each time it found the simulation free, between two rounds of the worker. `steam::Scene::AddStatic` now keeps the triangles, with a list of the materials met, and `MergeStatic` makes one mesh of all of them: when the game's thread next simulates, when pathing starts (the level is whole then), or when the worker has seen no new mesh for a round, so that a level being built is not merged a thousand times. Made in 11 ms. Doors stay meshes of their own: they move. The hash the baked paths are checked against (ADR-0141) is of the same triangles in the same order: the bakes are kept.

**Nothing is traced for a sound out of hearing.** A voice fades out past its maximum distance and is silent at twice that (ADR-0123's follow-up), but its rays were traced all the same, and its path sought by the worker: 52 voices at the front door, of which 5 are heard. Such a voice's source is told to do nothing (the simulator runs every source it was given), and what hid it stays as last found; it is traced again the frame it comes back.

| | Before | After |
|---|---|---|
| The direct simulation, when it runs, in the hall | 12 ms | 0.3 ms |
| A round of the worker (reverb, paths): the court | 115 to 130 ms | 4 ms |
| the hall | 600 to 690 ms | 32 ms |
| the dining room | 5.5 to 9.1 s | 0.23 s |
| the chapel | 820 ms | 105 ms |

The second line matters as much as the first: the reverb of the room the player stands in, and the way a sound takes around a corner, were up to nine seconds behind her.

**The parts of a body share its skeleton.** `ExtractScene` wrote the matrices of a skinned part's joints once per part. The house's 31 skeletons, most of them the dead cut into parts that can be shot off (ADR-0147), carry 794 parts: 42,070 joint matrices a frame, and as many of the frame before, each looked up, multiplied, kept and uploaded, where 1,643 are different. That was 4 to 5 ms of every frame on the CPU, and up to 20 on a bad one. A part whose joints and bind pose are those of a skeleton already written this frame now points at its matrices (`DrawItem::firstJoint`, which was already only an offset). A part with a joint that is gone keeps matrices of its own: such a joint stands where the part is.

**Dynamic resolution is left as it is.** It holds the GPU between 85% and 100% of nine tenths of the frame's time, 12.75 to 15 ms for 60 frames a second, and so runs the house near 79. The band looks wide, but the GPU's 99th percentile over the house is 14.4 ms: a narrower one would have the scale go down and up again every few seconds.

**The package** (ADR-0081) holds both games. Its README says how the manor is played; `scripts/check_package.py` asks for the house and its baked paths, and starts the manor after the factory, for longer: the house takes about 35 s to build. The manor's controls no longer list the factory's quick save and load, which do nothing there (ADR-0152).

**The trailer** is a sequence, `assets/Manor/Sequences/trailer.sequence.json`, written by `make_trailer.py` in the scripts repository: eighteen shots of three and a half to six seconds through the house, from over the gate to the lake and back to the hall, out of black and back into it, 85 s. It needed one thing of the engine: **a steady camera path** (`"path": "steady"`, `scene::CameraPath::Steady`), straight between two keys at an even pace. The eased path starts and stops each shot at rest, as does the smooth one at its ends: right for a shot that is held, wrong for one that is cut into and out of. `make_trailer.py --record` films it with `record.directory` (ADR-0123) and has ffmpeg encode the frames and the sound, with a title card after them: the menu's title and line in the game's font. The picture and the sound are the engine's alone.

## Consequences

**The house at 2560x1440, High, dynamic resolution on, 60 asked, on the RTX 3090** (the shipping build, five tours, 48,986 frames, vertical sync off):

| Room | Frames a second | Slowest hundredth | GPU ms | Render scale |
|---|---|---|---|---|
| Front court | 83 | 62 | 12.0 | 0.86 |
| Servants' corridor | 77 | 66 | 12.9 | 0.74 |
| Pantry | 78 | 68 | 12.7 | 0.73 |
| East corridor | 77 | 65 | 12.9 | 0.71 |
| Entrance hall | 79 | 64 | 12.6 | 0.71 |
| Dining room | 79 | 63 | 12.7 | 0.68 |
| Kitchen | 78 | 52 | 12.7 | 0.75 |
| Drawing room | 84 | 64 | 11.9 | 0.65 |
| Library | 78 | 64 | 12.7 | 0.72 |
| Study | 80 | 67 | 12.4 | 0.66 |
| Conservatory | 79 | 66 | 12.6 | 0.78 |
| Garden | 80 | 64 | 12.4 | 0.90 |
| Kennels | 78 | 62 | 12.7 | 0.84 |
| Portrait gallery | 77 | 58 | 12.9 | 0.76 |
| Upper corridor | 82 | 64 | 12.1 | 0.70 |
| Master bedroom | 77 | 64 | 12.9 | 0.71 |
| Bathroom | 78 | 60 | 12.8 | 0.76 |
| Nursery | 78 | 54 | 12.7 | 0.78 |
| Attic | 77 | 65 | 12.9 | 0.82 |
| Linen room | 78 | 65 | 12.7 | 0.84 |
| Cellar corridor | 94 | 55 | 10.5 | 0.72 |
| Wine cellar | 78 | 51 | 12.7 | 0.84 |
| Boiler room | 78 | 66 | 12.8 | 0.79 |
| Cellar workshop | 77 | 67 | 13.0 | 0.85 |
| Chapel | 77 | 66 | 12.9 | 0.81 |
| Tunnel | 82 | 67 | 12.2 | 0.89 |
| Boathouse | 78 | 61 | 12.8 | 0.90 |
| **The house** | **79** | **62** | **12.6** | **0.77** |

- **The aim is met**: 23 frames of 48,986 took a tenth longer than 16.7 ms, the worst 74 ms. Over the hall's tour, before and after: 72 to 77 frames a second with 10% of them late and the slowest hundredth at 31 to 35, against 79, none late, and 63. The render scale there was 0.67 to 0.74 from one run to the next, falling to 0.52 for late frames that were not the GPU's; it is 0.74.
- The picture is drawn at three quarters of 1440p on average and scaled up, at two thirds in the rooms with the most light (the drawing room, the study, the dining room). Native 1440p on High is not held: 47 to 60 frames a second.
- The GPU's passes read 0.2 to 1 ms less at the same size and the same four places (9.8, 11.5, 12.0 and 10.7 ms at two thirds, for 10.0, 12.4, 13.0 and 11.3). 5 MB of joint matrices are no longer uploaded each frame, which may be why; one run each, not looked into.
- Sound in the house follows the player: reverb and paths are found again 4 to 18 times a second, the worker's wait between rounds counted, instead of once in 0.2 to 9 seconds.
- Static geometry added to a scene's sound is heard at the next simulation, not at once; the tests that add a wall and listen still pass, as they simulate before they listen.
- `AudioTest.AWallAddedLaterJoinsTheOthers`, `AudioTest.ASoundOutOfHearingIsTracedAgainOnceItComesBack`, `ExtractScene.ThePartsOfABodyShareItsSkeleton`, `ExtractScene.PartsWithAMissingJointDoNotShareIt`, `SequenceTest.ASteadyPathMovesAtAnEvenPaceFromItsFirstFrame` and `FrameLogTest`.

## Not done

- **No release is tagged or published.** A `vX.Y.Z` tag drafts a public release (ADR-0038): that is the owner's to do, and `assets/Factory/LICENSE.md` still says the origin of the factory's free textures and sounds is not recorded, which only the owner can settle before the archive is given to anyone.
- **Every body is skinned and its acceleration structure refitted every frame**, wherever it is in the house: about 1.1 ms of the GPU's 12.6. Leaving out the bodies no ray can reach needs the cells (ADR-0159) to say so for rays, not only for the camera.
- **The house takes about 35 s to build**, spread over its thousand models; a game started again shares what was loaded and takes 5 (ADR-0167).
- **The render scale falls once, three to ten seconds into a flight**, in four of the five, for one to three seconds (to 0.63 from 0.73 in the hall): frames of 16 to 18.6 ms on the GPU, not looked into.
- **The trailer has the game's own sound and no music of its own**, and no voice. Its zombies stand where the level puts them: nothing in it is staged.
- The frame log's GPU time is of the last frame the GPU finished, a few frames behind the frame it is written beside.
