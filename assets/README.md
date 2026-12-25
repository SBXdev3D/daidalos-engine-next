# Assets

The games and the editor load everything from this directory, their asset root. `Shared/`, `Factory/`, `Manor/`, `Starter/`, `Items/`, `Fonts/` and `Text/` are committed. Downloaded assets are not:

```bash
python scripts/fetch_sample_assets.py
```

| Model | Source | Licence |
|---|---|---|
| Lantern | [Khronos glTF-Sample-Assets](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/Lantern) | CC0 1.0 (model and textures) |

Each model's `LICENSE.md` is downloaded with it.

`Factory/` has its own terms, in [its licence file](Factory/LICENSE.md). It was converted once from the legacy engine, so playing the demo needs no script.

`Shared/` holds what both games and the editor use: weapons, sounds, effects, decals, light profiles, a few props and images, under the terms of [its licence file](Shared/LICENSE.md). `Factory/` and `Manor/` hold what is one game's only, and `Starter/` the small level the editor's archive opens. Each release archive has the shared folders and its own (ADR-0203), so a file of one game never names one of the other's: `scripts/check_asset_case.py` checks it, and what both come to need moves to `Shared/`.

`Items/` holds the things both games take and carry, each of its real size (ADR-0181): the project's own, made by `make_items.py` of the content scripts' repository, and the knife and the flash grenade by `scripts/make_defence_items.py`, under the project's licence.

`Fonts/` holds Rajdhani Medium and Bold by the Indian Type Foundry, from [Google Fonts](https://github.com/google/fonts/tree/main/ofl/rajdhani), under the SIL Open Font License 1.1 in [OFL.txt](Fonts/OFL.txt). The game's interface draws with them (ADR-0027).

A model joins this table only if its licence allows showing it anywhere, including in paid posts. Sponza does not qualify: its files are under the CRYENGINE Limited License Agreement rather than an open licence. It can still be tried locally by placing it here and starting the sandbox with `+sandbox.scene <path>`.
