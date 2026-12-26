# Proposal: the engine beyond the picture, Phase 36

*2026-12-18. Draft for the owner, who asked to extend `engine-features.md` (Phase 35, the picture) to what is not seen: sound, interactions, physics, AI, speed, tools. Read from the code (`engine/audio`, `engine/physics`, `engine/navigation`, `scene::Perception`, `SaveGame`, the zombies' brain in `apps/sandbox/src/Combat.cpp`), the ADRs and articles online. Nothing here is measured; sizes are guesses from reading the code.*

*It follows the owner's rule of 4 December 2026 (ADR-0185): every step lands in the engine or `apps/game`, and the manor only places it. It leaves out what is planned already: throwing, the grab, fuses and darkness (`manor-depth.md`, Phase 32); physics, animation and paths on several cores, and loading in parallel (`frame-performance.md`, 33.5 and 33.6); scripts, hot reload and the AI's debug views in the editor (`editor-whole-level.md`, Phase 34); things that break and bodies between animation and ragdoll (`engine-features.md`, 35.6 and 35.7).*

## Where things are

The systems a game needs exist and talk to each other (`ASSESSMENT.md`): Steam Audio with occlusion, reverb and pathing (ADR-0065, ADR-0066), a mix with loudness (ADR-0190), Jolt with joints, ragdolls and cloth (Phase 21, ADR-0130, ADR-0186), Recast and Detour (ADR-0069), perception and a utility chooser (ADR-0070), the house's mind (ADR-0194), saves written to a temporary file and renamed (`SaveGame.cpp`). What is thin:

- **The player has few ways to avoid a fight.** She runs, shoots, or closes a door. There is nowhere to hide, nothing to move in the way, and her steps make the same noise on every board.
- **The dead walk one by one.** Each follows the corners of its `FindPath` and does not avoid the others; the mesh changes only where a door shuts (`NavMesh::SetBlocked`); there is no way through a window, a hole in a floor or a vent.
- **The dead do not hear what she hears.** `Perception::Hears` compares the length of the walked path with the noise's reach, and a shut door leaves a quarter of the reach whatever it is made of. She hears through Steam Audio, with materials, transmission and occlusion. Each noise also costs one `FindPath` per zombie that might hear it.
- **The zombies' brain is in the factory's app:** 2,600 lines of `Combat.cpp` in `apps/sandbox`, shared by the manor through `sandbox_game`.
- **Playtests are played, not recorded.** Six owner playtests (ADR-0187 to ADR-0192) were tuned from what the owner saw. `app::InputScript` plays scripted inputs, and `renderer.log_frames` logs frames, but no run can be played again as it was, and nothing says where players die.
- **The house loads in 35 seconds** (ADR-0167) from 1 GB of files, and builds its navigation mesh at every load (`Factory.cpp`), though sound's pathing is already cached (ADR-0066).

## Plan

Ten steps, each one branch, one pull request and one ADR, stacked.

### 36.1 Hiding places

- **A level entity tagged `hide`** (a wardrobe, a bed, under the stairs, behind a curtain) is entered and left with the action button (ADR-0180), with a short clip or a camera move, and the view from inside through its gap.
- **Perception:** the player hidden is not seen, unless a zombie saw her go in, and is heard only by her breath when one is near (31.7's breath, which she holds near the dead; here held with a button for a few seconds at a cost).
- **The AI:** a zombie that lost her searches the hiding places near where she was last heard, one or two, not all: the house's mind (ADR-0194) chooses how hard. Found, she is pulled out.
- **The house's mind** counts hiding as a rest only if nothing searches.
- Shared by any game in `apps/game`; the factory gets lockers.

**Size:** medium. About 1,200 lines, two clips (in, out) and the AI's search. **Risk:** hiding that is always safe; the search is tuned by playing.

### 36.2 Floors that creak

*Done (ADR-0213). A box of loose boards, not a whole floor or a surface's flag.*

- **A `creak` volume** on a floor (or a surface's flag, as `surface` already sets footsteps' sounds, ADR-0067): walking over it at speed plays a creak and makes a noise (`Noise`, ADR-0070) at the loudness of ADR-0190.
- Walking slowly makes none; running makes a louder one. The manor's upper floor and the gallery get them by plan.
- The house's mind may play a creak with no one there (ADR-0195's events).

**Size:** small. About 300 lines and a few recorded creaks.

### 36.3 The dead hear what she hears

*Done (ADR-0211), asked of the physics and not of the sound world.*

- `Perception::Hears` asks the sound world for the direct path between the noise and the zombie: distance, occlusion and transmission through the acoustic materials (ADR-0065), and the pathing's way round (ADR-0066). A gunshot behind a heavy door is muffled for the dead as it is for her; a thin door lets more through.
- The navigation mesh stays for where to go, not for what is heard; the `FindPath` per noise and listener goes.
- Run on the sound world's worker (ADR-0066), a frame late, for the zombies within the noise's reach.

**Size:** small to medium. About 500 lines. Cheaper than today for a gunshot heard by six. **Risk:** the dead hear through walls they could not before; the reaches are tuned again.

### 36.4 Crowds that avoid each other

*Done (ADR-0210).*

- **Detour's crowd** (`dtCrowd`, in the Detour the engine has) moves the dead: each a crowd agent with its speed and radius, local avoidance between them, paths corrected as they go.
- The game sets targets; the crowd gives velocities; the character controllers (Jolt) still move the bodies, so the physics stays as it is.
- Paths are asked through the crowd, spread over frames, which covers part of 33.5's queue.
- How a body walks the crowd's paths (as curves, with feet that carry it, on stairs, round what is in the way) is `walking.md`'s (39.1 to 39.4, the roadmap's D9 to D12).

**Size:** medium. About 800 lines.

### 36.5 A navigation mesh that changes, and ways off it

*Done (ADR-0224), but the cache on disk, which stays with F3. The tiles are built by the engine, not by Detour's tile cache, which has no heights for stairs.*

- **Obstacles at run time:** Detour's tile cache rebuilds the tiles under a box or a cylinder when one is added, moved or taken away. A wardrobe pushed in front of a door (36.6), a fallen bookcase, broken furniture (35.6), a barricade: the dead go round or stop.
- **Ways off the mesh:** off-mesh links placed in the level (an entity tagged `link`, from, to, kind): a window climbed through, a drop from the floor above through a hole, a vent crawled through, a ladder. Each kind plays its clip. The house's servants (ADR-0196) come from where she does not look.
- **Lifts** would be one more kind of link, `lift`, with a wait and a ride: `elevators.md`'s 37.4, put aside, as the dead do not ride (its answer 2).
- **Ladders** are climbed with `ladders.md`'s solver (38.1, the roadmap's B4), so the dead's hands and feet are on the rungs as hers are.
- **Cached on disk** (built with 33.6 and 36.10 as the roadmap's loading step, `docs/ROADMAP.md`): the mesh and its tiles are written with the level's hash, as sound's pathing already is (ADR-0066), and read at load when the level has not changed.

**Size:** medium to large. About 1,500 lines, three clips (climb in, drop, crawl). **Risk:** the tile cache changes how the mesh is built; the doors' `SetBlocked` moves onto it.

### 36.6 Things moved by hand

*Merged into 31.8 (`manor-feel.md`), whose drawers and doors pushed with her body are the same work; what this step added (things held through a joint, heavy things pushed, the `moves` tag) is written there. A heavy thing in front of a door is part of the roadmap's Doors step. See `docs/ROADMAP.md`.*

### 36.7 The AI in the engine

*Done with `manor-progression.md`'s step 0, as the roadmap's A1: ADR-0202 says how. The hunters are functions called for one body after another, not systems. They search and wait for a noise to come forever once they have begun, for a tie between two scores that the move kept: the first of the steps that change the AI should break it.*

- The zombies' states, senses and search move out of `apps/sandbox/src/Combat.cpp` into `scene` (or a new `ai` part of it): a component for what a body knows (seen, heard, last place, where it searched), one for its state, and the systems that update them on the fixed step.
- What is the factory's (its breeds, its alarms) stays in the factory; what any game with the dead needs (perception, search, hiding places, crowds, links) is in the engine.
- **The editor** shows a body's state, what it heard and its path (34.5 asks for this; it reads the components).
- Tests of the states as unit tests, without a level.

**Size:** large, mostly moved. About 2,000 lines moved and 600 new. No behaviour changes; best done before 36.1 and 36.4, after `manor-progression.md`'s step 0.

### 36.8 Sounds of things that move

- **Contacts that last:** a body sliding or rolling on another plays a loop by both surfaces (ADR-0125's surfaces), its volume and pitch by speed: a dragged chair, a bottle rolling, a crate pushed.
- **Hinges that creak:** a door's or a cabinet's hinge plays a creak by its angular speed, slow is longer; a door the house moves (ADR-0195) is heard before it is seen.
- **Voices:** her lines are 31.7's (`manor-feel.md`). The faces' visemes, for a face that is seen, wait until a character speaks on screen.

**Size:** small to medium. About 600 lines, recorded loops (Freesound CC0, as ADR-0189).

### 36.9 Runs played again, and what playtests leave

*Done: the runs and the parsers (ADR-0205), the bot and what a playtest leaves (ADR-0209).*

- **A run recorded:** the inputs, their frame times and the seeds, from a new game or a save. Played again, the same frames give the same run: Jolt is deterministic in one build; every random number the game draws comes from a seed the recording keeps (what does not is found and fixed by this step). A crash, a stuck zombie or a body through a wall is played again on demand.
- **What breaks the same run** is found by playing every recording twice in CI and comparing the state each second: threads (33.5), the order of active bodies, uninitialised values.
- **What a playtest leaves:** a local file per run (time per room, where she was hurt and died, shots and rounds, the house's menace over time) and a view of it over the map, several runs at once. Nothing leaves the machine.
- **A bot that walks the house** in CI: from the start, it goes where the navigation mesh lets it, uses what it carries on what takes it, and reports a room it cannot reach, a key it cannot find, a puzzle it cannot open. It checks `manor-progression.md`'s chain after every edit of the level.
- **The parsers fuzzed** (levels, saves, effects, ragdolls, text tables), the class of bug AddressSanitizer found in ADR-0091.

**Size:** large. About 2,500 lines. **Risk:** keeping a run exact; what is not exact is found by CI, not by hand, and written in the ADR.

### 36.10 Loading: assets made ready once

- **Cooking:** a tool turns each glTF and its KTX2 textures into one binary file ready to upload (vertices and indices as the GPU takes them, materials resolved, the transcoded textures for the GPU's format), compressed with zstd, kept beside the source and made again when the source changes.
- **One archive per level** in the release, read with one open and few seeks; the development build still reads the sources.
- **Later:** `VK_EXT_memory_decompression` (GDeflate on the GPU) where the driver has it, for the textures, after 33.6 shows that reading and decoding are what is left.
- Aim with 33.6: the house under 15 s, then under 8.

**Size:** medium to large. About 1,800 lines. **Risk:** two paths for assets; the cooked one is tested in CI against the source.

### 36.11 Saves that outlive a level's changes

*Added 2026-12-23 at the owner's request. Done: ADR-0204, which says what differs from this page.*

**Where things are:** a save is `key = value` text; the level is made anew and what was kept is put back on it (ADR-0072). The save carries no version. Loaded into a changed level, it "puts back what it can find by its keys and ignores the rest", by choice. That is enough when a chair comes or goes; it is not when what the story needs is renamed or moved: a key already taken could lie there again, a door opened could be locked, and nothing says so.

- **Versions in every save, first:** the save format's version, and the level's name and revision. The revision is a number in the level file, raised by whoever changes something a save knows; it is not the level file's own `version`, which is the format's. A few lines, worth having before the rest: without them a later build cannot tell what an old save was made with.
- **Migrations, in the engine** (`scene::SaveData`): each takes a save from one version to the next by renaming, moving or dropping keys, and they run in order on the text before anything is put back. The format's are the engine's, in code.
- **The level's are data:** a short list per revision beside the level ("entity 42 is now 57", "this item is now in the library"). The manor supplies only this list.
- **The game's keys** (health, inventory, difficulty, the dead) are migrated by the game, in `apps/game` once A1 has moved them.
- **What could not be put back is reported:** `LoadScene` returns the keys it found no place for, and logs them. A save from a newer build, or one with no way to this one, is refused with a clear message in the load menu, not half restored. The file is never changed by loading it.
- **Saves made before this step** have no version, and are read as version 0.
- **Tests:** a few saves made by earlier builds are kept in the repository and loaded by every later one; a renamed entity keeps its state; a save from a newer version is refused.

**Size:** small. About 400 lines. **Risk:** a level changed and its revision not raised; a test compares the level's saved entities with the list recorded at its last revision, and fails when one is gone with no migration.

## Not now

- **Controller features through SDL3:** the DualSense's triggers and haptics, gyro aiming. Rumble exists (ADR-0076). Worth a small step when the game is played with a pad.
- **A choice of HRTF:** Steam Audio reads SOFA files; an option, with a speakers or headphones mode. Small; with the next options pass.
- **Convolution reverb** from baked probes on an Ultra audio preset: the parametric reverb (ADR-0066) holds.
- **Floating things** (Jolt's buoyancy) and **Jolt's soft bodies** (cushions, a mattress): when a level has deep water or needs them.
- **Lower input latency** (`VK_KHR_present_wait`, a low-latency mode): measured first.

## Order

*The order across all proposals is now in `docs/ROADMAP.md`; what follows is this proposal's own reasoning, kept for reference.*

36.2 and 36.3 first: small, and they change every encounter. Then 36.7 (the AI moved, no change), 36.1 and 36.4 on it. Then 36.9's recording and bot, which make each later playtest worth more. Then 36.5 with 36.6, 36.8, and 36.10 with 33.6. 36.11 any time after 36.7, and before anyone keeps a save from one build to the next.

If only two steps are done: 36.1 and 36.3.

## Sizes

11 steps. About 13,400 lines of C++, of which 2,000 moved; five clips, recorded creaks and loops.

## Risks

- **Too many ways to avoid a fight** for a 30 to 45 minute demo: as in `manor-depth.md`, each is met early on the main route and used more than once, or cut.
- **Determinism** (36.9) conflicts with 33.5's threads; 36.9 goes after 33.5 or checks it.
- **The AI moved** (36.7) while Phase 32 changes it: done between them, not during.

## Questions for the owner

1. **Hiding places:** in the manor (wardrobes, beds), or kept for a later game?
2. **Telemetry:** written locally only, for the owner's playtests: yes?
3. **Things pushed in front of doors** (36.6): wanted, or too much like a puzzle game?

## The owner's answers (2026-12-18)

1. **Hiding places:** later, for another game; 36.1 is put aside.
2. **Telemetry:** yes, written locally only.
3. **Things pushed in front of doors:** only once, to reveal a hidden door or for a puzzle; no barricades against the dead.

## Sources

- *The Perfect Organism: the AI of Alien: Isolation* (a director that knows, a creature that must find out): https://www.gamedeveloper.com/design/the-perfect-organism-the-ai-of-alien-isolation
- Steam Audio, programmer's guide (direct path, transmission, SOFA HRTFs): https://valvesoftware.github.io/steam-audio/doc/capi/guide.html
- Jolt Physics, release notes (determinism, soft bodies): https://jrouwe.github.io/JoltPhysics/md__docs_2_release_notes.html
- Recast and Detour (crowd, tile cache, off-mesh connections): https://github.com/recastnavigation/recastnavigation
- Vulkan, `VK_EXT_memory_decompression`: https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_memory_decompression.html
