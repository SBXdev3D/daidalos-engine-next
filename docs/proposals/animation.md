# Proposal: movement that carries weight

*2026-12-03. Not approved yet. Asked for by the owner after the manor's last step (ADR-0168): the animations are not good enough, and the bar is the remake of Resident Evil 2. The owner's answer so far: better systems first. A new model for the investigator is being made apart from this (a Meshy model from the owner's pictures); what it changes here is said where it matters. Sizes are guesses from reading the code.*

**Nothing is taken from Capcom's games:** no clip, no data, no measurement of theirs. What is shared is what such games do with their clips, which is published craft: talks, papers and other engines' documentation.

## What this will and will not reach

That game's animation is actors on a capture stage and a team of animators. This plan has neither. It changes what the engine and the game do with the clips they have, and that is a large part of what reads as quality: feet that stay where they are put, a body that takes time to start and stop, a gun that is held, a head that looks, hair that swings, a blow that lands.

- **Realistic:** clearly better than today in every one of those, measured and filmed.
- **Not reachable this way:** the acting inside the clips. Their timing and poses stay the free library's, which is stylised. Better clips are a separate question (the last section).

## Where things are

Read from the code, not remembered.

- **Nobody has seen her move.** "Movement was checked only in still captures, since no input is sent to the game while the owner may be at the machine" (ADR-0144). Every animation step since was tuned on stills and on films of sequences, where she stands. This is the first thing to fix.
- **Her 28 clips are Quaternius' free library** (ADR-0143). Sixteen are never played in the house: `pistol_idle`, `idle_look`, `idle_arms_folded`, `torch_idle`, `lantern_idle`, `carry_walk`, `pick_up`, `interact`, `open_chest`, `push`, `climb_up`, `drink`, `hit_chest`, `hit_head`, `hit_knockback`, `get_up`.
- **She moves at speeds no clip was made for.** One blend space over speed holds the idle and three gaits, each where its clip travels:

  | Clip | Its speed | Its cycle |
  |---|---|---|
  | `walk` | 0.99 m/s | 1.37 s |
  | `jog` | 5.36 m/s | 0.97 s |
  | `run` | 8.15 m/s | 0.70 s |

  The game walks at 1.2 m/s and runs at 4.3 (ADR-0144). Her run is three quarters of the jog blended with a quarter of the walk, two different gaits averaged, and the sprint is never reached. ADR-0144 says it: "a jog clip at a walk's speed slides most".
- **She has one direction.** Aiming, she faces the view and moves any way at 40% of her speed, with the forward walk: sideways and backwards, she slides.
- **Her speed is set at once** (`velocity = wish * speed`, `apps/sandbox/src/Factory.cpp`): no start, no stop, no lean.
- **She turns without stepping:** 540° a second towards her way, 900 aiming, 1080 for the quick turn.
- **Clips change by cross-fade:** for about 0.2 s two clips' legs are averaged.
- **Her feet find steps, and nothing holds them.** Two-bone IK sets a foot on the stair under it (ADR-0144), a frame late (ADR-0142). A foot on the ground is not kept where it stands.
- **The gun is placed, not held** (ADR-0145). It sits at her hand and turns to the target by itself, so the wrist does not follow it, and the off hand follows the clip, not the grip.
- **Her head looks at nothing.** The engine's look-at chain is not used on her.
- **A blow moves the camera, not her** (`HurtPlayer`: a kick of the view and a sound).
- **Nothing on her swings.** The ponytail is one piece on the head's bone.
- **She has no face to move:** the rig has no eye, eyelid or jaw bone, and shape keys are not exported.
- **The dead play one clip at a time,** of eight (`wait`, `walk`, `attack`, `hit`, `hit_head`, `hit_knockback`, `get_up`, `die`): no layer, no look-at, no IK. A hit's clip stops the walk.

**What the engine has** (ADR-0142): layers with masks, additive layers, blend spaces in one and two dimensions played in step, root motion (travel, not turns), clip events, playback speed, two-bone IK, a look-at chain, and ragdolls for the dead (ADR-0130). Most of what follows is built on these.

## Choices

1. **See it first: a scripted player, a gym and numbers.** *Recommended, and first.*
   - **A scripted player:** `manor.script <file>` feeds timed actions (move, look, run, aim, crouch, turn round, fire, reload, use) into the game's own action map. Nothing is sent to the system: the rule about keys stands.
   - **A gym** in `TestRoom.level.json`: a straight with a grid on the floor, a figure of eight, stairs, a hinged door, a table with a pickup, and a dummy that hits when told.
   - **Films** of each track from the side, the front and the game's camera (ADR-0123).
   - **Numbers** from each run, as a test's output and a table:
     - foot slide: centimetres a planted foot travels per metre walked;
     - turn slide: degrees turned with both feet down;
     - ground error: centimetres between a planted foot and the floor;
     - pose jumps: the fastest a joint turns at a change of clip.
   - A film and a table of today's game come first: the baseline every step is held against.
2. **Still no animation graph.** ADR-0142 chose plain code that picks clips over a state machine in the engine, and that stands. What grows is the set of pose functions in `animation/` (inertial blending, foot contacts, stride warping, spring chains), tested without a scene as `Pose.hpp` is. `ThirdPerson.cpp` (454 lines) is cut into the camera, the legs and the upper body before it grows.
3. **Inertial blending instead of cross-fades.** *Recommended.* The new clip takes over at once, and the difference from the old pose dies away joint by joint on a damped spring (the method published for Gears of War 4). Only one clip moves the legs at any time, which holding feet needs: with a cross-fade two clips disagree about which foot is down. An option of a layer, on for characters.
4. **Each gait at its own pace, not a blend across gaits.** *Recommended.* The walk's clip serves up to about 2 m/s and the jog's above. The gap between the clip's speed and hers is shared by the playback rate and by **stride warping**: the legs' IK shortens or lengthens the stride. How it is shared is tuned in the gym. The sprint stays unused unless the game's speeds change.
5. **Weight: time to start and to stop, and a lean.** The capsule takes about 0.25 s to reach a walk and 0.35 s to stop, and the pelvis and spine lean into the change and into turns, a few degrees. **Control answers later than now.** That is the genre's feel and it is the owner's call (question 1). The times are settings.
6. **A planted foot holds, and a turn on the spot steps.**
   - Each clip's contacts are found when it is loaded: a foot low and slow in the model's space is down.
   - A foot that is down keeps its place in the world until its clip lifts it, or until holding it would stretch the leg.
   - Standing, her hips follow the view up to about 50° on planted feet, then one foot lifts, steps on an arc and the other follows. The quick turn is two fast steps.
   - IK runs on this frame's placement, not the last.
7. **Moving while aiming** needs clips she does not have (question 2).
   - **With the library's full editions:** its eight directions in a two-dimensional blend space, which the engine has. *Recommended.*
   - **Without:** her legs turned up to 45° towards her way under an upper body that keeps the aim, and the walk played backwards for going back. A patch: better than sliding, visibly not a strafe.
8. **The gun is held.**
   - It hangs from a socket on her right hand.
   - The right arm's IK puts the hand where the barrel points at the aim, and the left hand goes to the grip. IK ends get a rotation, which the engine's chains lack.
   - The upper body twists to the view before the feet step (choice 6).
   - A breath and a sway are added while the aim settles, and a shot kicks a spring as well as its clip.
   - Not aiming, the gun is carried low (`pistol_idle`, unused today).
9. **Her head leads.** The look-at chain on her neck and head: the aim point while aiming, else the nearest thing she can use, else what last hurt her, else along the camera's view, within limits and with pauses.
10. **Spring chains for what swings.** A chain of bones, each pulled to its animated pose by a damped spring, with gravity, its own inertia and a few capsules to collide with. Stepped at a fixed rate, so a recording comes out the same twice. The ponytail gets four bones by script. The new model's jacket, collar and holster get theirs.
11. **Hurt.**
    - A blow adds a flinch from the side it came from (`hit_chest`, `hit_head`) and pushes a spring through her spine. The master's blows knock her down and she gets up (`hit_knockback`, `get_up`).
    - **Wounded:** under half her health she is slower and hunched, a hand to her side; under a quarter she limps. No clip exists for these: the pose and the limp are made by script and IK. This is the item most likely to look made. It is filmed and the owner keeps or drops it (question 4).
12. **Her hands in the world.** The clips she has and never plays, on the upper body so that she keeps moving: taking a thing with the hand brought to it by IK, a door's handle, the item box, drinking, the flashlight's pose, a look around after standing a while. Going through a hinged door, a hand goes to its leaf.
13. **The dead** (question 3).
    - Their heads follow the player.
    - Each one gets its own pace, phase and posture from a seed, kept by saves.
    - A shot flinches the part it hit on a spring, and hit clips play on the upper body: a hit no longer stops the walk unless it staggers.
    - Arms reach within 1.5 m, and feet find stairs.
    - The dogs' heads follow and they lean into turns.
14. **The face,** if the model allows. Five bones from MPFB2's full rig (two eyes, two upper lids, the jaw), moved over by script: blinks, eyes that dart, a mouth that opens in pain. A one-piece generated head with painted eyes cannot do any of it, which weighs on how the new model is made.

**Not recommended: root motion for her locomotion.** Feet would never slide, but the clips' speeds are far from the game's, and control would wait on the clips. The capsule leads, as ADR-0144 chose, and choices 4 to 6 make the feet agree with it.

## Plan: Phase 31, nine steps

Each step ends with the gym's films before and after, its numbers, and tests.

### 31.1 Seeing it (ADR-0177)

Choice 1: the scripted player, the gym, the measures, and the baseline.

### 31.2 Inertial blending (ADR-0178)

Choice 3, in the engine, with choice 2's cut of `ThirdPerson.cpp`. Tests on plain poses: the pose is continuous at the change, the difference is gone after its time, and a change during a change stays continuous.

### 31.3 Gaits and weight (ADR-0179)

Choices 4 and 5, and choice 7 by whichever way question 2 decides. Target: foot slide on the straight under a fifth of the baseline's, before any foot is held.

### 31.4 Feet (ADR-0180)

Choice 6. Targets: foot slide under 1 cm per metre on the straight and the figure of eight, no turn slide standing, ground error under 1 cm on the stairs.

### 31.5 The gun and the head (ADR-0181)

Choices 8 and 9.

### 31.6 What swings (ADR-0182)

Choice 10, on the current model's ponytail first.

### 31.7 Hurt, and her hands (ADR-0183)

Choices 11 and 12.

### 31.8 The dead (ADR-0184)

Choice 13.

### 31.9 The face (ADR-0185)

Choice 14, once the new model is decided.

## Sizes

- **31.1:** about 500 lines of C++, 200 of Python, the gym's level. The measures are the part to get right: a wrong number misleads every later step.
- **31.2:** about 400 lines and their tests.
- **31.3 and 31.4:** about 900 lines together. The most tuning of the plan, all of it on the gym's films.
- **31.5:** about 500 lines, and a grip and a socket on the pistol's model.
- **31.6:** about 350 lines, and bones added by script.
- **31.7:** about 600 lines. The wounded pose is the risk.
- **31.8:** about 500 lines.
- **31.9:** about 300 lines, and the rig's script.
- **Cost at run time:** a few IK chains, a look-at and a spring chain per character, on the CPU. Small beside the 4 to 5 ms the shared skeletons gave back (ADR-0168), and measured with the frame log on the hall's tour.

## Left out

- **Motion matching:** it needs hundreds of captured clips.
- **Paired moves:** one of the dead holding her, a bite she pushes off. They need clips made as pairs.
- **Cloth simulation and hair strands:** spring chains only.
- **Speech and facial acting.**
- **The camera's own feel** (lag, sway, a shake on a blow beyond today's kick): its own piece of work.
- **Ladders and slopes.**

## Better clips, later

The systems come first because they improve any clips. The clips can still be raised after, and nothing above is lost when they are:

- **The same library's full editions:** over 120 and over 130 clips for the free editions' 43 and 43, "locomotion in 8 directions" and zombie locomotion among them, CC0 like the free ones, so they can be committed. Sold on the author's page. I have not seen their lists of clips.
- **Bought motion capture:** better again, but such licences usually forbid publishing the files, and this repository is public. They would live outside it.
- **The owner's own capture** from video: theirs to publish, made for this game, below a studio's.

## Questions for the owner

1. **Weight:** about 0.25 s to reach a walk and 0.35 s to stop, tuned on film, or control at once as now?
2. **The library's full editions:** bought, for the eight directions (choice 7)? Without them, moving while aiming is the patch.
3. **The dead:** in this phase (31.8), or the investigator only?
4. **Wounded states made by script:** tried and judged on film, or left until clips exist?
5. **Reviews:** a film to look at after each step, or the steps in a row and one review at the end?
6. **When:** start now on the current investigator, as recommended (the skeleton's names stay, so the work carries to the new model), or wait for the model?
