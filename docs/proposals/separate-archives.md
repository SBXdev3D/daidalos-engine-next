# Proposal: the engine, the manor and the factory, each its own archive (Phase 40)

*2026-12-23. Asked for by the owner, who found a release too large (765 MB) and wants the three published apart. The owner chose what the engine's archive is: the editor and its tools, not a kit of libraries.*

**Done:** ADR-0203, which says what differs from this page.

## What a release holds now

One archive per system, with both games and no editor (ADR-0038, ADR-0168). Measured on 0.1.0:

| What | In the archive |
|---|---|
| Textures, 644 KTX2 files and a few images | about 660 MB |
| Geometry and animations | 46 MB |
| Sounds and music | 34 MB |
| Programs and the rest | about 25 MB |

A player of one game downloads both. Someone who wants the editor has to build it.

## 40.1 Three archives

One version and one release for all three, as now (ADR-0200): the games are built from the engine's own sources, so one number says which engine a game has. Numbers of their own can come when others build on the engine.

| Archive | Holds | Size, estimated |
|---|---|---|
| Manor | `manor`, its assets, the shared ones | about 550 MB |
| Factory | `sandbox`, its assets, the shared ones | about 270 MB |
| Engine | `editor`, `texture-tool`, `crash-report`, a starter level | under 100 MB |

- **The shared files leave the factory's folder** for `assets/Shared`. The manor uses the factory's pistol and its hands, the rifle, sounds of doors, objects and ambience, effects, decals and a few images; some are named by its levels, others by code of `apps/game` and `apps/sandbox`. Paths change in levels, prefabs, effects, code and the content scripts. The files themselves do not change. A test fails if a level or the code of one game names a file of the other's folder.
- **Saves keep loading:** what a save names is checked before a path moves. A path in a save is read by its old name too.
- **CMake installs by component,** and CPack makes one archive of each, with its own README, credits, settings, licences and notices.
- **The engine's archive is a developer build.** The editor needs the debug overlay (ADR-0055), which the shipping presets leave out, so the release workflow builds it with another preset. The editor must start without either game's assets, open the starter level, and play it in its window. The starter level is made of the editor's blocks, with a light and a player start. Opening a game's level works once `assets/` holds that game's files.
- **The release workflow** makes three archives for Windows and three for Linux, and one checksum file.
- **`scripts/check_package.py` checks each archive alone,** unpacked in an empty folder: what must and must not be in it, then the program started. CI runs it on Linux before a release is published, which nothing does today: a shared file that was forgotten cannot be seen on a machine that has the repository.

**Size:** about 500 lines, most of them paths, CMake and Python; the starter level.

**Risk:** a path built in code from pieces, which a search does not find. The check of each archive plays its game; the smoke scenes cover more of the levels.

## Not in this step

- **Smaller textures.** The archives stay large because of them. Two ways were found and not measured: the encoder's rate-distortion pass, which `EncodeKtx2` skips for normal maps (at least 200 MB of the archive), and 1024 instead of 2048 pixels for small or distant things.
- **A kit for programmers** (compiled libraries and headers): the sources are public; later, if someone asks.
