# ADR-0145: Third-person weapons

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 25.1 of the manor (`docs/proposals/manor.md`): the investigator holds and aims her pistol, as in the genre.

- She fires only while aiming.
- Aiming brings the camera over her shoulder and turns her to the view.
- A reticle tightens while the aim is held still.
- She can swap the camera's shoulder and turn round quickly.

24.5 (ADR-0144) left these waiting for the manor's own controls.

The shots, ammunition, reloads, recoil, sounds, muzzle light and hits are still the factory's: the manor plays its rules (ADR-0144). Their first-person player shoots from its eyes along its view.

## Decision

- **The manor's controls** extend the factory's table (`ManorRules::Controls`).
  - New controls: aim (right mouse button or left shoulder, plus the left trigger as a fixed axis), swap shoulder (V), and the quick turn (X or D-pad down).
  - On a gamepad, the run moves to the left stick's click, because the left shoulder aims.
  - The manor binds its own table over the factory's actions, with action ids from 64 on.
  - The controls' names are in the manor's text, in English and French.
- **Five fields on the factory's `Player`,** which its own game leaves at their defaults:
  - `mayFire`: the manor fires only while aiming;
  - `aimPoint`: shots go from the eyes to the point the camera's centre sees, so they land under the reticle despite the camera's offset;
  - `spreadScale`: the reticle's tightness widens or narrows the weapon's spread;
  - `speedScale`: she walks at 40% while aiming;
  - `showCrosshair`: the manor hides the factory's crosshair.
- **Aiming** (`apps/manor/src/ThirdPerson.cpp`):
  - **Camera:** the arm comes in to 1.15 m and the shoulder offset widens to 55 cm, both eased.
  - **Body:** she turns to the view at 900°/s.
  - **Upper body:** a layer from `spine_02` plays a blend space of the aim's three poses (down, level, up) by the view's pitch, over ±60°.
  - **Reload:** the same layer plays `pistol_reload` while the factory's reload runs.
  - **Recoil:** a second, additive layer adds `pistol_shoot` at each shot.
  - **The reticle** tightens over 1.2 s held still. It opens as she moves or the view turns faster than 1 rad/s, and a shot opens it to 30%. The spread goes from 2.5 times the weapon's, just raised, to 0.12 times, steady.
- **The pistol** is a model of its own (the factory's service pistol until the manor's arms), placed at her right hand every frame.
  - Aiming, its barrel points at the aim point; otherwise it follows the forearm.
  - Placing it rather than parenting it to the hand bone avoids fitting the model to MPFB2's hand axes, and it points exactly where the shot goes.
- **The quick turn** turns the view half round, and her body follows at 1080°/s.
- **`manor.hold_aim`** holds the aim for captures and the `manor.smoke.aiming` test, which send no input.

## Consequences

- **Feel:** aiming and the pistol were checked in captures in the hall. Firing and reloading were not, since they need input; the factory's logic under them is unchanged and tested.
- **The off hand** follows the aim clip, not the gun: two-handed IK on the grip waits for the manor's own pistol model and its grip point (28.2).
- **The muzzle flash and casings** still come from the factory's weapons at her eyes. The light is right; the casings fly from the wrong place until the manor's weapons replace the factory's (with the shotgun and knife).
- **The factory's rifle** stands in for the shotgun.
- **The knife:** none yet.

## Alternatives considered

- **Shooting from the gun's muzzle along the barrel:** realistic, but then shots miss the reticle near walls. The genre aims from the camera's centre.
- **Parenting the pistol to the hand bone:** the gun's orientation would need fitting to the rig's hand axes by trial, and it would wander from the aim as the clip moves the wrist.
