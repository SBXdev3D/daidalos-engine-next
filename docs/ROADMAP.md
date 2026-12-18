# Roadmap

*2026-12-18. Every step the open proposals plan, each once, in one order. The proposals keep the design of each step; this page keeps what comes before what. It replaces the order sections of the proposals, which each ordered only their own steps.*

Done: Phases 0 to 30 and steps 31.1 to 31.6 (ADR-0001 to ADR-0199). `OVERVIEW.md` holds the roadmap up to Phase 18; the phases after it were planned in `docs/proposals/`.

## The proposals

| File | Phase | Status | What it is about |
|---|---|---|---|
| `proposals/manor-feel.md` | 31 | Accepted; 31.1 to 31.6 done | The manor's feel: the house as the villain, then her |
| `proposals/manor-progression.md` | — | Draft | Every room before the master; step 0 moves the survival systems out of the factory's library |
| `proposals/manor-depth.md` | 32 | Draft | Marks that stay, power and darkness, the dead, things thrown, puzzles, notes, windows |
| `proposals/frame-performance.md` | 33 | Draft | A faster frame without a worse picture, and loading |
| `proposals/editor-whole-level.md` | 34 | Draft; three answers given | An editor that makes the whole level |
| `proposals/engine-features.md` | 35 | Draft | What the picture still lacks for interiors |
| `proposals/engine-systems.md` | 36 | Draft | Sound, interactions, AI, physics, records and loading |

A step keeps its number from its proposal (31.8, 36.6), so each can be found there. Where two proposals planned the same work, the step is one, named by both numbers, and the later proposal points to it.

## Rules

- **One step, one branch, one pull request, one ADR,** stacked, and the owner merges (as since Phase 20).
- **The owner's rule of 4 December 2026 (ADR-0185):** a step lands in the engine or `apps/game`; the manor only places it.
- **ADR numbers are given when the step is written,** not in a proposal: the next free number then.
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
| **A1. Step 0 + 36.7** The shared layer: interactables, inventory, map, puzzles and files to `apps/game`; the dead's states, senses and search to `scene` | about 3,500 moved, 800 new | — |
| **A2. 33.1** Measure: per-pass tables of the manor, a CPU zone profiler, loading split into its parts | 400 | — |
| **A3. 35.3** Other GPUs and Linux: RDNA, Arc, an 8 GB card, `validate_linux.sh`, lavapipe in CI | 300, and the hardware | — |
| **A4. 36.9, first half** Runs recorded and played again, checked twice in CI; parsers fuzzed | 1,400 | A1 |

### B. Her

| Step | Size | Waits on |
|---|---|---|
| **B1. 31.7** Her: breath by fear, heartbeat, her body's sounds, her voice | 1,200, and the voice lines | — |
| **B2. 31.8 + 36.6** Her hands, and things moved by hand: the flashlight in view, hands that reach, drawers and cupboards, doors pushed with her body, things held and heavy things pushed | 2,300, clips and furniture parts | A1 |
| **B3. 31.10 + 35.1** Her body, in mirrors and shadows, then her legs | 1,500 | 33.2 (F1) |

### C. The house's progression

| Step | Size | Waits on |
|---|---|---|
| **C1. `manor-progression.md`, the progression:** the new chain, the fixes, the balance | 700 and tests, the level, four files, five models | A1 |
| **C2. 36.9, second half** The bot that walks the house in CI; what playtests leave, over the map | 1,100 | A4, C1 |

### D. The dead and their senses

