# Proposal: ragdolls

*2026-11-27. Approved 2026-11-28 with the owner's answers (end of file). Asked for after the physics gallery (ADR-0128, ADR-0129): ragdolls were put off by ADR-0073 because the zombie had no collision shapes or joint limits, and by `physics.md` until joints existed. Joints exist now (ADR-0126). Sizes are guesses from reading the code.*

## Where things are

- **A zombie dies by playing its `die` clip** (`Kill` in `apps/sandbox/src/Combat.cpp`): its character capsule is removed, and the model falls where it stands, the same way whatever killed it and wherever it stood. It falls through a crate beside it, and on stairs its feet hang in the air. A blast or a shot doesn't move the body afterwards.
- **The zombie's skeleton is a Mixamo one** (`Monsters/zombie_hazmat`, ADR-0119): 53 joints, with hips, three spine bones, neck, head, shoulders, arms, forearms, hands, fingers, legs, feet and toes. It has no collision shapes and no joint limits.
- **Bones are entities.** The `Animator` (ADR-0020) writes each bone's `LocalTransform`, and the skin reads the world transforms. Something other than the animator can move the bones in the same way, without touching the skinning.
- **The physics has most of what a ragdoll needs:** capsules and boxes, joints with limits, groups of bodies that don't collide with each other (ADR-0128's chains), blasts that push every dynamic body, shots that push at the point hit, contact sounds per surface, and deterministic single-threaded stepping for recordings. The editor draws body outlines (`PhysicsWorld::Outlines`).
- **What it lacks:** cone-shaped limits for shoulders and hips (a hinge is one axis, and a point joint has no limits), and anything that turns a skeleton into bodies and back.

## Choices

