# ADR-0243: Her body, and an ankle caught

- **Status:** Accepted
- **Date:** 2027-01-02
- The roadmap's step B3: 31.10 of `proposals/manor-feel.md`, 35.1, and what ADR-0240 left of 38.2.

## Context

In first person the heroine was a pair of arms: no mirror showed her, no lamp cast her shadow, and looking down showed the floor. So ADR-0240 left out the one thing of the climb that needs legs: a hand that closes on an ankle from below.

## Decision

- **Her whole model, in the first person's place** (`apps/manor/src/FirstPersonBody`). It walks on her own steps: the phase of the walk clip is that of her gait, which the sound of her steps comes from, so that a foot is seen to land as it is heard. Hips turn to where she goes and her back and head to where she looks; she walks backwards with the same clip reversed; standing, her feet are planted and she turns by stepping. `manor.body` turns it off.
- **Her arms follow the ones that are seen.** They were made for the camera, not for a body, so hers reach for the same wrists by IK, with the same hands and fingers: whatever the hands in view do, the mirror has it, without a second set of clips. Without hands in view, her arms hang and swing.
- **What sees what** is said by each part's ray visibility. Her own eyes see her clothes and shoes, never her head, hair or second pair of arms; mirrors, bounced light and shadows have all of her; another camera (photo mode) sees all of her and not the arms made for the first person; a cutscene has its own.
- **Who wears a light casts no shadow in it.** The flashlight is on her chest, inside her own shadow. `Light::worn` and `RayVisibility::wearer` keep the two apart, with a ray mask of its own; every other light has her shadow. The muzzle flash is worn too.
- **The model** (`scripts/make_heroine_body.py`): her bare arms are replaced by the gloved ones of the first person, which have the same bones, and her clothes are cut in a shirt and trousers. What her own eyes would see into is closed: short sleeves on the first person's arms, and the lower half of her shirt with a rounded top, for a ladder, where her eyes are behind her chest so that both hands show (ADR-0240).
- **Mirrors.** A reflection in a smooth surface keeps at most 8 frames of the past instead of the surface's own count, and never takes the past of a surface beside it that does not reflect: what moves in a mirror is not where the mirror's surface says it was. The looking glass of the manor is newer glass now, without stains: with them nobody could be made out in it.
- **An ankle caught.** One of the dead that can take hold of her, comes to a ladder she is on and finds the foot that stands within reach (0.3 to 1.75 m over its own feet) closes both hands on it, by IK, one over the other, instead of striking. `Climb::StandingFoot` is the foot that stays on its rung in a step. She looks down at it once, over her shoulder on its side; then the view is hers again. She does not climb while it holds; the foot is pulled off its rung and kicks as she pushes. She breaks free as from any grab (ADR-0222, ADR-0238), and a knife or a flash grenade works too. It pulls three times, each for half a bite, and at the third she comes off the ladder. Who strikes her while she gets on still knocks her off. As her look swings down to it, past her own shoulder, both shoulders go back under the lower edge of her view by as much as that look asks for (`ShoulderAway`), so that no sleeve is seen to end in the air; the same holds for any look down from a ladder.

## Checked

- Unit tests: the legs' way and stride, where the walk is put by its phase, turns and poses over a clip, the wearer's shadow, the standing foot, an ankle in reach and out of it, and its pull. A GPU test: who wears a light casts no shadow in it, and does in another; and, for every way she may look from a ladder, where her arms end is out of her view.
- Smoke tests: `manor.smoke.mirror` and `manor.smoke.ankle`, each with a level of its own.
- In the game, on a software renderer: filmed from her eyes, from a camera round her and in the looking glass, standing, walking each way, crouching, on steps, on a ladder, with the handgun; and the ankle, pulled down by it.
- Not played by anyone yet, nor run on a graphics card: what her body costs there is not measured. At the software renderer's 6 to 16 frames a second the picture in a mirror is soft and grainy, and trails a little as she moves.

## Alternatives considered

- **A body without arms, and the first person's arms in mirrors:** they end above the elbow, and float.
- **Her real head as the camera:** on a ladder it is between two rungs, and neither hand is in view.
- **Her whole shirt in view on a ladder:** it fills the lower half of it.
- **A body in the factory:** it has no model of her hero; its first person stays a pair of arms.
