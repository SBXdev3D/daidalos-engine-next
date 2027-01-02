# What the games share

These terms cover this directory: the weapons, sounds, effects, decals, lights and props that both games and the editor use (ADR-0203). The author's own files are under the repository's licence, MIT or Apache 2.0 at your option (ADR-0047). That licence does not extend to the free sounds.

| Content | Origin | Terms |
|---|---|---|
| `Weapons/pistol_9mm/`, the handgun: a compact 9 mm pistol of no make, its textures and its clips (ADR-0177) | Made for the project, modelled and baked by `make_pistol.py` | Same as the repository |
| `Weapons/pistol_9mm/pistol_9mm_hands.*` and `textures/arms_*.ktx2`, the same pistol held by two hands (ADR-0178) | The arms: [MakeHuman](http://www.makehumancommunity.org/)'s base mesh and skin through [MPFB2](https://extensions.blender.org/add-ons/mpfb/), cut above the elbow, given gloves made from their own mesh, textured, posed on the pistol and animated by `make_hands.py`; their short sleeves by `scripts/make_heroine_body.py` (ADR-0243). The pistol: as above | Arms: [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (MakeHuman's system assets, and MPFB2's output), and the project's work on them same as the repository. MPFB2 itself is GPL-3.0: a tool used in Blender, none of its code is here |
| `particles.png`, the atlas of particle images | Made by the project's author | Same as the repository |
| `hud.png`, `crosshair.png` and `gear.png`, the HUD's icons, crosshair and loading gear | Made by the project's author | Same as the repository |
| `Sounds/Doors/`, `Sounds/Surfaces/` (steps, creaks and impacts), `Sounds/Physics/`, `Sounds/Ambience/`, `Sounds/Lifts/` but its chime, and the handgun's reloads (`Sounds/handgun_reload*.wav`), and the manor's `../Manor/Sounds/Ambience/` and `../Manor/Sounds/Voice/` (ADR-0189, ADR-0191, ADR-0192) | Recordings on [Freesound](https://freesound.org), cut and levelled by `make_recorded_sounds.py`: [Sounds/RECORDINGS.md](Sounds/RECORDINGS.md) lists each with its author | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| `Decals/blood_run_*.png`, and the manor's `../Manor/Sounds/House/chain.wav`, `buzz.wav` and `gutter.wav` (ADR-0223) | Made by `scripts/make_house_acts.py` | Same as the repository |
| `Effects/Meshes/flesh.glb` and `skull.glb` (ADR-0232) | Made by `scripts/make_gore.py` | Same as the repository |
| `Sounds/Lifts/chime.wav` (ADR-0219) | Synthesized for the project | Same as the repository |
| `Sounds/Music/`, the layered score and its stingers (ADR-0068), and `../Manor/Sounds/Music/` | Synthesized by the project's scripts (`make_music.py`, `make_safe_room_music.py`) | Same as the repository |
| `Sounds/`, the rest: the legacy demo's shots, the rifle's reload, cries, clicks and pickups | Free sounds, and `enter_the_maze.ogg` converted from the original WAV | Free licence that allows commercial use |
| Effects, decals, light profiles, normal maps and other images | Made by the project's author | Same as the repository |

On 23 December 2026 the author confirmed that the textures are the author's own and that the free sounds are free for commercial use. The site the sounds came from is not recorded; if one of them asks for attribution, add it here.

Three props in `Props/` are from [Poly Haven](https://polyhaven.com), under CC0 1.0 (public domain): free for any use, without attribution. Their authors are credited here all the same. They were fetched and converted by `daidalos-engine-next-scripts/fetch_showcase_props.py` (ADR-0082).

| Model | Authors | Source |
|---|---|---|
| Metal Toolbox (`metal_toolbox`) | Mateusz Sadek | https://polyhaven.com/a/metal_toolbox |
| Bolt Action Rifle 7.62 (`bolt_action_rifle_7_62`) | Mateusz Sadek | https://polyhaven.com/a/bolt_action_rifle_7_62 |
| Vintage Flashlight (`vintage_flashlight`) | Omar M. El-Safy | https://polyhaven.com/a/vintage_flashlight |

`Props/armor` was made by the project's author, under the repository's licence.
