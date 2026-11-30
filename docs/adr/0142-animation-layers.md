# ADR-0142: Animation layers, blend spaces, root motion, events and IK

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 24.3 of the manor (`docs/proposals/manor.md`). The `Animator` (ADR-0020) cross-faded one clip into another. A third-person character needs more:

- walking at any speed and in any direction;
- aiming while walking, with the upper body playing its own clip;
- a breath or a flinch added on top of whatever plays;
- starts, stops and turns moved by the clip itself (root motion);
- footsteps and a reload's click at the right moment of their clip;
- feet on stairs, the off hand on the gun, and the head following what it looks at.

Masks and IK need the hierarchy, which the clip set didn't keep.

## Decision

- **The pose functions live in `animation/Pose.hpp`** and work on plain poses (a local transform per node) and parents, so they are tested without a scene:
  - `ModelSpace`: forward kinematics.
  - **Blend spaces:** `MakeBlendSpace` and `BlendWeights`.
    - A 1D space blends the two points around the parameter, clamped at the ends.
    - A 2D space is cut into Delaunay triangles once, by brute force: spaces have a dozen points.
    - Inside a triangle, the barycentric weights reproduce the parameter. Outside, the nearest edge is used.
  - **Layers:** `BlendInto` (over, by a weight per node) and `AddOnto` (the difference from a reference pose, scaled by the weight). `MaskFrom` makes a mask from root names, with every node below them.
  - **`SolveTwoBone`:** the middle joint is placed on the triangle of the two bones and the reach, on the pole's side of the line to the target. Then the first bone turns onto it and the second onto the target, by minimal model-space rotations. Bone lengths are kept, a target out of reach stretches the chain towards it, and the weight blends from the pose.
    - A first version followed Holden's angle form. It measured unsigned angles, so it bent the wrong way when the elbow started on the far side of the pole. The direct construction has no such case, and its test covers both sides.
  - **`LookAt`:** the whole turn from the head's forward to the target, limited to a maximum angle, shared along the chain by each joint's share of what is left.
  - **`EventsPassed`:** the events between two times, in the order they happen across a loop.
- **The clip set keeps the hierarchy:** `parents` and `names`, filled by `AssetLibrary` from the glTF nodes.
- **The `Animator` keeps its API as layer 0** and gains:
  - **Layers:** `PlayBlend` and `SetParameter` (a blend space's clips play in step: the space's time is a phase, and its cycle lasts the clips' durations weighted at the parameter). `AddLayer({roots, additive})` with `Play(clip, options, layer)` and a weight that fades (`SetLayerWeight`).
    - A layer weighs only on the nodes its clips move, within its mask.
    - An additive layer adds its difference from its clip's first pose.
  - **Root motion:** `SetRootMotion("hips")` makes the base layer play in place. The root keeps its height, its across-the-ground travel is gathered (a fading clip as much as it still shows, and a cycle's whole travel across a loop), and `TakeRootMotion` gives it in the model's space. Turning about up is not extracted yet; the character's turns are the game's (24.5).
  - **Events:** `SetEvents(clip, events)`, and `TakeEvents` after a layer weighing half or more passes them. For a blend space, the heaviest clip's events are used.
  - **IK:** `AddTwoBoneIk(root, middle, end)` with `SetIkTarget(target, pole, weight)` in the world, and `SetLookChain`/`SetLookTarget`. They are applied after the layers, through the model root's last world transform. `UpdateAnimators` passes it.
  - `ModelPose()` gives the last model-space pose, for the game's own needs (a hand's place, a foot's height).
- Only the nodes some layer, IK or look-at moves are written, as before: what the game sets on other nodes stays.

**Tests:** `PoseTests.cpp` has 17 tests.
- Forward kinematics.
- 1D and 2D blend weights, with the parameter reproduced inside and clamped outside.
- Masks and additive turns.
- IK: the hand on the target with bone lengths kept, the elbow on the pole's side on both sides, a far target stretching the arm, and weight 0 changing nothing.
- Look-at, reached and limited.
- Events across loops.
- The layered `Animator`:
  - a blend space in step;
  - a masked layer and its fade;
  - an additive layer;
  - root motion across a loop;
  - events in order;
  - IK to a world target through the model's placement.

The existing animation and ragdoll tests pass unchanged.

## Consequences

- The player (24.4, 24.5) and the monsters (Phase 25) are built on these, with no state machine in the engine. The game decides what plays and passes the parameters.
- IK targets are one frame behind the model's own move, because the world transforms are propagated after the animators. At walking speed that is a few centimetres, and the feet's raycasts will use this frame's capsule.
- Each frame costs one sample per playing clip plus one forward-kinematics pass per IK chain. That is small for the manor's few dozen characters.

## Alternatives considered

- **An animation graph or state machine in the engine** (as Unreal's Anim Blueprints): a large tool, and the manor's two kinds of characters are better served by plain code that picks clips.
- **Ozz-animation:** good and fast, but it would replace the engine's clips, skinning path and the ragdolls' use of the `Animator`. The manor needs the features, not a new runtime.
- **FABRIK or CCD for every limb:** iterative, and only two bones are needed for arms and legs, which the analytic solution handles exactly.
