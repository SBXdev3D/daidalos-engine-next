# Factory level

These terms cover this directory. The author's own files are under the repository's licence, MIT or Apache 2.0 at your option (ADR-0047). That licence does not extend to the free sounds.

| Content | Origin | Terms |
|---|---|---|
| Geometry and animations (`Factory`, `zombie`, `fan` and `handgun`, `.gltf` and `.bin`) | Made by the project's author | Same as the repository |
| `handgun_ammo_d.png` | Made by the project's author | Same as the repository |
| `Weapons/pistol_9mm/`, the handgun: a compact 9 mm pistol of no make, its textures and its clips (ADR-0177) | Made for the project, modelled and baked by `make_pistol.py` | Same as the repository |
| `Weapons/pistol_9mm/pistol_9mm_hands.*` and `textures/arms_*.ktx2`, the same pistol held by two hands (ADR-0178) | The arms: [MakeHuman](http://www.makehumancommunity.org/)'s base mesh and skin through [MPFB2](https://extensions.blender.org/add-ons/mpfb/), cut above the elbow, given gloves made from their own mesh, textured, posed on the pistol and animated by `make_hands.py`. The pistol: as above | Arms: [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (MakeHuman's system assets, and MPFB2's output), and the project's work on them same as the repository. MPFB2 itself is GPL-3.0: a tool used in Blender, none of its code is here |
| `particles.png`, the atlas of particle images | Made by the project's author | Same as the repository |
| `hud.png`, `crosshair.png` and `gear.png`, the HUD's icons, crosshair and loading gear | Made by the project's author | Same as the repository |
| Normal maps (`*_n.png`, `*n.png`) | Made by the project's author | Same as the repository |
| `Sky/`, the six faces of the sky seen through the level's openings | Made by the project's author | Same as the repository |
| Other textures (`*_d.png`, `*d.png` and the rest) | The project's author's own (confirmed 23 December 2026) | Same as the repository |
| `Source/`, the 2048 px albedo, normal, roughness, metalness and height maps provided in November 2026, and the `*.ktx2` files encoded from them | The project's author's own (confirmed 23 December 2026) | Same as the repository |
| `Sounds/Doors/`, `Sounds/Surfaces/` (steps and impacts), `Sounds/Physics/`, `Sounds/Ambience/` and the handgun's reloads (`Sounds/handgun_reload*.wav`), and the manor's `../Manor/Sounds/Ambience/` and `../Manor/Sounds/Voice/` (ADR-0189, ADR-0191, ADR-0192) | Recordings on [Freesound](https://freesound.org), cut and levelled by `make_recorded_sounds.py`: [Sounds/RECORDINGS.md](Sounds/RECORDINGS.md) lists each with its author | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| `Sounds/Music/`, the layered score and its stingers (ADR-0068), and `../Manor/Sounds/Music/` | Synthesized by the project's scripts (`make_music.py`, `make_safe_room_music.py`) | Same as the repository |
| `UI/menu.jpg` and `../Manor/UI/menu.jpg`, the main menus' pictures (ADR-0191) | Frames of the games, filmed by `make_menu_pictures.py`; they show the textures above | Same as the repository, the textures in them as above |
| `Sounds/`, the rest: the legacy demo's shots, the rifle's reload, cries, clicks and pickups | Free sounds, and `enter_the_maze.ogg` converted from the original WAV | Free licence that allows commercial use |

On 23 December 2026 the author confirmed that the textures are the author's own, which replaces an earlier note that they came from a website, and that the free sounds are free for commercial use. The site the sounds came from is not recorded; if one of them asks for attribution, add it here. On 8 November 2026 the author confirmed that screenshots showing the textures can be published on Patreon.

The zombie in `Monsters/` is a CC-BY 4.0 model with CC0 animations, which requires credit: [Monsters/LICENSE.md](Monsters/LICENSE.md) gives it. The legacy zombie (`zombie.gltf`) stays for the legacy importer.

The showcase's props in `Showcase/` are CC0 models from Poly Haven: [Showcase/LICENSE.md](Showcase/LICENSE.md) lists them with their authors, the items and weapons the player picks up included.
