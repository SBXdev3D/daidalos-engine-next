# Roadmap

*2026-12-18, with the owner's answers of the same day; elevators (Phase 37) and ladders (Phase 38) added on 2026-12-19; the rifle's hands and three more house acts (31.11, 31.12), and walking (Phase 39), on 2026-12-22; separate archives (Phase 40) on 2026-12-23; enemies that look like zombies (Phase 41) and that move like people (Phase 42) on 2026-12-26; hair (41.5 to 41.7) on 2026-12-27; cinematics (Phase 43) on 2027-01-02. Every step the open proposals plan, each once, in one order. The proposals keep the design of each step; this page keeps what comes before what. It replaces the order sections of the proposals, which each ordered only their own steps.*

Done: Phases 0 to 30 and steps 31.1 to 31.6 (ADR-0001 to ADR-0199), A0 (ADR-0201), A1 (ADR-0202), A2 (ADR-0206), A4 (ADR-0205), A5 (ADR-0204), A6 (ADR-0203), B1 (ADR-0236), B2 (ADR-0239), C1 (ADR-0208), C2 (ADR-0209), D1 (ADR-0211), D2 (ADR-0213), D3 (ADR-0210), D4 (ADR-0216), D9 (ADR-0212), D10 (ADR-0214), D11 (ADR-0215), D12 (ADR-0225), F1 (ADR-0207), J1 (ADR-0217), J2 (ADR-0218), J3 (ADR-0219), B4 (ADR-0220), B6 (ADR-0237), B7 (ADR-0238), D6 (ADR-0221, ADR-0222), E6 (ADR-0223), D8 (ADR-0224), D13 (ADR-0226), D14 (ADR-0227), D16 with D17 (ADR-0228), D18 in part (ADR-0229), D19 (ADR-0235), D20 (ADR-0230), and D21 with D22 (ADR-0231). `OVERVIEW.md` holds the roadmap up to Phase 18; the phases after it were planned in `docs/proposals/`.

## The proposals

| File | Phase | Status | What it is about |
|---|---|---|---|
| `proposals/manor-feel.md` | 31 | Accepted; 31.1 to 31.6 done; 31.11 and 31.12 added and answered | The manor's feel: the house as the villain, then her |
| `proposals/manor-progression.md` | — | Draft | Every room before the master; step 0 moves the survival systems out of the factory's library |
| `proposals/manor-depth.md` | 32 | Draft | Marks that stay, power and darkness, the dead, things thrown, puzzles, notes, windows |
| `proposals/frame-performance.md` | 33 | Draft | A faster frame without a worse picture, and loading |
| `proposals/editor-whole-level.md` | 34 | Draft; three answers given | An editor that makes the whole level |
| `proposals/engine-features.md` | 35 | Draft | What the picture still lacks for interiors |
| `proposals/engine-systems.md` | 36 | Draft | Sound, interactions, AI, physics, records and loading |
| `proposals/elevators.md` | 37 | Draft; answered | Floors that carry, movers, elevators; the factory's lift first |
| `proposals/ladders.md` | 38 | Draft; answered | Ladders climbed as people climb them: placed, hand over hand, on and off |
| `proposals/walking.md` | 39 | Draft; answered | The dead walk as people do: paths as curves, feet that carry the body, stairs, things in the way |
| `proposals/separate-archives.md` | 40 | Done (ADR-0203) | The engine, the manor and the factory, each its own archive in a release |
| `proposals/zombie-look.md` | 41 | Draft; four questions open | The manor's enemies look like zombies: faces, teeth, textures with relief |
| `proposals/natural-movement.md` | 42 | Agreed; two questions open | The enemies' movements from recordings of people, each their own |
| `proposals/cinematics.md` | 43 | Agreed; answered | Scenes inside the game, from the owner's storyboard videos: characters that act, a film's camera, one short scene as a trial |

A step keeps its number from its proposal (31.8, 36.6), so each can be found there. Where two proposals planned the same work, the step is one, named by both numbers, and the later proposal points to it.

## Rules

