# ADR-0203: Three archives: the manor, the factory and the engine

- **Status:** Accepted
- **Date:** 2026-12-23
- Step A6 of the roadmap (`docs/proposals/separate-archives.md`). Amends ADR-0038 and ADR-0168: one archive with both games.

## Context

A release was one archive of 765 MB with both games, and no editor. The owner wants the engine, the manor and the factory published apart, the engine as its editor and tools. The manor used the factory's weapons, sounds, effects and decals, from the factory's folder.

## Decision

- **What both games use is in `assets/Shared`:** the weapons, sounds, effects, decals, light profiles, three props of Poly Haven's, the armor, and the images of the display and particles. 340 files moved, unchanged, and what names them follows.
- **Whole folders moved, not only the files the manor names today.** Code loads all the sounds and effects for either game, and a sound the manor starts using needs no move.
- **The games' rules load from `Shared/` by its name.** They looked beside the level, or in a folder the manor gave (`FactoryOptions::content`, gone). A level in any folder now has its weapons and effects.
- **Three products, as CMake install components:** `manor`, `factory`, `engine`. `cmake/DaidalosPackaging.cmake` lists what each holds in one place. A package preset names its product, and `cmake/PackageProduct.cmake` makes the CPack run take that one.
- **The engine's archive is a build of its own,** the `*-engine` presets: the editor needs the developer overlay (ADR-0055), which the games ship without. It opens `assets/Starter`, two rooms made of blocks, and plays it in its window.
- **F5 says so when the game's program is not beside the editor,** as in this archive, and names the key that plays in the editor.
- **One version, one release, for all three** (ADR-0200).
- **Nothing of one product may name another's assets.** `scripts/check_asset_case.py`, run by CI and the tests, fails on a level, model, effect, sequence or line of code that does.
- **No release goes out unchecked.** `scripts/check_package.py` unpacks an archive alone, looks at what must and must not be in it, and starts its program: a warning that a file is missing is now a failure. The Release workflow runs it on every Linux archive, on lavapipe, and checks the contents of the Windows ones, whose runners have no Vulkan device. It never ran in CI before.
- The steps that give a runner lavapipe are an action, `.github/actions/lavapipe`, that `ci.yml` and `release.yml` share.

## How it was checked

- Every reference of the 737 levels, models, effects and sequences, 6,331 of them, names the same file, byte for byte, as before the move.
- A save names no asset path; one written by 0.1.0 goes on.
- Each Linux archive was unpacked alone and played, without a warning. With one sound and one effect taken out of an archive, the check named both.

| Archive (Linux) | Size |
|---|---|
| Manor | 581 MB |
| Factory | 303 MB |
| Engine | 95 MB |

## Consequences

- Both games' archives together are larger than the one was: the shared files are in each, 80 MB.
- A release takes four builds instead of two, side by side.
- **The content scripts, in their own repository, still write to the old folders.** Before one runs again, its paths must follow:

| Was, under `assets/Factory/` | Is, under `assets/Shared/` | Written by, among others |
|---|---|---|
| `Weapons/`, `Sounds/`, `Effects/`, `Decals/`, `Lights/` | the same | `make_pistol.py`, `make_hands.py`, `make_recorded_sounds.py`, `make_music.py`, `make_decals.py` |
| `Showcase/bolt_action_rifle_7_62/`, `Showcase/metal_toolbox/`, `Showcase/vintage_flashlight/` | `Props/` | `fetch_showcase_props.py` |
| `Props/armor.*` | `Props/` | |
| `particles.png`, `armor_bonus_*.png`, `gear.png`, `hud.png`, `crosshair.png`, `hurt_*.png` | the same | |

  A script that writes a level names them too, such as those of the house, the galleries and the effects room. `check_asset_case.py` finds a path left behind.

## Alternatives considered

- **Installing the factory's folder in the manor's archive:** 295 MB for the 80 it uses.
- **Listing the files the manor uses in the install rules:** a list to forget, and each new sound would have to be added.
- **Three repositories, or three versions:** the games are built from the engine's sources; one number says which engine a game has.
- **The two games' programs in the engine's archive:** the editor plays levels in its own window.
