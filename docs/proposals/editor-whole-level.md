# Proposal: an editor that makes the whole level, Phase 34

*2026-12-15. Draft for the owner, who asked what the editor needs to be a professional tool, of the quality of Unreal's or Unity's editor. Read from the editor's code (`apps/editor`, about 10,500 lines) and the ADRs since Phase 20. Sizes are guesses from reading the code.*

## Where the editor is

Phase 20 (`level-editor.md`, ADR-0104 to ADR-0118) gave it the base a professional editor has: undo for every document, tabs, docking, autosave, hide, lock and folders, four views and snapping, prefabs with overrides, simulate and play in the editor, a map check and statistics, a command palette, an effect editor with curves, a material panel, sequences, scatter painting, thumbnails, references between assets, import settings. Every engine component has its section in the inspector, the newest included (cloth, colour grading, wet, lightning, weather).

**What it lacks is not features of the same kind: it is the half of a level that is no longer made in it.** The manor was made largely outside it:

- **Its gameplay** is typed as text: the inspector's "Game" section is free keys and values (`InspectGame`). Nothing checks a key's name, a puzzle's dials, or a door whose key is nowhere.
- **Its dressing, lighting and house events** were written by Python scripts that rewrite the level file (`dress_slice.py`, `light_manor.py`, `place_house_events.py`…). Their folders' changes by hand can be overwritten by the next run.
- **Its walls and stairs** are models built from a plan by Blender scripts since ADR-0170: "no longer sized in the editor".
- **Its animation** is keyed by scripts (ADR-0178) and retargeted outside.

And three things any editor of this class has are missing: hot reload (no file is watched), editing several entities at once (the inspector "edits the last"), and an editor that can be extended without changing its C++.

## The aim

Not Unreal's breadth: a team of one cannot rival a few thousand engineers everywhere. **Professional for the games this engine makes**: interiors, first and third person, ray traced. The test is the owner's: the next demo's level is made from start to finish in the editor, and every script that edits a level runs inside it.

## Plan

### 34.1 Gameplay with types (reflection)

- **A small reflection in `core`:** a game declares each kind once in C++, with its fields, their types (key, item, file, sequence, entity, number, choice, text), their defaults and a line of help. No macros over the whole code: a registration function per kind, as the console variables already register.
- **The inspector reads it:** a door shows a dropdown of the level's keys, a puzzle dial its puzzle and its solution's range, a trigger the sequences, an `examine` the files. Unknown keys still show as text, so old levels load.
- **Links drawn in the views:** key to doors, dials to their puzzle, trigger to the sequence it plays, house event to its room, with a toggle.
- **The map check checks them:** a lock no key opens, a key no lock takes, a puzzle without dials, a `needs` nothing gives, a file named nowhere. With `manor-progression.md`, it also says whether every room is needed.
- Both games register their kinds; the shared ones (doors, keys, pickups, puzzles) register in `apps/game`, after step 0 of `manor-progression.md`.

**Size:** large. About 3,000 lines. The step that changes the most.

### 34.2 Scripts inside the editor

- **Python embedded in the editor** (CPython with nanobind, BSD): the level, its entities and components, selection, the asset library, the commands of the palette, rays against the scene (`MeshPicker`).
- **Every change a script makes is one undoable command**, named by the script.
- **Scripts become tools:** a folder of them shows in a menu; a script can add a panel with a few fields and a button. `dress_slice.py`, `light_manor.py` and `place_house_events.py` are moved into it and run on the open level, with undo, instead of rewriting the file.
- **A script's output is marked:** what it placed carries its name; run again, it replaces its own and leaves hand edits alone (or asks).
- A console for one-off lines.

**Size:** large. About 2,500 lines and the move of the three scripts.

### 34.3 Hot reload

- **The asset folders are watched:** a texture, model, material, effect, sound or level file changed on disk is loaded again in the open level, in place, keeping the selection and the undo history.
- **Shaders too:** a `.slang` file saved is compiled again and the pipelines that use it rebuilt; a failed compile keeps the last good one and shows the error.
- **In a running game** started from the editor, the same, so a material is tuned while playing.

**Size:** medium. About 1,200 lines.

### 34.4 Editing several entities

- The inspector edits what the selection has in common: a value changed is set on all; values that differ show as mixed until set.
- Components added or removed on all at once. One undo step.
- With it, a switch in the view menu to hide the collision blocks drawn over the models (ADR-0170).

