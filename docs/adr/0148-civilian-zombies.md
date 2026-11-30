# ADR-0148: The house's dead, the civilian zombies

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 25.4 of the manor (`docs/proposals/manor.md`): four to six civilian zombies from MPFB2, their clothes torn and stained by a script, on one skeleton with the player so that every clip works on all.

This step came before 25.3, cutting bodies: there was nothing worth cutting until the house's people existed. The hazmat zombie is a stand-in from another artist, and it is the boss's and dogs' stand-in now. The ADR numbers stay those of the plan.

The factory's zombie code (which the manor plays with, ADR-0144) plays the clips `walk`, `wait`, `attack`, `die` and `hit` on whatever model a zombie places, and makes it a ragdoll when it dies, from a `.ragdoll.json` beside the model (ADR-0130).

## Decision

- **One Blender script for every person:** `make_character_in_blender.py` replaces the investigator's.
  - It takes a spec written by its driver: the name and file, MPFB2's human, the clips, and what is done to the textures.
  - The investigator rebuilt through it is byte for byte the same.
  - `characters.py` holds the build shared by the drivers: Blender, KTX2 textures, and alpha-tested hair.
- **`make_civilians.py`** makes six of the house's people: the cook, the groundskeeper, the butler, a maid, a guest and a nurse.
  - They are men and women of different ages, builds and origins, in MakeHuman's CC0 suits, work clothes and shoes, with their hair.
  - **"Ruin"** is done on the textures in the script. The skin is paled grey-green and bruised in soft blotches. The clothes are dulled towards grey, grimed darker, and blotched with dried blood. The eyes and hair are left as they are.
  - A seed per person gives each their own blotches.
- **Their clips** come from Quaternius' libraries, named as the factory's zombies' so its code plays them:
  - `walk` (zombie walk), `wait` (zombie idle), `attack` (zombie scratch);
  - `die` (death), `hit` (hit in the chest);
  - for the steps ahead: `hit_head`, `hit_knockback`, and `get_up` (lying to standing).
- **Ragdolls:** `make_ragdoll.py` now also reads the Unreal mannequin's bone names, mapped to Mixamo's. It fits each person's ragdoll as it did the hazmat zombie's. The investigator gets one too, for her death later.
- **Clips in place:** a zombie whose model has a `Root` bone plays its clips in place (`SetRootMotion`). The capsule moves it, as the hazmat zombie's clips, made in place, did.
- **In the house:** `make_manor_greybox.py` gives the 22 civilian zombies the six people by turns. The 5 dogs and the boss stay hazmat stand-ins (25.5, 29.4). The test room has a row of the six, walking and waiting.

## Consequences

- **Size:** the characters take 39 MB (six people and the investigator), about 5.4 MB each. Their textures are at 1024 texels.
- **The proposal's behaviours not yet here:** the lunge, playing dead, crawling, opening unlocked doors, and the grab with its struggle.
  - **Crawling** comes with cut legs (25.3), and needs a crawl clip the libraries don't have: CMU, or keyed.
  - **Playing dead** can use `get_up` from the death's end pose.
  - **The grab** needs paired clips no free library has. It stays the zombie's scratch until the struggle can be keyed (Risks, in the proposal).
- **"Torn" is only painted:** the clothes are blotched and dulled, not torn into holes. Real tears need geometry or alpha cut into the clothes, which the art pass can do (28.2).

## Alternatives considered

- **Sketchfab zombies:** CC-BY at best, each on its own rig, with credits and retargeting per model, and fewer to choose from than MakeHuman's people.
- **Dirt and blood as decals on the bodies:** they would follow the bones, like wounds (ADR-0146), but dozens per body. Painting the textures once costs nothing at run time.
