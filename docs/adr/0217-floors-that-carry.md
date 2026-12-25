# ADR-0217: Floors that carry

- **Status:** Accepted
- **Date:** 2026-12-25
- Step J1 of the roadmap: 37.1 of `docs/proposals/elevators.md`. Builds on ADR-0018's characters and ADR-0214's feet.

## Context

Nothing that moves carried a character. `MoveCharacter` asked Jolt for the ground's velocity and set the walking velocity in its place. Tested on a platform: going up it pushed her up, going down it left her hanging by one step of its fall (25 mm at 1.5 m/s), and going across it slid away under her. The ride counted as her own speed, so she would have run, been heard, and planted her feet in the air.

## Decision

- **A character goes with the kinematic body it stands on,** at that body's velocity where it stands, turning included, plus its own. The player and the dead alike.
- **`CharacterVelocity` is its own speed,** and `CharacterCarry` what carries it. Over the level's ground, a body goes at the sum: one that dies on a lift falls with the lift's speed.
- **In the air it keeps what carried it,** until it lands. A wall, a ceiling or a floor in its way takes that first. A ladder takes it too (`DropCharacterCarry`), and so does being put elsewhere.
- **On a floor that goes down, it walks on the floor where that is, then is let down to where it will be,** as far as nothing else is under it: Jolt sweeps against the floor before it has moved, and stopped it at once.
- **What carries moves first in a fixed step.** `Scene::CarrierSystems` run, the kinematic bodies get their places, then the fixed systems move the characters, then Jolt steps. The doors are there now: they too move with others against them. What a fixed system moves still reaches its place in the same step, but carries a step late.
- **What is made of her walk goes by her own movement** (`Player::walked`): footsteps, creaks, the noise the dead hear, the run, the view's sway, the third-person body. The dead's walk too.
- **Feet that stand go with the floor:** `Animator::SetCarried` takes how far floors have carried the body.

## Checked

On a platform eased to 1.5 m/s at 1 m/s², at every step:

- Ten meters up and ten down, she stays within 2 mm of where she stood on it, on the ground all the way, at a speed of her own of nothing.
- Across, turning, walking on it up and down, jumping on it, stepping off onto a landing while it still rises, standing on a landing's edge as it leaves.
- A crate, a bottle and a two-limb ragdoll stay on it, as they did before.
- In a scene, a floor moved by a carrier system and one who stands on it.
- A walk on a floor that moves takes the same steps as on one that does not.

No level has a floor that moves yet, so nobody has been seen riding in a game: J2 and J3 bring that.

## Consequences

- A body does not turn with a floor that turns: it goes round with it, and faces where it did.
- She is not carried by a dynamic body, such as a crate, nor by a conveyor (ADR-0127).
- The camera is drawn between fixed steps, and a kinematic body's model at its last one: J2's movers have to be drawn in between too, or a lift will tremble around her.

## Alternatives considered

- **Moving the bodies before the characters, in Jolt too:** a rising floor would be in her feet at every step, for Jolt to push out.
- **Making her a child of the floor:** her place would be the floor's, and every ray, noise and path is in the world's.
