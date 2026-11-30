# ADR-0140: The shared game library, and the manor's own app

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 24.1 of the manor (`docs/proposals/manor.md`). The manor is a second game beside the factory, in its own executable. The factory's game was one library, `sandbox_game` (ADR-0110), with three kinds of code mixed together:

- what every game needs: the menus and options, controls that players rebind, the loading screen, captions, saves' keys, photo mode and the brightness calibration;
- what only a first-person shooter needs: the `Player` component, the weapons and the zombies' AI;
- what only the factory has: its HUD, its tour, its pickups and its doors.

The proposal said to move "the combat core and the zombie AI" into the shared library too. But the manor replaces those with a third-person player, aim by bone and zombies that are cut apart (Phases 24 and 25). Moving them now would shape a shared library after one game only.

## Decision

- **`apps/game`, a static library `game` (namespace `game`)**, holds what every game needs:
  - **`Shell`**, the application handler. It does the main menu, the pause menu, options, calibration, the loading screen (the level's models load on workers), restarts in a new scene, quick saves and checkpoints, photo mode, captions, fades, recording a start sequence (ADR-0123) and the frame limit.
  - **`Rules`**, the interface each game implements: its identity, its table of controls, its actions, how it builds a level, a tour or anything else played in place of the menu, how its game ends, its HUD and end screens, saving, what photo mode starts from, and its developer tools.
  - **The pieces:** `Controls` (any game's table of bindable controls, its rebinding and its axes in pairs), `Interface` (fonts, gear, text, captions, the loading screen), `Menus` (the screens, and their pieces for a game's own end screens), `PhotoMode` (moved by the game's actions, starting from a `PhotoSubject`), and the flashlight's beam (`Flashlight`).
- **`GameIdentity`** names a game:
  - Its settings' prefix: `sandbox.scene`, `sandbox.menu`, `sandbox.frames` and the rest stay as they were for the factory, and become `manor.scene`, `manor.menu`, … for the manor.
  - The window's title, its first level and its opening sequence.
  - The directory of its own text, which goes over the engine's in each language: `assets/Manor/Text/en.json` names the manor's title and tagline (`game::LoadText`).
  - Its saves' directory, `saves/manor`. The manor also keeps its own settings file (`manor.user.cfg`) and crash reports (`crashdumps/manor`), because the release archive puts both executables in one directory.
- **The factory is `FactoryRules`** in `apps/sandbox/src/Game.cpp`: the test rooms, the tour, the darkness, the showcase, `sandbox.start`, its HUD and its death and victory screens. Its tests pass unchanged, and its smoke runs are unchanged.
- **`apps/manor`** is the manor's executable and a library, `manor_game`, which the editor links:
  - It starts at its own menu, "THE MANOR", in English and French, into `assets/Manor/TestRoom.level.json`.
  - The test room is made of the editor's blocks: a room with stairs, a landing, a ramp, a table, a pillar and a narrow corridor behind a doorway, lit by three dim lamps. The camera and feet of the next steps will be tried there.
  - **Until its own player comes (24.3 to 24.5), the manor plays its rooms with the factory's rules under its own identity** (`sandbox::MakeFactoryRules(manor::Identity(), "Factory")`). So it is walked in first person, with the factory's weapons and effects. `BuildLevel` takes the directory of those things, which is otherwise beside the level.
- **The editor plays a level with its game**: a level under `Manor/` is played by the manor's rules, in the editor's window or as `manor.exe` beside it, with `manor.` settings. Any other level is played by the factory's.
- **Tests:**
  - `daidalos_game_tests`: a game's own table of controls binds its axes and buttons, a rebind swaps within that table only, a game's text goes over the engine's in each language, and the flashlight's tests (moved).
  - `manor.smoke.test-room`: the manor plays its test room for 150 frames with the validation layers on, as the sandbox's scenes do.

## Consequences

- A new game is a `Rules` and a `main`. The manor's next steps replace its rules part by part, and the factory doesn't change.
- The combat core and the zombie AI stay the factory's until the manor has its own (Phase 25). What both games then share moves into `apps/game`, shaped by two users.
- The shell's settings are per game, but the language, captions and camera shake (`game.*`, `view.*`) are the engine's and stay shared.
- The manor links the factory's library for now. That link goes when the manor has its own player (24.5).

## Alternatives considered

- **Moving the factory's player, weapons and zombies into the shared library now,** as the proposal said: the manor would inherit a first-person player and a zombie AI it is about to replace, and the shared code would have only one user to shape it.
- **A manor mode inside the sandbox** (`+sandbox.scene Manor/...`): no menu, title, saves or settings of its own, and the release would have one executable for two games.
- **Copying the sandbox's `Game.cpp` for the manor:** two copies of about 900 lines of menus and loading, which would drift apart.
