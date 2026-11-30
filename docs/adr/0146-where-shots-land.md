# ADR-0146: Where shots land

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 25.2 of the manor (`docs/proposals/manor.md`): where a shot hits a body should matter.
- A head shot does more than one to an arm.
- A wound shows on the body, and moves with it.
- A zombie shot in the legs is slowed.

The factory's zombies (which the manor plays with, ADR-0144) are one capsule each. Every hit on the capsule did the weapon's damage and the same short flinch, and blood went only onto the wall behind (ADR-0131).

## Decision

- **The part struck** is the nearest joint of the zombie's pose as last drawn (`Animator::ModelPose`), among the nodes its clips move.
  - Its zone comes from the bone's name, for the Mixamo rig of the hazmat zombie (`mixamorig:LeftUpLeg`) and the Unreal mannequin's names of the manor's people (`thigh_l`) alike: head and neck, arms from the shoulder to the fingers, legs from the hip to the toes, and the torso for the rest (`Wounds.hpp`).
- **Damage by zone:** the head takes three times the weapon's damage, the torso once, the legs 0.6 times and the arms half.
  - The flinch is the longest of the zones hit: 0.9 s for the head, 0.6 s for a leg, 0.5 s for the torso and 0.3 s for an arm.
  - Leg wounds add a limp: 2% per point of damage, up to slowing the zombie to 45%. Its walk clip slows with it.
- **Wounds on the body:** at each hit, a blood decal (ADR-0060) becomes a child of the bone struck.
  - It is a 16 cm box looking into the body along the shot, its transform expressed in the bone's space.
  - It moves with the bone, and falls with the ragdoll (ADR-0131), since the ragdoll drives the same bone entities.
  - At most ten wounds per zombie.
  - No renderer change: entity decals apply in the G-buffer and in rays as the level's do.
- **Both games:** the factory's zombies take the same zones and wounds. Head shots now finish them sooner.
- **Testing without input:** the test room has a target zombie, and `Manor/Sequences/wound_test.sequence.json` shoots its head, chest and leg with shot cues (ADR-0129), which wound as the player's shots do.

**Tests:** `WoundsTests.cpp` covers:
- the bones of both rigs falling in their zones;
- the ordering of damage and flinch by zone;
- the nearest joint.

## Consequences

- **What the captures show:** wounds appear as dark red patches on the hazmat suit, where the sequence's chest and leg shots landed. On its grimy yellow they are faint. The civilians' skin and clothes (25.4) will show them better, and their colour can be tuned then.
- **Knockdowns and getting up:** not here. The hazmat zombie has no clip to get up with. The civilians, made on the investigator's skeleton, have Quaternius' get-up clip (25.4).
- **Accuracy:** a hit is placed by the nearest joint, not by the mesh. A shot at the edge of a wide body can count for the joint across from it. With the capsule as the body hit, that is within a few centimetres for limbs and head.

## Alternatives considered

- **A capsule per bone in physics** (hit boxes): exact zones, but one more set of bodies per zombie, kept in step with the pose. The ragdoll's bodies exist only once it falls.
- **Wound masks painted into a texture per zombie:** wounds would follow the UVs and look painted on, but that needs a texture per instance and a pass to paint them. The decals do it with what is there, and they show in reflections too.