| Step | Size | Waits on |
|---|---|---|
| **D1. 36.3** The dead hear what she hears (Steam Audio's direct path) | 500 | A1 |
| **D2. 36.2** Floors that creak | 300 | D1 |
| **D3. 36.4** Crowds that avoid each other (Detour's crowd) | 800 | A1 |
| **D4. 32.2** Power and darkness: fuses, sight that takes the light | 800 | A1 |
| **D5. 36.1** Hiding places | 1,200 | D1, B1 |
| **D6. 32.3 + 35.7** The dead as the genre has them, and bodies between animation and ragdoll: the lunge, crawling, the grab, defence items, hit reactions, getting up | 3,200, clips | D3 |
| **D7. 32.4** Things thrown | 900 | D1, B2 |
| **D8. 36.5** A navigation mesh that changes, and links off it | 1,300 | D3 |

**An owner playthrough after D6,** as `manor-depth.md` planned after 32.3: the fight changes most there.

### E. A house that remembers and breaks

| Step | Size | Waits on |
|---|---|---|
| **E1. 32.1** Marks that stay: holes with depth, what comes off, frames knocked crooked, marks kept by room | 900 | — |
| **E2. 32.1 glass + 35.6** Things that break: glass, wood, china, plaster, cut in advance | 1,500, the cutting script | E1 |
| **E3. Doors** that hold, give and break: banged on (32.3), held by what is pushed in front (36.6), broken through (35.6), and the mesh that follows (36.5) | 500 | D6, D8, E2, B2 |
| **E4. 36.8** Sounds of things that slide, roll and creak on hinges | 600, recorded loops | B2 |
| **E5. 32.7** Outside the windows | 300, far scenery | — |

### F. Frame and loading

| Step | Size | Waits on |
|---|---|---|
| **F1. 33.2** Bodies that do not move: no skinning, no refit, no animation | 500 | A2 |
| **F2. 33.5** The frame's work on more than one core | 1,500 | A2, A4 (to check that runs stay the same), D3 (its path queue is the crowd's) |
| **F3. 33.6 + 36.10 + 36.5's cache** Loading: cooked assets in level archives, work spread over the workers, the navigation mesh cached | 2,300 | A2 |
| **F4. 33.3** DLSS Ray Reconstruction on NVIDIA | 1,200 | A3 |
| **F5. 35.8** Stochastic texture filtering | 400 | A2 |
| **F6. 33.4** Opacity micromaps, only if A2's capture asks for them | 900 | A2 |

### G. Picture

| Step | Size | Waits on |
|---|---|---|
| **G1. 35.2** Materials that are still missing: anisotropy, diffuse transmission, iridescence, specular, dispersion | 1,500 | A3 |
| **G2. 35.4** A second view: screens, and the editor's live panes | 2,500 | A2 |
| **G3. 35.5** Video on surfaces | 1,000 | G2 |
| **G4. 35.9** ReSTIR PT, on Ultra | 3,000 | A3, F4 (the denoiser decided) |

### H. Editor

| Step | Size | Waits on |
|---|---|---|
| **H1. 34.1** Gameplay with types (reflection) | 3,000 | A1 (the shared kinds register in `apps/game`) |
| **H2. 34.2** Scripts inside the editor | 2,500 | H1 |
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

## Order

Six waves. Within a wave, steps of different tracks can be stacked in any order their **Waits on** allows; the waves are the order between them. The reasons: what lowers the risk first, then what the player feels in every room, then the engine's depth.

1. **Foundations.** A1, A2, A3, then A4. Nothing the player sees, but everything after it is cheaper or safer: the code where it belongs, the times known, the other GPUs run, every run replayable.
2. **Her and the house's chain.** B1, B2, C1, F1, then B3, C2. I1 alongside. The end of Phase 31, and the progression the owner asked for; the bot checks it from then on.
3. **The dead.** D1, D2, D3, D4, D5, D6, then the owner's playthrough, then D7, D8. F2 once D3 is in. The fight, the senses and the ways to avoid them.
4. **A house that breaks, and loading.** E1, E2, E3, E4, E5, and F3. I2 and I3 alongside.
5. **The frame and the picture.** F4, F5, F6 if asked, G1, G2, G3, H7.
6. **ReSTIR PT.** G4, last, kept only if it beats High at the same time.

**The editor (H)** is its own track. H3, H4 and H5 wait on nothing and can go in any wave; H1 and H2 go after A1, H6 after C2. The owner chooses when, as for Phase 34.

**If only two waves are done:** 1 and 2.

## Sizes

| Track | Steps | Lines |
|---|---|---|
| A. Foundations | 4 | 2,900 new, 3,500 moved |
| B. Her | 3 | 5,000 |
| C. Progression | 2 | 1,800 |
| D. The dead | 8 | 9,000 |
| E. A house that breaks | 5 | 3,800 |
| F. Frame and loading | 6 | 6,800 |
| G. Picture | 4 | 8,000 |
| H. Editor | 7 | 11,400 |
| I. Content | 3 | 1,100 |
| **All** | **42** | **about 50,000 new, 3,500 moved** |

From 44 steps in the proposals to 42: five merges, and three steps added (the doors, the second half of 36.9, the live panes).

## Questions for the owner, all of them

**Before wave 2**
1. Progression: the seal, or not? (`manor-progression.md`)
2. Progression: the bolted garden stairs, from the kitchen or from the garden?
3. Progression: strict or soft (must every room be entered)?
4. Which GPUs can be borrowed or bought for A3, and is a cloud machine acceptable? (35.3)

**Before wave 3**

5. Do the dead get up again, unless their head is gone or they burn? (32.3, 35.7)
6. The grab's escape: alternating inputs, or one held button? (32.3)
7. Fuses: a real choice, or rooms lit one after another? (32.2)
8. Hiding places: in the manor, or kept for a later game? (36.1)
9. Telemetry from playtests, written locally only: yes? (36.9)

**Before wave 4**

10. Heavy things pushed in front of doors: wanted, or too much like a puzzle game? (36.6)

**Before wave 5**

11. Screens in the manor (a mirror or painting that shows another room), or for the editor first? (35.4)
12. Video: AV1 or Theora? (35.5)

**For the editor**

13. The scripting language: Python for the editor's tools, and Luau only if the game ever gets scripts? (34, open since 2026-12-15)
