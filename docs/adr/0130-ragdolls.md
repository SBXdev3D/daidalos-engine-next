# ADR-0130: Ragdolls

- **Status:** Accepted
- **Date:** 2026-11-28
- **Amends:** ADR-0020 (something other than the Animator can move a model's bones), ADR-0126 (parts of a ragdoll collide by Jolt's group filter, not by joint pairs)

## Context

Step 22.1 of Phase 22 (`docs/proposals/ragdoll.md`, approved 2026-11-28). A dead zombie plays its `die` clip where it stands: it falls through crates, hangs its feet in the air on stairs, and shots and blasts don't move it. Physics has had joints since ADR-0126, but not the cone limits shoulders and hips need, nor anything that turns a skeleton into bodies and back.

The owner's answers: Jolt's own ragdoll; limp at death first; corpses freeze once they settle; and only zombies that die in play, with no corpses as level set dressing.

## Decision

- **Jolt's ragdoll behind `PhysicsWorld`.** `AddRagdoll(desc, rest, pose)` takes a description with no Jolt types. Each part has:
  - its parent;
  - a shape, as loose objects have (ADR-0125);
  - a mass;
  - a joint to its parent: either **swing-twist** (a cone of swing about the bone, `swing` in radians about the axis across it and about the third axis, plus a twist range) or **hinge** (one axis, between two angles);
  - joint friction.

  Each part is a body, so shots, blasts, contacts, outlines and `IsSleeping` treat it like any other. `RagdollPose`, `SetRagdollVelocity`, `IsRagdollSleeping` and `RemoveRagdoll` go with it.
- **Limits are measured from the rest pose.** The parts are made in the skeleton's rest pose with world-space joints, then moved to the pose the body died in. A knee bent at death is then limited as a knee, not as if bent were straight. Jolt turns the second body (the part) against the first (its parent), so a hinge's positive angle is the part's right-handed turn about the axis.
- **Collisions inside a ragdoll:** neighbouring parts, and parts that already touch at rest (the thighs and the lower spine), pass through each other by Jolt's group filter. Other parts collide, so an arm lies on the chest instead of in it. The contact validation of ADR-0126 leaves alone bodies that have a group filter. Each ragdoll has its own group, numbered from 2^31 up, away from the hashed names of level body groups (ADR-0128).
- **Jolt's `Stabilize`** evens out the masses along each chain, because light hands on a heavy body make the solver jitter.
- **The `.ragdoll.json` file** sits next to its model. It lists the parts in order, the root first, each with:
  - the bone it moves, by node name;
  - its shape, size and center, in meters, in the model's frame at scale 1, along the bone's axes;
  - a mass share;
  - its joint (`swingTwist` by default, or `hinge`), with `axis`, `across`, `swing` and `limits` in degrees;
  - friction.

  The file also gives the whole mass, friction, restitution and damping. Errors name the file, the part and the field. A part's parent is the part of its nearest ancestor bone, which must come before it. `ParseRagdoll` lives in the scene module beside the other JSON files that use simdjson, not in `resources` as the proposal said.
- **`make_ragdoll.py`** (in the content scripts repository) writes the file for a Mixamo skeleton, with twelve parts: hips, lower spine, chest, head, upper and lower arms, upper and lower legs.
  - **Shapes:** each part's shape is fitted to the skinned vertices its bone moves most, at rest. Vertices of a bone without a part go to the part above it, so hands lengthen the forearms, feet the shins, and Spine1 the lower spine. The neck's vertices go to no part.
  - **Masses** come from a preset for people, 75 kg in all.
  - **Knees and elbows** are hinges about the axis that bends the shin back and the forearm forward, from the direction the feet point, so that bending is a positive angle from 0.
  - **The other joints** are swing-twist cones. The shoulders' cone is 95° because the Mixamo rest pose is a T-pose: arms must be able to hang down.
- **Scene:** `StartRagdoll(world, physics, model, file, velocity)` reads where the model's bones are now, from their local transforms, and builds the ragdoll in that pose. Every part gets the same velocity, the one the body had: the proposal's per-bone speeds from the last two frames are left for when a fall needs them. It then removes the model's `Animator` and adds a `Ragdoll` component.
  - **After each physics step,** `UpdateRagdolls` puts each driven bone where its part is, as a local transform under its parent. The bone keeps the world scale it started with: the zombie's bones are centimeters under a 0.01 scale. Bones between parts keep their pose under their parents.
  - **`Scene::StartRagdoll(model, file, velocity)`** reads the file once, relative to the asset root.
- **Corpses freeze.** Once every part sleeps, or after `kRagdollLongestFall` (10 s), the ragdoll leaves the physics and the bones keep their last pose. Later shots and blasts don't move them, and a room of corpses costs nothing. `FreezeRagdoll` does it on demand, and `LevelInstance::Destroy` calls it for what it removes.
- **Not in this step:** the zombie dying this way, and flesh sounds (22.2); the editor and the gallery room (22.3).

## Consequences

- A corpse is in the physics for a second or two. The zombie dropped while walking froze after 1.5 s.
- A corpse's model root stays where it died while its hips move away. Anything that reads the model's position, such as culling bounds, sees where it stood. 22.2 checks this in the factory.
- Swing-twist cones are symmetric: a thigh swings as far back as forward. Jolt's pyramid swing could set the two apart if it shows.
- Per step, the zombie's 12 parts took 1.19 ms while falling, Debug build, one thread. 22.2 measures release builds with the frame stats.
- Tested:
  - `PhysicsWorld`: bad ragdolls are refused; a ragdoll starts where it is put and goes with its bodies; a hinge bends one way within its limits; a swing-twist joint keeps its cone and twist; a body dropped on a floor comes to rest on it with knees and elbows within limits; a body dropped on stairs ends lower; the same fall ends the same twice; neighbouring parts don't touch.
  - Ragdoll files: good and bad files, with the file, part and field named.
  - Scene (a model in centimeters under a 0.01 scale): a ragdoll needs an Animator, its bones and its parts in order; the pose goes to the bodies and back unchanged; parts are sized in meters; it falls on the floor and freezes, the bone between two parts keeping its pose; freezing on demand.
  - GPU: the hazmat zombie, killed while walking, falls and lies on the floor in one piece.
