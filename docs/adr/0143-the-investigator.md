# ADR-0143: The investigator, the manor's player character

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 24.4 of the manor (`docs/proposals/manor.md`). The player is a woman, a private investigator. The proposal chose MPFB2 for human bodies (MakeHuman in Blender, whose output is CC0) and free motion capture for clips: Quaternius' Universal Animation Library (CC0), and the CMU database for what it lacks. It called animation the plan's biggest risk, and asked for a check by eye before going on.

What was found:

- **Bone names:** MPFB2's "game_engine" rig names its bones as the Unreal mannequin does, and so do Quaternius' libraries. Of 53 bones, two differ only in case (`Root`/`root`, `head`/`Head`).
- **Root motion:** both libraries come in root-motion versions, where the root bone carries the travel across the ground.
- **Clothes:** MakeHuman's CC0 system assets have no coat. Its casual suits carry the MakeHuman logo on bright blue T-shirts, and the elegant suit has a skirt.

## Decision

- **`daidalos-engine-next-scripts/make_investigator.py`** runs Blender on `make_investigator_in_blender.py` and writes `assets/Manor/Characters/investigator/`. It needs MPFB2 2.0.18 installed in Blender, with MakeHuman's CC0 system asset pack loaded into it. Both are downloaded from their sites; their archives are kept in the owner's Downloads beside the Quaternius ones.
- **The body** is built from a dictionary given to MPFB2's `HumanService.deserialize_from_dict`.
  - **Phenotype:** a woman of about 35, a little taller and leaner than the average.
  - **Rig and parts:** the game-engine rig, low-poly eyes, eyebrows, eyelashes, a ponytail, the casual suit and shoes.
  - **Clean-up:** shape keys are baked, the helpers are masked and removed, and every material becomes a plain base colour and normal map.
  - **The T-shirt** is dyed charcoal in the script, which paints the logo out first and keeps the fabric's grain.
  - The high-poly eyes' cornea shell was drawn opaque over the iris (blank white eyes), so the low-poly eyes are used until 27.1.
  - Hair, eyebrows and eyelashes are alpha-tested, double-sided cards.
- **28 clips**, retargeted by bone as the hazmat zombie's were (ADR-0119): each bone takes the source's world rotation away from its rest pose, the limbs aligned first.
  - The root bone carries the travel across the ground and the pelvis its sway, both scaled by the ratio of leg lengths (1.04). The game plays them with `SetRootMotion("Root")` (ADR-0142).
  - **The clips:** idle (three kinds), walk, jog, run, crouched idle and walk, the pistol (idle, aim neutral, up and down, shoot, reload), holding a torch or a lantern, walking with a load, picking up, using, opening a chest, pushing, climbing up a metre, hit in the chest or the head, knocked back, getting up, death and drinking.
- **A `mannequin` game tag** in the factory's rules, which the manor plays with for now, loops a clip on a placed model with its root motion kept in place. The test room has a row of seven, for checking clips by eye.
- **Licence:** `assets/Manor/Characters/LICENSE.md` records the sources, CC0 throughout, and the changes. MPFB2 itself is GPL-3.0: a tool used in Blender, none of which is in the repository or the game.

**The animation check** (in place of a recording, since no input is sent to the game while the owner may be at the machine): screenshots of the row in the test room.
- The clips read correctly on her: the walk's and run's strides, the aim, the reload, the torch, the crouch.
- Her feet stay on the floor.
- The face holds at a few metres.
- The aim's hands are open and empty until the gun is held by IK (25.1).

## Consequences

- **What the libraries don't have:**
  - walking backwards and sideways;
  - turning on the spot and the 180° turn;
  - stairs;
  - starts and stops;
  - the shotgun's and knife's holds;
  - opening a door by its handle;
  - the zombie's grab and the struggle.

  24.5 starts with what is here. A turn is the character turning with its feet re-planted by IK, and backwards is the walk played backwards. The CMU clips come when 24.5's recordings show what is missing, and the grab in 25.4.
- **No coat:** she wears a dark T-shirt and jeans until the art pass (28.2) dresses her.
- The investigator's file is 3.2 MB, and its textures 3.8 MB.

## Alternatives considered

- **Quaternius' female mannequin:** already on the clips' skeleton, but a faceless mannequin.
- **A Sketchfab character:** CC-BY at best, on a rig of its own. MPFB2 bodies share one skeleton with the civilians to come (25.4).
- **Recording the missing moves now with FreeMoCap:** this needs the owner in front of a camera. It stays the fallback the proposal named, if CMU's clips aren't enough.
