# ADR-0205: Runs recorded and played again

- **Status:** Accepted
- **Date:** 2026-12-24
- Step A4 of the roadmap: the first half of 36.9 of `docs/proposals/engine-systems.md`. The bot that walks the house and what a playtest leaves are step C2.

## Context

A zombie that sticks or a body through a wall is seen once, by a player, and cannot be shown again. The steps that put the frame's work on more cores (33.5) also need to prove that they change nothing.

The game was close to repeatable already: physics runs on one thread at a fixed step, and the navigation holds no clock. Four generators took their seed from the machine: the level's animated props, the weapons, and two banks of sounds.

## Decision

- **A run is what goes into it, not what comes out:** the input's events, each frame's time to the last bit, the seed, the settings that change play, and the text of the save it began from. `run.record <file>` writes it as text; `run.play <file>` plays it again, and then hands the game to the player, or quits with `run.play_quit`.
- **A run is one level, from its first frame.** Loading takes as many frames as the machine needs, so each level built begins a run of its own, in a numbered file. The input starts with nothing held.
- **Each frame is written before it is played,** so that the file of a crash holds the frame that crashed.
- **Chance comes from the scene.** `Scene::Seed` is given before the level is built, and every generator of what a run keeps starts from `Scene::NextSeed`. `std::random_device` only makes the first seed.
- **What is compared, once a second of the game's:** a hash of where each entity is with all under it, and every value a save would keep, as text. The recording holds them, so playing it is the test. An error names the first values that differ, with the frame.
- **A run never touches the player's files:** its saves go to `<file>.saves`, and its settings are not saved.
- **Drawing and sound are left out.** They take what they need from the game and give nothing back. Marks left by particles come back from the GPU a few frames late, and stay decals.
- **The parsers are given damaged files** by an ordinary unit test: the project's own files with words, pieces and bytes changed by a fixed seed. It runs in every build, and under AddressSanitizer in CI. `DAI_FUZZ_ROUNDS` makes it longer.

## What the damaged files found

- A number past a float's range was read as infinite, and the editor then wrote a level that could not be read back. Levels, effects, ragdolls, sequences and import settings now refuse numbers beyond 1e18.
- The light profiles' reader and two cues of the sequences turned such numbers into whole ones, which is undefined. They are refused or bounded.

## How it is kept true

Three runs are recorded and played again in CI: the manor from the 0.1.0 save, the first person's moves in the test room, and the factory with its zombies.

## Consequences

- A new system draws its chance from `Scene::NextSeed`, and must not let the frame at which a worker finishes change the game.
- Another build may play a run otherwise. It says so, and plays it.
- The pointer's places in the menus are the window's: a run whose menus were clicked needs a window of the same size, and says so.
- What the developer tools change during a run is not recorded.
- A run is not filmed: its frames have their own times.

## Alternatives considered

- **Recording the state of each frame,** as a film of the game: it shows what happened, and cannot say why.
- **libFuzzer:** it finds more by watching which code runs, and needs Clang, its own programs and a store of files. It can be added on the same functions.
- **Real runs kept in the repository:** any change to the level or the game makes them another run. CI records its own.
