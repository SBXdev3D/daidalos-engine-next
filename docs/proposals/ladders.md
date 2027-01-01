# Proposal: ladders climbed as people climb them, Phase 38

*2026-12-19. Draft for the owner, who finds today's ladders "old school FPS" and asks for realistic movement and placing on the ladder. Read from the code (the ladders in `apps/sandbox/src/Factory.cpp`, `animation::Animator` and `Pose`, the investigator's clips) and the ADRs, and a search for climbing clips online. Nothing here is measured; sizes are guesses from reading the code.*

*It follows the owner's rule of 4 December 2026 (ADR-0185): what climbs is the engine's, how she climbs is `apps/game`'s, and a level only places ladders. It leaves out what is planned already: her hands in view (31.8, the roadmap's B2), her body in mirrors and shadows (31.10 + 35.1, B3), the dead climbing ladders as an off-mesh link (36.5, D8), which use what this proposal builds.*

## Where things are

- **A ladder is a box** (`Ladder`, `min` and `max`, a level entity tagged `ladder` in the factory's rules). Within 0.5 m of it the player climbs: looking ahead climbs up at 2.1 m/s, looking below -0.4 rad climbs down, a rung's sound plays every 1.05 m, and she stops 0.2 m above the top, from where she steps off to any side. A jump lets go. Nothing places her: she floats up the box wherever she stands in it, facing anywhere, with no hands and no feet.
- **No level uses one today:** neither the factory nor the manor has an entity tagged `ladder`. The manor's library has a ladder as a prop (`Props/Made/ladder.gltf`), not climbed.
- **The animation system can do it** (ADR-0142): layers over parts of the body, root motion, clip events, two-bone IK on chains (hips to feet, shoulders to hands) with a target and a pole, and a look-at.
- **Her clips** (ADR-0143) are CC0 motion capture retargeted to her rig. They include climbing up a metre, but no ladder.
- **She has no body in first person yet:** her hands come with B2, her body in mirrors and shadows with B3.

## What "realistic" means here

- **She is placed on the ladder,** not in a box: centred between the rails, at arm's length from the rungs, following the ladder's lean, with her hands and feet on rungs. Her height is a whole number of rungs.
- **She climbs as people do:** one hand and the opposite foot move to the next rung, then the other pair, the body rising by a rung each half cycle. Slower than walking. She never stops with a hand or a foot in the air.
- **Getting on and off are movements,** not teleports: she steps onto it from the floor, turns and steps back onto it from the top, climbs over the top onto the floor, steps off the last rung at the bottom.
- **The view follows her body:** it rises in steps with the cycle, leans a little, and can look down past her feet or over her shoulder.
- **Sounds come from contacts:** each hand and foot on a rung, by what the ladder is made of.

## Plan

Two steps, each one branch, one pull request and one ADR, stacked.

### 38.1 Ladders, and a climb any body can do

*Done (ADR-0220). No CC0 library has a ladder, so the climb is IK alone, and no clip is fitted.*

In `engine/scene`, for every game and every character:

- **A `ladder` component** on a level entity, whose model is the ladder:
  - its rails' width, its rungs (the first rung's height and the spacing, or the rungs found in the model at import), and the way it faces;
  - its lean, read from the entity's rotation: a ladder against a shelf leans, a ladder fixed to a wall does not;
  - its top: a floor to climb onto (and its height), a hatch, or nothing (it ends against a wall or a shelf);
  - its surface (wood, metal), for sounds.
- **The climb solver:** given a body's rig, its arm and leg lengths and a ladder, it gives each frame:
  - the pelvis's place;
  - the rungs each hand and foot holds or reaches for, and the arcs between them;
  - the poles for elbows and knees, and the lean of the spine;
  - the contacts (a hand or a foot meeting a rung), as clip events are given (ADR-0142).
- **Clips fitted to the ladder:** a cycle clip (one rung up, one down) gives the timing and the body's motion; the solver's IK puts the hands and feet exactly on this ladder's rungs, whatever their spacing and lean. Without a clip, the solver moves the limbs on arcs by itself: less natural, and enough for a ladder seen from far, as a body of the dead climbing.
- **Getting on and off:** each mount and dismount has an anchor on the ladder (bottom, top, top climb-over). Its clip's root motion is warped to reach the anchor, so a step onto the ladder lands on a rung from wherever she started within reach.
- **The character controller** follows the solver's pelvis along the ladder. The ladder's own collision is ignored while climbing it. Something above (a shut hatch, a body at the top) stops the climb.
- **The editor** shows the rungs, the anchors and the top's floor, and warns when the top has no room to stand.
- **Tests:** the solver's hands and feet are on rungs at every rest; a cycle moves exactly one rung; a ladder with a lean and odd spacing gives the same contacts; mounting from any place within reach ends on the same rung.

**Size:** medium. About 900 lines. **Risk:** IK that looks stiff on a cycle not made for this ladder; the clip gives the motion, IK only corrects it.

### 38.2 Her climb

*Done (ADR-0240), but for the ankle caught from below, which waits for her legs (B3).*

In `apps/game`, once A1 has moved her movement there from `sandbox_game`:

