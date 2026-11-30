# ADR-0144: The third-person camera and movement

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 24.5 of the manor (`docs/proposals/manor.md`): the investigator (ADR-0143) seen from behind, as in the genre.
- A camera over her shoulder that walls pull in.
- Movement relative to the camera, at a walk and a run.
- Her body turning to where she goes.
- Her clips blended by speed.
- Her feet on steps.

The grey-box house (ADR-0141) is played with the factory's rules (ADR-0140): their `Player` is what collides, opens doors, takes pickups, is hunted by the zombies and is saved. The factory already moves its player relative to where its camera looks.

## Decision

- **The manor gets its own rules, `ManorRules`,** which wrap the factory's:
  - They pass everything through, and after each level is built they add the third person (`AddThirdPerson`).
  - The factory's player stays the body's brain and eyes: its capsule moves it, its eyes (its entity) still serve doors, pickups and shots, and its first-person weapons are hidden every frame.
  - The ADR-0140 link to the factory's library stays: the doors, keys, pickups and stand-in monsters are still the factory's until Phases 25 and 26 replace them.
- **The factory's speeds become settings,** `Settings::walkSpeed` and `runFactor`. The factory keeps its Doom pace (3.5 m/s, 1.7×). The manor walks at 1.2 m/s and runs at 4.3.
- **The body** (`apps/manor/src/ThirdPerson.cpp`): the investigator's model is placed at the capsule's feet every frame.
  - **Turning:** she turns towards the way she moves, at up to 540° a second, once she moves faster than 0.3 m/s, by the short way round (`TurnTowards`).
  - **Locomotion:** a 1D blend space over speed: idle, walk, jog and run, each placed at the speed its root travels in its clip. Those speeds are measured from the clip set when she is made: walk 0.99, jog 5.36, run 8.15 m/s. Crouching swaps in a space of the crouched idle and walk (0.76 m/s).
  - **Root motion:** the clips play in place (`SetRootMotion("Root")`, ADR-0142). The capsule moves her, so control answers at once. Root motion is for one-off moves (climbing, a grab) when they come.
  - **Death** plays her death clip.
- **Feet on steps** with two-bone IK (ADR-0142).
  - Under each foot, where the clip puts it, a ray finds the ground. A foot within 45 cm of the capsule's floor is set on it, its knee pointing ahead, and the body is lowered so the lower foot reaches.
  - **Feedback bug found:** the first version aimed from last frame's pose, which IK had already bent, so each frame the foot climbed one step higher until the leg pointed up. The `Animator` now also gives `AnimatedModelPose()`, the pose before IK, and a test covers it.
- **The spring arm** (`PlaceArm`): from the head (1.55 m above the feet, 1.0 crouched), 45 cm to the right and 2.4 m back along the view.
  - A ray from the head finds the walls between, and the camera stops 25 cm before them at once. It moves back out at 3 m/s.
  - The camera is an entity of its own. It takes over only from the player's eyes, so photo mode's and cinematics' cameras are left alone.
- **Tests** (`daidalos_manor_tests`):
  - the arm behind and to the right, rising as the view looks down;
  - a wall pulling the camera in;
  - turning the short way, by no more than its step;
  - the animated pose staying where the clips put it, under IK.

## Consequences

- **The grey box is played in third person:** doors, keys, pickups, stand-in zombies and saves all work as they did.
- **Not done in this step, waiting for the manor's own controls in 25.1:**
  - Aiming, which brings the camera closer and turns her to the view.
  - Swapping shoulders.
  - The quick 180° turn.
  - Turning on the spot with stepping feet: she now turns in place without stepping.
- **Still first-person:** shots still leave from her eyes along the camera's view, and the crosshair is the factory's. 25.1 aims her gun.
- **Sliding:** between clip speeds, the blend leaves a little foot sliding. Walk and jog strides differ, and a jog clip at a walk's speed slides most.
- **Not seen moving:** movement was checked only in still captures, since no input is sent to the game while the owner may be at the machine. The feel needs someone playing, as the proposal says.

## Alternatives considered

- **Locomotion by root motion:** feet never slide, but control lags behind the clips. The genre's remakes mix the two. Here the capsule leads, and root motion waits for moves that need it.
- **A camera that sweeps a sphere:** smoother against corners than a ray, but the physics world has no sphere sweep yet. The margin covers most of the difference.
- **Writing the manor's own player now:** it would duplicate the factory's doors, pickups, saves and the zombies' targeting before Phase 25 replaces them.