- **One step, one branch, one pull request, one ADR,** stacked, and the owner merges (as since Phase 20).
- **The owner's rule of 4 December 2026 (ADR-0185):** a step lands in the engine or `apps/game`; the manor only places it.
- **ADR numbers are given when the step is written,** not in a proposal: the next free number then.
- **Each step raises the version** in its own pull request, and its merge makes a release (ADR-0200).
- **Each step is measured** where it can cost frame time, with `frame-performance.md`'s tables once 33.1 has made them.
- **This page changes with the work:** a step done is struck out here with its ADR; a step added goes into its track and its wave.

## Steps merged

| One step | Was | Why |
|---|---|---|
| **31.10 + 35.1** Her body, in mirrors and shadows | 31.10 (her body), 35.1 (her body, seen by rays) | The same body; 35.1 adds how (`RayVisibility`) and the factory |
| **31.8 + 36.6** Her hands, and things moved by hand | 31.8 (drawers, doors pushed with her body), 36.6 (held things, heavy things pushed) | One way to touch the house |
| **Step 0 + 36.7** The shared layer | `manor-progression.md` step 0 (doors, inventory, puzzles to `apps/game`), 36.7 (the AI to the engine) | Both move code out of `sandbox_game` without changing behaviour; one move, one review |
| **32.1 glass + 35.6** Things that break | 32.1's glass that cracks, 35.6 (wood, china, plaster) | One system of kinds; glass is its first kind |
| **Doors** | 32.3's banging, 36.6's things pushed in front, 35.6's breaking, 36.5's obstacles | Four steps touched the same door; it is designed once, after its parts exist |
| **33.6 + 36.10 + 36.5's cache** Loading | 33.6 (in parallel, the screen), 36.10 (cooked assets), 36.5 (the navigation mesh cached) | One aim: the house under 15 s, then 8 |
| **32.3 + 35.7** The dead get up | Asked by both | One answer, one get-up |
| **31.7's breath + 36.1** | 36.1 holds her breath in hiding, 31.7 holds it near the dead | 31.7 makes the breath; 36.1 uses it |
| **31.7's voice + 36.8's voices** | Both planned her lines | 31.7 has them; 36.8 keeps only things' sounds |

## Tracks

Each track in its own order. **Waits on** names what must be merged first. Sizes are the proposals' guesses, in lines of C++ and Slang.

### A. Foundations: lower the risk of the rest