- **Getting on:**
  - **From the bottom:** within reach and facing the ladder, the action button (ADR-0180) and its hand mark (ADR-0193) on the ladder (answer 2). Walking into it no longer starts a climb.
  - **From the top:** at the edge, the mark on the ladder's top; she turns and steps down onto it.
- **Climbing:**
  - **Up and down** with forward and back, one cycle at a time. About 0.5 m/s, faster with run.
  - **Letting go of the input** finishes the limb in motion and rests on both feet and both hands, breathing.
  - **Sliding down** the rails: back with run, from a ladder high enough, feet off the rungs, at up to 3 m/s, landing at the bottom.
- **Getting off:**
  - **At the top:** a climb-over onto the floor.
  - **At the bottom:** the last step lands on the floor.
  - **Anywhere:** jump lets go: she pushes off a little and falls, and the fall counts as any other.
- **The view:**
  - **Her eyes** ride the solver's head, so the view rises in steps and leans with the cycle. A setting softens it.
  - **Looking:** up and down freely; to the sides within about 70° of the ladder, and over her shoulder, one hand letting go, to about 150°: she can look down at what follows her.
- **Her hands:** with B2, her hands are seen on the rungs and rails when she looks at them.
- **What she carries:**
  - **The weapon** is put away for the climb and drawn again after.
  - **The flashlight** is clipped to her chest while she climbs, and back in her hand after: its light moves with her body.
- **Hits:** a hard hit knocks her off. With the dead's grab (32.3, D6), one below can catch her ankle; escaped as the grab is, with alternating inputs.
- **Sounds:** each contact of the solver plays a hand or a foot on a rung, by the ladder's surface (a wooden ladder creaks, an iron one rings), with her clothes and her breath (31.7, B1). The rung's sound every 1.05 m goes.
- **Third person** (`manor.third_person`, ADR-0177) and, with B3, mirrors and shadows show her whole body climbing from the same pose.
- **The old ladders go:** the `ladder` box and `LadderTop`. No level has one to convert.
- **The first ladder** is the manor library's (answer 3): its prop (`Props/Made/ladder.gltf`) becomes a `ladder` entity, up to a high shelf with something on it worth the climb.

**Size:** medium. About 1,100 lines, the clips, sounds. **Risk:** clips. See *Clips* below.

## Clips

What is needed: a step onto the ladder from the floor, a turn onto it from the top, a cycle up, a cycle down, a rest, a climb-over at the top, a step off at the bottom, a slide.

- **CC0 first, as her other clips are (ADR-0143).**
  - Quaternius' first Universal Animation Library is tagged "climbing" on OpenGameArt; whether it has a ladder is not confirmed.
  - The KIT motion database lists a capture, `86_13`, of walking up and stepping down a ladder. Its naming looks like the CMU database's, but that is not confirmed.
  - Both are checked by downloading them, before 38.1 starts.
- **Without a clip,** the solver climbs by IK alone (38.1). That is enough for the dead, but not for her in third person or in a mirror.
- **CC0 only** (answer 1): no paid pack. If neither library has a ladder, her climb is IK alone (38.1), made as natural as the solver allows: arcs, timing and the body's sway tuned by eye in third person.

## Not now

- **A ladder that moves:** the library's ladder rolling on its rail along the shelves. That is a ladder on a mover (`elevators.md`, 37.2), with her on it; worth it if a puzzle wants it.
- **Grabbing a ladder while falling past it.**
- **Ropes, drainpipes, ledges to hang from:** other climbs, on the same solver if a level asks.

## Order

38.1 can start at once: it waits on nothing in the roadmap, and the dead's ladders (36.5) can use it. 38.2 after A1 (her movement in `apps/game`), and after B2 for her hands to be seen.

## Sizes

2 steps. About 2,000 lines of C++; clips and sounds.

## Risks

- **Clips** (above): the step depends on what the CC0 libraries hold.
- **Slower than now:** a realistic climb is slower than 2.1 m/s. The ladders the levels place stay short, and the slide makes going down quick.
- **Motion in first person** can make some players ill: a setting softens it.

## Questions for the owner

1. **Clips:** CC0 only, falling back to IK alone, or a paid pack if the CC0 libraries have no ladder?
2. **Getting on:** with the action button (as doors are), or by walking into it (as now), with the other as a setting?
3. **Where are the first ladders:** the manor's library (its ladder made climbable, to a high shelf), another room of the manor, or the factory?

## The owner's answers (2026-12-21)

1. **Clips:** CC0 only. The two libraries are checked first; without a ladder in them, the climb is IK alone.
2. **Getting on:** the action button. Walking into a ladder no longer starts a climb.
3. **The first ladder:** the manor's library.

## Sources

- Quaternius, Universal Animation Library (CC0, tagged "climbing"): https://opengameart.org/content/universal-animation-library
- Quaternius, Universal Animation Library 2 (CC0): https://quaternius.com/packs/universalanimationlibrary2.html
- KIT Whole-Body Human Motion Database, a capture of walking up and stepping down a ladder (`86_13`): https://motion-database.humanoids.kit.edu/
- CMU Graphics Lab Motion Capture Database: https://mocap.cs.cmu.edu/resources.php
