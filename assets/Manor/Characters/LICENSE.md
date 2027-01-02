# The manor's characters

| Model | Made from | Terms |
|---|---|---|
| `investigator/` | Body, eyes, eyebrows, eyelashes, hair, clothes, shoes and skin: [MakeHuman](http://www.makehumancommunity.org/)'s system assets, assembled with [MPFB2](https://extensions.blender.org/add-ons/mpfb/) on its "game_engine" rig. Animations: Quaternius' [Universal Animation Library](https://quaternius.com/packs/universalanimationlibrary.html) and [Universal Animation Library 2](https://quaternius.com/packs/universalanimationlibrary2.html), root-motion versions | Model: [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) (MakeHuman's system assets, and MPFB2's output). Animations: CC0 1.0 |
| `cook/`, `groundskeeper/`, `butler/`, `maid/`, `guest/`, `nurse/` | The same MakeHuman system assets through MPFB2, on the same rig; their textures grimed, bloodied and paled by the script. Animations: Quaternius' blow, death and hit clips from the same libraries; how they walk, hurry and stand is from the [100STYLE](https://www.ianxmason.com/100style) dataset by Ian Mason; how they crawl, lie, drop to the floor and get up is from [SprongMotion-100K](https://huggingface.co/datasets/SegerEnd/SprongMotion-100K) by Seger Endendijk, generated with NVIDIA's Kimodo | Model: CC0 1.0. Animations: CC0 1.0, and `walk`, `hurry`, `wait`, `crawl`, `crawl_wait`, `fall_front`, `get_up_front` and `get_up` [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| `master/` | The same MakeHuman system assets through MPFB2, on the same rig: its tallest, heaviest man. His club arm, his hump and his three sacs are sculpted and grown by the script, and the sacs' textures drawn by it. Animations: Quaternius' zombie walk and idle, hook, shield dash, death and hit clips from the same libraries | Model: CC0 1.0. Animations: CC0 1.0 |
| `dog/` | ["Zombie Dog"](https://sketchfab.com/3d-models/zombie-dog-b06341d813b0422d900efb5fd07a7551) by [LostBoyz2078](https://sketchfab.com/LostModels2025). Animations: the wolf of Quaternius' [Ultimate Animated Animal Pack](https://quaternius.com/packs/ultimateanimatedanimals.html) | Model: [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Animations: CC0 1.0 |

Changes from the originals:
- the casual suit's T-shirt is dyed charcoal and its logo painted out;
- the clips are carried onto the rig by bone, the travel across the ground on the root bone;
- the investigator's arms are the gloved ones of the first person, themselves made from MakeHuman's base mesh (CC0 1.0, `assets/Shared/LICENSE.md`), and her suit is cut into a shirt and trousers, by `scripts/make_heroine_body.py` (ADR-0243);
- hair, eyebrows and eyelashes are alpha-tested;
- she stands on the ground facing -Z, and the textures are KTX2 at 1024 texels.
- the house's dead have clips made for them: `climb_over`, `fall` and `land` take them over a sill or a rail (`scripts/make_dead_clips.py`, ADR-0221, ADR-0224; run it again after `make_civilians.py`);
- the heads of the house's dead are sculpted into dead people's, with teeth, gums, a tongue and a jaw bone, and their textures are painted anew at up to 2048 texels, three looks for each, by `scripts/make_dead_look.py` alone, from the MakeHuman models and skins above (ADR-0226, ADR-0227; run it again after `make_civilians.py`, then `make_dead_clips.py`, then `make_dead_look.py --third`);
- the dead's hair is grown anew by the same script in painted locks (ADR-0230), but for the guest's braid, which is MakeHuman's; long hair, the braid and the investigator's ponytail have bones that swing (`scripts/hair_bones.py`, `scripts/make_heroine_hair.py`, ADR-0231);
- how the house's dead walk, hurry and stand (`walk`, `hurry`, `wait`) are stretches of 100STYLE's recordings, made to loop, carried onto the rig, bowed at the back, the neck and the head, and their feet set on the floor, by `scripts/make_dead_moves.py` (ADR-0228; run it after `make_dead_look.py`, then `make_dead_look.py --third`);
- how the house's dead crawl, lie in wait, drop to the floor and get up (`crawl`, `crawl_wait`, `fall_front`, `get_up_front`, `get_up`) are stretches of SprongMotion-100K's movements, some with left and right exchanged, carried onto the rig, kept in place, set on the floor and ended in the clip that follows, by `scripts/make_dead_downs.py` (ADR-0229; run it after `make_dead_moves.py`, then `make_dead_look.py --third`);
- the dog is scaled from centimetres to 0.72 m at the shoulder, its howl replaced by the wolf's clips carried onto its own rig, its jaw opened on its bite; its bandages are alpha-tested instead of blended, and it is not metal.

This work uses the "100STYLE" dataset (https://zenodo.org/records/8127870) by Ian Mason, Sebastian Starke and Taku Komura, from "Real-Time Style Modelling of Human Locomotion via Feature-Wise Transformations and Local Motion Phases" (2022), licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/), with the changes above.

This work uses the "SprongMotion-100K" dataset (https://huggingface.co/datasets/SegerEnd/SprongMotion-100K) by Seger Endendijk (https://segerend.nl), generated with NVIDIA's Kimodo-SOMA-RP-v1.1, licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/), with the changes above.

This work is based on "Zombie Dog" (https://sketchfab.com/3d-models/zombie-dog-b06341d813b0422d900efb5fd07a7551) by LostBoyz2078 (https://sketchfab.com/LostModels2025), licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/).

MPFB2 itself is GPL-3.0; it is a tool used in Blender, and none of its code is in this repository or the game.

`daidalos-engine-next-scripts/make_investigator.py` makes her again from the two downloaded libraries (ADR-0143), and `make_civilians.py` the house's dead, with their ragdolls (`make_ragdoll.py`, ADR-0148). `make_dog.py` makes the dog from its download and the pack's `Wolf.gltf` (ADR-0149). `make_boss.py` makes the master, with his ragdoll (ADR-0165).