**Size:** small to medium. About 700 lines.

### 34.5 Seeing what the game does

- **A profiler panel:** the GPU's passes (`renderer.log_gpu_times`) and the CPU's zones (Phase 33's profiler) for the last seconds, in the editor and in a game it started.
- **AI:** a zombie's state, what it heard and saw, its path, drawn in the views while playing or simulating.
- **Physics:** shapes, contacts, sleeping bodies, joints.
- **Light:** false colour for exposure, where a pixel's light comes from (direct, bounced, which lamp), and the cost of each light, to keep within ADR-0198's darkness and the frame's budget.

**Size:** medium. About 1,500 lines, after Phase 33.1.

### 34.6 Animation

- **A skeleton and clip viewer:** play a clip on a model, scrub it, see its bones, its events (footsteps, hits), its root motion.
- **Retargeting set up in the editor:** which bones of a library's skeleton are which of ours, saved, previewed on the model.
- **Layers and blends** (ADR-0142) shown as they run on a selected character while playing.
- **A ragdoll's shapes and limits** (ADR-0130) shown and tuned on the model.

**Size:** large. About 2,500 lines.

### Later

*Live panes and the effect editor's own preview are now planned, after 35.4's second view (the roadmap's H7, `docs/ROADMAP.md`).*

- **Rooms built in the editor** (the owner's answer, 2026-12-15: the plan and Blender stay; the owner will say when). Then: kit pieces that snap on a grid of their own size; a wall tool that makes a room's walls, floor, ceiling and hidden collision blocks from its outline; a room owned by the plan or by the editor, one at a time. **The switch to hide the collision blocks** over the models (ADR-0170's) is small and comes with 34.4.
- **Git in the asset browser** (changed, new, conflicts) and locks for binary files; packaging both games from the editor. Worth it when a second person works on the project.
- **An editor for the game's interface** (menus, HUD) and **a table of the localized text** (`Text/en.json`, `fr.json`) with missing keys shown.
- **Audio tools:** the mix (ADR-0190) and the reverb by room (ADR-0154) tuned while listening.

### Not recommended (as in `level-editor.md`, section D)

Node-graph materials and visual scripting, terrain, level streaming, several people editing at once. Python (34.2) covers the extensibility visual scripting would.

## Order

*The order across all proposals is now in `docs/ROADMAP.md`; what follows is this proposal's own reasoning, kept for reference.*

34.1 and 34.2 first: they bring back into the editor what the manor had to do outside it. Then 34.4 (small, felt every day), 34.6 (animation, the owner's choice: now), 34.3, and 34.5 after Phase 33.1. Each step one branch, one pull request and one ADR, stacked.

## Sizes

6 steps, about 11,500 lines of C++ and the three content scripts moved.

## Risks

- **Reflection that spreads.** Kept to the level's gameplay kinds, not every type in the engine.
- **Python's weight:** the editor ships with an interpreter; the game does not. A Python missing or broken disables the scripts' menu, not the editor.
- **Hot reload's edge cases:** a model whose skeleton changed under a playing animation, a material whose textures change count. Those reload the level instead.

## The owner's answers (2026-12-15)

1. **Rooms:** the plan and Blender stay. Building rooms in the editor waits until the owner says (moved to Later).
2. **Animation tools:** in this phase (34.6), right after editing several entities.
3. **The scripting language:** Python for the editor's tools, and Luau only if a game ever gets scripts (answered 2026-12-18; see below).

## Which language for scripts

Two uses, which need not share a language:

- **The editor's tools (34.2):** they move and make content. The content scripts are Python already, Blender's are Python, and they use its libraries (JSON, images, numbers). **Python** keeps them as they are. It ships with the editor only.
- **Scripts in the game** (level logic, events, mods), if the engine ever wants them: the rules are C++ today and nothing asks for more. If it does, **Luau** (Roblox's Lua, MIT) over plain Lua or LuaJIT: Lua 5.1's syntax with gradual types, a fast interpreter, and a sandbox made for embedding; Remedy uses it. LuaJIT is faster but stuck on Lua 5.1 and hard to maintain on some platforms.

Lua alone for the editor would mean rewriting the content scripts and losing Python's libraries; it would make sense only if the game also gets scripts and one language for both is worth that.

