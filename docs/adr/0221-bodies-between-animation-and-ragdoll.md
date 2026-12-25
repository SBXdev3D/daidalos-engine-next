# ADR-0221: Bodies between animation and ragdoll, and the dead that get up again

- **Status:** Accepted
- **Date:** 2026-12-25
- The first half of the roadmap's step D6: 35.7 of `docs/proposals/engine-features.md`, with the dead getting up from 32.3 of `manor-depth.md`. The second half is the fight: the lunge, crawling, the grab and defence items.

## Context

A body was either played by its clips or, once dead, a ragdoll for good. A shot changed nothing in how one of the dead walked but a stagger, a severed forearm left an upper arm that swung as if it still had one, and whatever fell stayed down. The owner settled that the dead get up again unless their head is gone or they burn (answer 5).

## Decision

**In the engine, for any model with a ragdoll file:**

- **Hit reactions (`scene::Strike`).** The body's ragdoll is made for a moment, off to the side: in an object layer of its own, `RagdollDesc::apart`, where nothing in the world meets it, no ray finds it and it reports no contact. Its joints are motors that turn toward the clips' pose. The blow is an impulse on the part it lands on, whose joint is weak for half a second. Only how the parts are turned against each other is read back, over the clips, so the feet stay where the clips and the footwork put them. What gives is the heaviest thing the hips carry, which is the back with the head and arms. A blow on a leg throws the back the other way. After 0.9 s the clips have it back and the ragdoll is gone.
- **Limbs that hang (`scene::LetHang`)** use the same body, whose joint above that part has no motor.
- **Getting up (`scene::FindWayUp`, `scene::RaiseRagdoll`).** Among clips that begin lying down, the one whose first pose is nearest how the bones lie, and the place and turn about up that put it there. The ragdoll's pose is left behind over some tenths of a second (`Animator::LeavePose`) while the clip plays. A ragdoll keeps its model's Animator for this.

**In the game:**

- **One of the dead felled with its head and legs on gets up again,** from 60 to 120 seconds later, with half its health, as often as it is felled. A level can give one its own time (`rests`, 0 to stay down). It waits while someone stands where it would rise. Those the bot fells, those a sequence fells, hounds, the master and the factory's dead stay down.
- **A shot to the head as it lies ends it.** So does one that takes a leg off, until crawling exists.
- **She is told:** a groan and its caption as one rises, and the first time, a line that says it has to be the head.
- **It counts once:** a kill, what it drops and what its death plays belong to its first fall. A save keeps the seconds left. The dead of an older save stay dead.

**Two clips.** The manor's six share a CC0 `get_up` from the back, whose body lay up to 14 cm under the floor. No free library has one from the front that suits them. `scripts/make_dead_clips.py` lifts the first and makes `get_up_front` from eight key poses by IK, for each character's own bones. It must be run again after a character is made anew.

**Where a shot lands.** The head now decides whether one stays down, and two old errors showed:

- A shot counted for the joint nearest where it met the body's outline. The dead walk bent, head first, so a shot at the chest took the head. It now counts for the joint nearest its line.
- The collarbones counted as arms, so a shot in the middle of the chest did half its damage. They are the torso's.

## Balance

The model of a playthrough counts what stopping them costs: two shots to the head of one that lies, or else it is met once more and walked round. By default half are stopped. Every playthrough the tests ask to finish does. The careful player on hard, who leaves one in two alone, must now spend rounds on those she fells: she finishes with 39 handgun rounds. When she did not, she died in the chapel with 45 unspent.

## Checked

- On a made-up body: a blow bends it the way it goes, by 5 to 45 degrees, while its legs and hips keep to the clip, and it is back within the second; a hanging arm hangs, through a blow too; nothing in the world touches what reacts; one that falls goes on from how it was bent; laid on its back and on its front, it chooses the right clip and no bone jumps as it begins.
- In the game, filmed on a software renderer: shot in the body, one of the dead staggers, falls, rises from its front onto hands and knees, and comes again; shot in the head as it lies, it stays. `manor.smoke.fallen` plays the first of these in a new level, `Manor/FallenGallery.level.json`.
- Not seen on a graphics card, and nobody has yet played the house with it: whether one to two minutes is the right time is for the owner's playthrough.

## Consequences

- A cleared room is clear for a while only, and rounds are worth more. The number of kills no longer says that a room is safe.
- Each reaction simulates some twelve small bodies for a second, and a hanging limb does so for as long as its owner is near its clips.
- Burning, the other end, waits for fire (D7).

## Alternatives considered

- **Shaking a few bones by code:** cheaper, but it looks the same for every blow and knows nothing of joints' limits.
- **The whole ragdoll in the world, driven to the clips:** the capsule that moves the body and the ragdoll would push each other, and the feet would slide.
- **One get-up clip, the body turned over first:** seen at once as wrong.
- **They rise only when nobody looks:** cheaper to make, and it takes away the moment that matters.
