# ADR-0131: Zombies that fall

- **Status:** Accepted
- **Date:** 2026-11-29
- **Amends:** ADR-0125 (flesh joins the surfaces), ADR-0129 (a shot cue can aim at any named entity, and hurts zombies), ADR-0130 (a ragdoll can be driven by a clip at first, and is saved)

## Context

Step 22.2 of Phase 22 (`docs/proposals/ragdoll.md`). ADR-0130 made ragdolls in the engine. A dead zombie still played its `die` clip where it stood.

## Decision

- **A zombie that dies falls as a ragdoll.** `Kill` starts the ragdoll of the zombie's model, at the speed its character was moving. The file is the model's `.ragdoll.json`, found beside its glTF when the level is made. A model without one plays its `die` clip as before.
  - **The killing shot** throws the part nearest where it hit, twice as hard as a shot pushes a loose object (`kKillPush`): the handgun knocks a zombie down where it stands, the rifle throws it.
  - **Blasts** throw a corpse's parts while it falls, as they throw any body. No blast in the game hurts zombies, so none kills one.
- **Corpses bleed while they fall.** Their parts count as flesh for the shots that land on them: blood, splatter and the flesh impact sound. Once frozen, a corpse has no bodies, and a shot goes through to what lies under it.
- **Flesh is a surface** (`kBodySurfaces`). It rubs hard and doesn't bounce (`SurfaceMaterial`), and has its own sounds:
  - hits: a dead thud, a slap, and the suit's rustle;
  - a scrape: the suit dragged over the floor.

  The sounds come from `make_physics_sounds.py` with a random seed of their own, so the other surfaces' sounds are unchanged. `PhysicsFeedback` hears a falling ragdoll's parts as its file's `surface`, `flesh` by default. The fixed `body_fall.wav` played at death is gone: the body is heard where and as hard as its parts hit.
- **Saves** keep each dead zombie's bones, a position and a rotation each, under `zombie.<key>.bone.<n>` (`RagdollBones`). A corpse still falling is saved as it is. Loading lays it down frozen (`LayRagdoll`), keeping the model's scales; a save from before ragdolls plays the `die` clip.
- **The clip-driven fall was tried and not kept.** A file's optional `drive` (`clip`, `seconds`, `strength`) has the joints' motors pull the ragdoll toward a clip played from its start, then let go (`PhysicsWorld::DriveRagdoll`, Jolt's motors).
  - **Filmed in the factory:** the zombie behind the start, shot in the back with the rifle, falling limp and with `die` for 0.4 s at 300 N·m.
  - **No difference to see:** the shot throws the body forward in both, and both end face down with knees bent.
  - **So the zombie falls limp,** as the owner chose first, and `drive` stays available to files.
- **A `shot` cue at something that is not a loose object** aims at the point in the frame of the entity of that name: a zombie's level node, for checks and for the gallery (22.3). Cue shots now wound and kill zombies as the player's do (`WoundZombies`), without the hit marker or the kill count.

## Consequences

- **Cost, Release, one thread:** one zombie's ragdoll took 0.03 ms a step while falling. Ten dropped close together, some onto others, took 0.30 ms a step on average and 0.44 ms at most, and all froze within 4.9 s.
- A corpse's model root stays where the zombie stood. Skinned meshes are never culled by bounds (`MeshPass`), so the body is drawn wherever it fell.
- Mid-fall, an arm can swing up overhead for a moment: the shoulders' 95° cone is measured from the T-pose.
- Tested:
  - **Physics:** motors pull a joint to a pose and let it go.
  - **Ragdoll files:** `surface` and `drive`, and a bad `drive` key.
  - **Scene:**
    - a corpse saved mid-fall is laid down the same, and only on a model with an Animator;
    - a falling body is heard as flesh.
  - **GPU:** ten zombies falling together freeze, with their cost printed.
  - **By eye, in the factory:**
    - a rifle shot drops the zombie behind the start (`shot` cue);
    - a checkpoint after it froze, continued, shows the corpse in the same place and pose.