1. **Jolt's own ragdoll, not ours built from ADR-0126's joints.** *Recommended.* Jolt has `RagdollSettings` and `Ragdoll`: parts in a skeleton, swing-twist joints (a cone plus a twist range, which is what shoulders, hips and the neck need), its own filter that stops neighbouring parts colliding, and motors that drive the parts toward a pose. Building it from our point and hinge joints would mean adding cone limits and a collision filter anyway, and tuning a chain of separate joints into something stable. `PhysicsWorld` keeps hiding Jolt, behind a `Ragdoll` API of its own.
2. **Twelve parts, not 53.** The hips, the lower spine, the chest, the head, the upper and lower arms, and the upper and lower legs. Bones without a part (Spine1, the neck, the shoulders, the hands, the feet, the fingers and toes) keep the animation's last local pose under the part above them: a dead zombie's hand stays as it was. Twelve bodies per corpse keeps a room with ten corpses at 120 bodies.
3. **The shapes and limits are a file, written by a script from the skeleton.** `zombie_hazmat.ragdoll.json` lists each part's bone, shape (a capsule along the bone, a box for the chest and hips), size, mass share and joint limits. `scripts/make_ragdoll.py` writes it from the glTF: sizes from the bone lengths and the skin's vertices around each bone, limits and mass shares from a preset for Mixamo skeletons. Any Mixamo model gets a ragdoll from the same script, and the file can be tuned by hand.
4. **Limp at once, not driven by the `die` clip.** *Recommended for the first version.* At death the parts take the bones' current pose and speed (from the last two frames, so a running zombie falls forward), and the shot's push goes to the part it hit. Joint friction keeps the body from flopping like cloth. The other option is a powered ragdoll: motors pull the parts toward the `die` clip for about 0.3 s, then let go. It looks more acted, costs one setting, and can be tried in step 22.2 once the limp one works.
5. **Corpses freeze once they settle** (the owner's choice). While falling they are bodies: shots, blasts and the player push them. Once every part sleeps, or after 10 s at most, the bodies go and the bones keep their last pose: later shots and blasts don't move them, and a room of corpses costs nothing. The zombies' navigation ignores them.

## Plan: Phase 22, three steps

### 22.1 Ragdolls in the engine (ADR-0130)

- **`PhysicsWorld`:** `AddRagdoll(settings, pose)` builds the parts and joints from a description with no Jolt types (parts, parents, shapes, masses, swing-twist limits, friction). It also has `RagdollPose` (each part's position and rotation), `SetRagdollVelocities`, `RemoveRagdoll`, and parts as ordinary `BodyId`s, so shots, blasts, contact sounds and `IsSleeping` work on them unchanged.
- **The `.ragdoll.json` file** and its reader in `resources`, with errors that name the file and the field, as level files do. `scripts/make_ragdoll.py` writes the zombie's.
- **Scene:** a `Ragdoll` component on a model's root. `Scene::StartRagdoll(entity)` reads the bones' world transforms, builds the ragdoll in that pose, gives each part the bone's speed, and stops the `Animator`. After each physics step, a system writes each driven bone's `LocalTransform` from its part, relative to its parent bone. The bones in between keep their pose.
- **Tests:**
  - The file reader, good and bad files.
  - Pose to bodies and back gives the same pose.
  - A ragdoll dropped on a floor comes to rest within its limits, with no NaN and no part through the floor.
  - A ragdoll dropped on stairs ends lower than it started.
  - The same run gives the same rest pose twice.

### 22.2 Zombies that fall (ADR-0131)

- **`Kill`** starts the ragdoll instead of the `die` clip, and applies the killing shot's push to the part nearest where it hit. A blast that kills throws the whole body.
- **Shots and blasts move corpses while they fall**, until they freeze. Their parts are of surface `flesh`, so shots throw blood and leave splatter behind, as they do on a living zombie.
- **Body fall sounds:** `make_physics_sounds.py` gets a `flesh` surface (dull thuds, cloth rustle), heard by contact speed as other surfaces are. The fixed `bodyFall` sound at death goes.
- **Saves** keep each frozen corpse's bone pose, instead of replaying the clip; a corpse still falling is saved where it is, and frozen there.
- **The powered ragdoll** (choice 4) gets tried here, with the result recorded in the ADR.
- **Check in the factory:** a zombie shot on the stairs, one against crates, one blown by a barrel, recorded at 30 fps.

### 22.3 Editor and the gallery (ADR-0132)

Corpses come only from zombies that die in play (the owner's choice): no corpses as level set dressing, so no level `ragdoll` component, `held` or `release`.

- **Editor:** the parts' outlines in the viewport while Simulate runs, as other bodies have.
- **A Ragdolls room in the physics gallery**, about 18 s:
  - one zombie shot off a ledge;
  - one blown across the room by a blast;
  - one tumbling down a flight of stairs.

  Shot and blast cues already exist (ADR-0127, ADR-0129). The only new cue is `ragdoll`, which turns a standing, animated model into a ragdoll at its time.

## Sizes

- 22.1: about 900 lines of C++ (Jolt ragdoll wrapper, file, scene system), 250 of Python, 300 of tests. Most of the risk is in mapping bones to parts and back (bone axes, the skin's scale), so that comes first, with the round-trip test.
- 22.2: about 300 lines, plus tuning by eye on recordings.
- 22.3: about 200 lines, plus the gallery room.
- **Cost at run time:** 12 bodies and 11 joints per corpse. Jolt steps a sleeping body for almost nothing. Ten corpses waking together under a blast should stay under 1 ms on one thread. I'll measure that in 22.2 with the frame stats.

## Left out

- **Hit reactions on living zombies** (a partial ragdoll that blends back into the walk). This needs layered animation, which ADR-0073 also put off.
- **Getting back up** from a ragdoll.
- **Dismemberment:** breaking a joint and cutting the mesh.
- **The player's own body.**

## The owner's answers (2026-11-28)

1. Jolt's ragdoll: yes.
2. Limp at death first; the clip-driven fall is tried in 22.2.
3. Corpses freeze once they settle.
4. Only zombies that die in play.