| Step | Size | Waits on |
|---|---|---|
| ~~**A0. 35.0** Linux CI that runs the GPU tests: a Vulkan 1.4 loader and validation layer, a skip that fails CI, the failures sorted out~~ Done (ADR-0201) | 150, and fixes | — |
| ~~**A1. Step 0 + 36.7** The shared layer: interactables, inventory, map, puzzles and files to `apps/game`; the dead's states, senses and search to `scene`~~ Done (ADR-0202) | about 3,500 moved, 800 new | — |
| ~~**A2. 33.1** Measure: per-pass tables of the manor, a CPU zone profiler, loading split into its parts~~ Done (ADR-0206); the tables of a ray-tracing card are still to be run | 400 | — |
| **A3. 35.3** Other GPUs and Linux, on rented cloud machines (answer 4): an RDNA 2 card (Azure's NGads V620; its quarter partition, 8 GB, stands for the 8 GB tier; whether its cloud driver exposes Vulkan ray tracing is checked first), an NVIDIA card other than the RTX 3090, Intel Arc if a cloud offers one; `validate_linux.sh` | 300, and the machines' hours | — |
| ~~**A4. 36.9, first half** Runs recorded and played again, checked twice in CI; parsers fuzzed~~ Done (ADR-0205) | 1,400 | A1 |
| ~~**A5. 36.11** Saves that outlive a level's changes: a format version and a level revision in every save (first, a few lines), migrations, a clear refusal, old saves loaded by the tests~~ Done (ADR-0204) | 400 | A1 |
| ~~**A6. 40.1** Three archives in each release: the manor, the factory, and the engine as its editor and tools (answer 25); what both games use moved to `assets/Shared`; each archive started alone before a release~~ Done (ADR-0203) | 500, a starter level | A1 |

### B. Her

| Step | Size | Waits on |
|---|---|---|
| ~~**B1. 31.7** Her: breath by fear, heartbeat, her body's sounds, her voice~~ Done (ADR-0236); her lines are for the owner to record (`voice-lines.md`) | 1,200, and the voice lines | — |
| ~~**B2. 31.8 + 36.6** Her hands, and things moved by hand: the flashlight worn on her chest, a hand that reaches and pinches, drawers and cupboards that open with one press, doors pushed with her body or held by the knob; one heavy bookcase, in the library, that hides a door (answer 10)~~ Done (ADR-0239), and her hand on doors made as a real one is (ADR-0241), and on furniture (ADR-0242); to be judged by playing | 2,100, clips and furniture parts | A1 |
| ~~**B3. 31.10 + 35.1** Her body, in mirrors and shadows, then her legs; and the ankle one of the dead catches from under a ladder (38.2)~~ Done (ADR-0243); to be judged by playing | 1,500 | 33.2 (F1) |
| ~~**B4. 38.1** Ladders, and a climb any body can do: rungs, the climb solver, anchors to get on and off~~ Done (ADR-0220), by IK alone: the CC0 libraries have no ladder | 900 | — |
| ~~**B5. 38.2** Her climb: on with the action button, hand over hand, the view and sounds from her body, over the top, the slide, let go by a jump or a blow; the old ladder box is gone; the manor library's ladder goes to a high shelf~~ Done (ADR-0240); to be played. An ankle caught from below came with her legs (ADR-0243) | 1,100, clips, sounds | B4, A1, B2 (her hands seen) |
| ~~**B6. 31.12** Hands on the rifle, as the handgun's: the hold solved from its shape, the bolt worked by hand after each shot, its magazine changed, the light clipped to her chest~~ Done (ADR-0237); to be judged by playing | 400, the scripts | — |
| ~~**B7** The words on the screen, as in a film: the manor's yellow message above the middle becomes off-white, smaller, low in the middle where subtitles are, with a soft shadow and no box, one at a time, fading in and out. And no text while one of the dead holds her: its weight throws the view to one side, and pushing the other way answers at once (its head forced back, her effort heard, the pad felt on that side), then it throws her the other way. Any fast pressing counts too, a little weaker. Only if she has not pushed after 2 s, and never again once she has broken free, two small arrows lean at the bottom. Holding the action button stays an option~~ Done (ADR-0238); to be judged by playing | 250 | — |
| ~~**B8** Her model, made anew after the owner's reference images: her face, a high ponytail, a leather jacket, torn jeans, boots, gear; a full model for cutscenes, a lighter one for play, a plain one for shadows~~ Done (ADR-0244) | 300, the model's scripts | — |
| ~~**B9** Her face: expressions after the owner's sheets, the inside of her mouth, blinks and glances, lips that follow what she says~~ Done (ADR-0245), with morph targets in place of bones; her lips wait for her recorded voice | 600, the scripts | B8, the owner's images |

### C. The house's progression

| Step | Size | Waits on |
|---|---|---|
| ~~**C1. `manor-progression.md`, the progression:** the new chain without the seal, the cellar reached by the kitchen with the garden stairs bolted from below, soft (answers 1 to 3); the fixes, the balance~~ Done (ADR-0208); to be played | 700 and tests, the level, four files, five models | A1 |
| ~~**C2. 36.9, second half** The bot that walks the house in CI; what playtests leave, over the map~~ Done (ADR-0209); the dead can now walk through doors, to be played | 1,100 | A4, C1 |

### D. The dead and their senses

| Step | Size | Waits on |
|---|---|---|
| ~~**D1. 36.3** The dead hear what she hears (Steam Audio's direct path)~~ Done (ADR-0211); to be played | 500 | A1 |
| ~~**D2. 36.2** Floors that creak~~ Done (ADR-0213); to be played | 300 | D1 |
| ~~**D3. 36.4** Crowds that avoid each other (Detour's crowd)~~ Done (ADR-0210); to be played | 800 | A1 |
| ~~**D4. 32.2** Power and darkness: fuses that light the wings one after another, no choice (answer 7); sight that takes the light~~ Done (ADR-0216); to be played | 600 | A1 |
| ~~**D6a. 35.7** Bodies between animation and ragdoll: hit reactions, limbs that hang, getting up; the dead get up again unless their head is gone (answer 5)~~ Done (ADR-0221) | 1,300, clips | D3 |
| ~~**D6. 32.3** The dead as the genre has them: the lunge, crawling, the grab escaped by alternating inputs (answer 6), defence items, banging on doors~~ Done (ADR-0222); to be played | 1,900, clips | D6a |
| **D7. 32.4** Things thrown | 900 | D1, B2 |
| ~~**D8. 36.5** A navigation mesh that changes, and links off it; the dead climb ladders with B4's solver~~ Done (ADR-0224); to be played | 1,300 | D3, B4 |
| ~~**D9. 39.1** Paths walked as curves: the crowd's corridor, steering ahead, slowing before turns and doorways~~ Done (ADR-0212); to be played | 600 | D3 |
| ~~**D10. 39.2** Feet that carry the body: root motion, stride warping, starts, stops and turns, leaning; the manor's dead first (answer 24)~~ Done (ADR-0214); to be played | 900 | A1, D9 |
| ~~**D11. 39.3** Stairs and slopes: her feet on steps moved into the engine for any body, stairs as an area, strides on the treads~~ Done (ADR-0215); to be played | 500 | A1 |
| ~~**D12. 39.4** Things in the way: light things pushed, silently (answer 23), heavy ones walked round, furniture cut by its footprint; open door leaves too, and a pair with one leaf shut (ADR-0209)~~ Done (ADR-0225); to be played | 500 | D9, D8 |
| ~~**D13. 41.1** One of the dead that looks like a zombie, finished: the butler, his head remade, teeth and gums behind a jaw that opens, dead eyes, 2048 textures with relief, torn clothes~~ Done (ADR-0226); judged good by the owner | 500 of scripts, the model | Questions 26 to 29, answered |
| ~~**D14. 41.2 + 41.3** The other five by the same way, each with its own decay, and variants so that no two met are alike~~ Done (ADR-0227); to be played | 200, five models | D13 |
| **D15. 41.4** The master and the dogs, to the same quality | the models | D13 |
| ~~**D16. 42.1** Movements of real people: walks of several strides, a wander and a hurry; the butler first, as a trial~~ Done (ADR-0228) | 400, 400 of scripts | D10 |
| ~~**D17. 42.2** The other five, each their own gait and stance~~ Done with D16 (ADR-0228); to be played | clips | D16, judged by the owner |
| **D18. 42.3** ~~The crawl, lying in wait, the drop to the floor and getting up~~ done, from generated movements (ADR-0229); the lunge, the hold, the blow and the claw from the floor | clips | A film of the owner acting them |
| ~~**D19. 42.4** Alive under the clip: breath, twitches, weight, uneven time~~ Done (ADR-0235); to be judged by playing | 500 | D16 |
| ~~**D20. 41.5** Hair: the engine's light on it put right (strand directions, highlights, soft edges), and the nurse's hair grown in matted locks from a painted scalp, as a trial~~ Done (ADR-0230); to be judged by the owner | 300 of scripts | D14 |
| ~~**D21. 41.6** The other five's hair the same way: short hair, a bob, a braid~~ Done (ADR-0231); to be judged by the owner | 200 of scripts, five models | D20, judged by the owner |
| ~~**D22. 41.7** Long hair that hangs and swings: the nurse, the maid, the guest's braid, the heroine's ponytail; on the living, on the fallen, and on a head that is off~~ Done (ADR-0231); to be judged by the owner | 500 | D20 |

D5 is left free: hiding places (36.1) wait for a later game (answer 8), see *Later* below.

**An owner playthrough after D6,** as `manor-depth.md` planned after 32.3: the fight changes most there.

### E. A house that remembers and breaks

| Step | Size | Waits on |
|---|---|---|
| **E1. 32.1** Marks that stay: holes with depth, what comes off, frames knocked crooked, marks kept by room | 900 | — |
| **E2. 32.1 glass + 35.6** Things that break: glass, wood, china, plaster, cut in advance | 1,500, the cutting script | E1 |
| **E3. Doors** that hold, give and break: banged on (32.3, done with D6: ADR-0222), broken through (35.6), and the mesh that follows (36.5). No barricades: a heavy thing is pushed once, for a hidden door or a puzzle (answer 10) | 400 | D6, D8, E2 |
| **E4. 36.8** Sounds of things that slide, roll and creak on hinges | 600, recorded loops | B2 |
| **E5. 32.7** Outside the windows | 300, far scenery | — |
| ~~**E6. 31.11** What the house does, more: blood that runs down a wall (a decal that flows, its stain staying, answer 22), chandeliers hung from a joint that sway with their light, lights that flicker and buzz~~ Done (ADR-0223); to be played | 1,100, decals, sounds | A1 (the house's acts in `apps/game`) |

### F. Frame and loading

| Step | Size | Waits on |
|---|---|---|
| ~~**F1. 33.2** Bodies that do not move: no skinning, no refit~~ Done (ADR-0207); to be measured on a ray-tracing card | 500 | A2 |
| **F2. 33.5** The frame's work on more than one core | 1,500 | A2, A4 (to check that runs stay the same), D3 (its path queue is the crowd's) |
| **F3. 33.6 + 36.10 + 36.5's cache** Loading: cooked assets in level archives, work spread over the workers, the navigation mesh cached | 2,300 | A2 |
| **F4. 33.3** DLSS Ray Reconstruction on NVIDIA | 1,200 | A3 |
| **F5. 35.8** Stochastic texture filtering | 400 | A2 |
| **F6. 33.4** Opacity micromaps, only if A2's capture asks for them | 900 | A2 |
| **F7. 33.7** Textures streamed under the card's memory budget: small mips always there, the rest by what the shaders (rays included) ask for, the cells prefetched, faded in | 1,500 | F3 (cooked archives), A2 |

### G. Picture

| Step | Size | Waits on |
|---|---|---|
| **G1. 35.2** Materials that are still missing: anisotropy, diffuse transmission, iridescence, specular, dispersion | 1,500 | A3 |
| **G2. 35.4** A second view, for the editor (answer 11): its live panes and the effect preview first; screens in a game later, on the same views | 2,500 | A2 |
| **G3. 35.5** Video on surfaces, in AV1 through dav1d (answer 12) | 1,000 | — |
| **G4. 35.9** ReSTIR PT, on Ultra | 3,000 | A3, F4 (the denoiser decided) |

### H. Editor

| Step | Size | Waits on |
|---|---|---|
| **H1. 34.1** Gameplay with types (reflection) | 3,000 | A1 (the shared kinds register in `apps/game`) |
| **H2. 34.2** Scripts inside the editor, in Python; Luau only if a game ever gets scripts (answer 13) | 2,500 | H1 |
| **H3. 34.4** Editing several entities | 700 | — |
| **H4. 34.6** Animation tools | 2,500 | — |
| **H5. 34.3** Hot reload | 1,200 | — |
| **H6. 34.5** Seeing what the game does: profiler, the dead's states, physics, light | 1,500 | A2, A1 (the AI's components), C2 (the playtests' records) |
| **H7. Live panes and the effect preview** | small | G2 |

### I. Content only

No engine work; made by the owner or by the content scripts, when the systems they use exist.

| Step | Size | Waits on |
|---|---|---|
| **I1. 31.9** The servants' routines, and the house in the notes | clips, notes | — |
| **I2. 32.5** Puzzles in the hand | 600 | — |
| **I3. 32.6** Notes as paper | 500, fonts, paper | — |

### J. Floors that move

| Step | Size | Waits on |
|---|---|---|
| ~~**J1. 37.1** Floors that carry: characters ride what moves under them, at their own speed for footsteps and noise~~ Done (ADR-0217) | 250 | — |
| ~~**J2. 37.2** Movers: stops, easing, children carried, what is in the way, a `ride` cue, saved, shown in the editor~~ Done (ADR-0218) | 900 | J1 |
| ~~**J3. 37.3** Elevators: the factory's lift room made to work, an open platform cut out of the static mesh (answers 14, 16); cars with doors in a test level; calls and a panel, sounds, the map~~ Done (ADR-0219) | 1,000, a car, sounds | J2, A1 (the doors in `apps/game`) |

The dead do not ride (answer 15): 37.4 is put aside, see *Later*.

### K. Cinematics

`cinematics.md`. Asked for by the owner on 2027-01-02, from storyboard videos made with an AI: references followed shot by shot, not converted.

| Step | Size | Waits on |
|---|---|---|
| ~~**K1. 43.1** Characters act in a sequence: a clip, a walk to a place, a look, a thing taken; a line said; her full model while a scene shows her~~ Done (ADR-0246) | 1,200 | B9 |
| **K2. 43.2** A film's camera: a lens per key and zoom, focus that follows, a camera fixed to what moves, from play to scene and back | 700 | B9 |
| **K3. 43.3** Scenes as part of the game: skipped without losing what they change, never in a fight or in the middle of a save, walked by the bot | 500 | K1 |
| **K4. 43.4** Made shot by shot: tracks in the editor, a storyboard's frame over the view, a script that cuts the video into shots | 900, the script | K1, K2 |
| **K5. 43.5** Her first steps in the manor, from outside, with words: 10 to 20 s, as a trial, judged by the owner before any other | content | K1, K2, the owner's storyboard and her line recorded |

### Later

Put aside by the owner's answers; kept in their proposals.

- **36.1 Hiding places** (`engine-systems.md`): for a later game (answer 8). 31.7's breath, held near the dead, stays.
- **Screens in a game** (35.4's `screen` component): after the editor's views (answer 11).
- **37.4 The dead ride** (`elevators.md`): the dead do not ride lifts (answer 15).

## Order

Six waves. Within a wave, steps of different tracks can be stacked in any order their **Waits on** allows; the waves are the order between them. The reasons: what lowers the risk first, then what the player feels in every room, then the engine's depth.

1. **Foundations.** A0 first, then A1, A2, A3, then A4 and A5. A6 at any time after A1, and before F3, which packs the assets by level. Nothing the player sees, but everything after it is cheaper or safer: the code where it belongs, the times known, the other GPUs run, every run replayable.
2. **Her and the house's chain.** B1, B2, C1, F1, B3, C2. I1 alongside. B4 and B5 are done. B6 and E6 here as well: they end Phase 31 with the rest of `manor-feel.md`, and B6 waits on nothing. B7, asked for later, is done. The end of Phase 31, and the progression the owner asked for; the bot checks it from then on.
3. **The dead.** D1, D2, D3, D9, D10, D11, D4, D6, then the owner's playthrough, then D7, D8, D12. D13 as soon as its questions are answered, as it touches no other step's code; D14 and D15 after the owner has judged it. D16 as a trial, then D17 to D19 once the owner has judged that. D20 as a trial, then D21 and D22 the same way. The dead walk as people do (D9 to D11) before the playthrough, where they are watched most closely. F2 once D3 is in. The fight, the senses and the ways to avoid them.
4. **A house that breaks, and loading.** E1, E2, E3, E4, E5, and F3. I2 and I3 alongside.
5. **The frame and the picture.** F4, F5, F6 if asked, F7, G1, G2, G3, H7. F7 moves earlier if A3 shows the 8 GB card running out of memory.
6. **ReSTIR PT.** G4, last, kept only if it beats High at the same time.

**Floors that move (J)** are their own track. All three steps are done: the factory's lift works.

**Cinematics (K)** are their own track, after B9 (the owner's choice: she speaks in the first scene): K1, K2, then K5 as a trial, as that shows soonest whether the way works; K3 and K4 once the owner has judged it, before a second scene.

**The editor (H)** is its own track. H3, H4 and H5 wait on nothing and can go in any wave; H1 and H2 go after A1, H6 after C2. The owner chooses when, as for Phase 34.

**If only two waves are done:** 1 and 2.

## Sizes

| Track | Steps | Lines |
|---|---|---|
| A. Foundations | 7 | 3,950 new, 3,500 moved |
| B. Her | 9 | 8,350 |
| C. Progression | 2 | 1,800 |
| D. The dead | 18 | 11,700 |
| E. A house that breaks | 6 | 4,800 |
| F. Frame and loading | 7 | 8,300 |
| G. Picture | 4 | 8,000 |
| H. Editor | 7 | 11,400 |
| I. Content | 3 | 1,100 |
| J. Floors that move | 3 | 2,150 |
| K. Cinematics | 5 | 3,300 |
| **All** | **71** | **about 64,750 new, 3,500 moved** |

From 44 steps in the proposals to 41: five merges, three steps added (the doors, the second half of 36.9, the live panes), and hiding places put aside. Phase 37's four steps and Phase 38's two, added after, less 37.4 put aside (answer 15), make 46; 31.11 and 31.12, added on 22 December, make 48; Phase 39's four steps, added the same day, make 52; A0 (35.0), added the same day, makes 53; F7 (33.7), added the same day, makes 54; A5 (36.11), added on 23 December, makes 55; A6 (40.1), added the same day, makes 56; Phase 41, added on 26 December as three steps, makes 59; Phase 42, added the same day as four, makes 63; B7, asked by the owner on 31 December, makes 64; B8 and B9 (her model and her face) and Phase 43 as five, added by 2 January 2027, make 71.

## The owner's answers (2026-12-18)

| | Question | Answer | What it changes |
|---|---|---|---|
| 1 | Progression: the seal? | No | The gauge sheet moves to the wine cellar; the workshop is a save room passed on the way (C1) |
| 2 | The bolted stairs: kitchen or garden? | The kitchen | The cellar is reached by the kitchen's stairs; the garden stairs are bolted from below and found as a shortcut (C1) |
| 3 | Strict or soft? | Soft | Only the chain forces rooms; the chapel does not check the map (C1) |
| 4 | Which GPUs for A3? | None borrowed: cloud machines | A3 rents them (A3) |
| 5 | Do the dead get up? | Yes | Unless their head is gone or they burn (D6) |
| 6 | The grab's escape? | Alternating inputs | (D6) |
| 7 | Fuses? | Lit one after another | No choice between wings; a sequence (D4) |
| 8 | Hiding places? | Later | 36.1 put aside for a later game (*Later*) |
| 9 | Telemetry from playtests? | Yes | Written locally only (C2) |
| 10 | Heavy things pushed in front of doors? | Only once, for a hidden door or a puzzle | No barricades against the dead (B2, E3) |
| 11 | Screens: the manor or the editor? | The editor | The second view serves the editor first (G2, H7) |
| 12 | Video: AV1 or Theora? | AV1 | Through dav1d (G3) |
| 13 | Python for the editor, Luau only for game scripts? | Yes | (H2) |

## The owner's answers (2026-12-21)

| | Question | Answer | What it changes |
|---|---|---|---|
| 14 | Elevators: where is the first lift? | The factory | Its lift room's platform is cut out of the static mesh and made to work (J3) |
| 15 | Do the dead ride lifts? | No | 37.4 put aside (*Later*); a lift is a way to leave them (J3) |
| 16 | Which kinds of lift? | Any; the factory's is an open platform | The factory gets a platform with no doors; the test level has a car with doors (J3) |
| 17 | Ladders: clips? | CC0 only | The CC0 libraries checked first; without a ladder in them, the climb is IK alone (B4, B5) |
| 18 | Getting on a ladder? | The action button | Walking into one no longer starts a climb (B5) |
| 19 | Where are the first ladders? | The manor's library | Its ladder prop becomes climbable, to a high shelf (B5) |

## The owner's answers (2026-12-22)

| | Question | Answer | What it changes |
|---|---|---|---|
| 20 | The rifle's light? | Clipped to her chest | Both hands stay on the rifle; its light moves with her body (B6) |
| 21 | The rifle's reload? | Its box magazine is changed (a stripper clip was the first answer) | In 3 s, as the game reloads now; no reload by single rounds (B6) |
| 22 | Blood on the walls? | It stays | The stain is saved with the house's act, dry (E6) |
| 23 | Walking: a chair knocked over by the dead? | Silent | Seen, not heard; no noise for her or the dead (D12) |
| 24 | Which dead walk the new way first? | The manor's | On her rig, with root-motion clips; the factory's hazmat zombie keeps today's walk (D10) |

## The owner's answers (2026-12-23)

| | Question | Answer | What it changes |
|---|---|---|---|
| 25 | The engine published apart: the editor, or a kit for programmers? | The editor and its tools | The engine's archive opens and makes levels; no compiled libraries (A6) |

## Open questions

The enemies' look (`zombie-look.md`), answered on 2026-12-26:

| | Question | Answer |
|---|---|---|
| 26 | Where does the sculpted head come from: Blender scripts on today's heads, a free model whose licence allows it, or one bought or made by an artist? | Scripts, on today's heads |
| 27 | How far gone are they: freshly dead, some weeks, almost skeletons? | A few weeks |
| 28 | Missing eyes, open cheeks, bare skull: wanted, or too much? | Wanted, on only a few |
| 29 | The factory's hazmat zombie: left, or done as well? | Left |
