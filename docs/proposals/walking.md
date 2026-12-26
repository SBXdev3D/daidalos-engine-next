# Proposal: the dead walk as people do, Phase 39

*2026-12-22. Draft for the owner, who wants the enemies to walk naturally in the manor, "not like it's following waypoints": on stairs, round chairs and other things. Read from the code (the zombies' movement in `apps/sandbox/src/Combat.cpp`, `navigation::NavMesh`, her feet on steps in `apps/manor/src/ThirdPerson.cpp`, `animation::Animator`) and the ADRs. Nothing here is measured; sizes are guesses from reading the code.*

*It follows the owner's rule of 4 December 2026 (ADR-0185): how a body walks is the engine's, for every game and every body, the player's included; a breed only sets its numbers and its clips. It builds on what is planned already: the AI moved into the engine (the roadmap's A1), Detour's crowd (36.4, D3) and the navigation mesh that changes (36.5, D8). It leaves out what they do.*

## Where things are

How a zombie moves today (`Combat.cpp`):

- **Corner to corner.** `FindPath` gives the corners of the way (ADR-0069). The zombie heads for the first; within 0.4 m it drops it and heads for the next. The way is asked again every 0.5 s.
- **Turn, then walk.** It turns in place, at its breed's turning speed, until it faces within 45° of the corner; only then does it walk, straight, at one speed. So it stops at each corner and turns on the spot, starts and stops at once, and cuts each corner as close to the wall as its radius lets it.
- **The clip plays in place.** The capsule moves the body; the walk clip is played faster or slower to match the speed (`walkClipSpeed`), and the clip's own root motion is thrown away (`SetRootMotion`, then taken and dropped).
- **Stairs:** the capsule climbs steps up to 0.45 m (`agentClimb`, Jolt's stair walking), but the feet do not follow the treads: they sink into a step or float over one.
- **Her feet on steps** exist (ADR-0142), in `apps/manor/src/ThirdPerson.cpp` only: each foot's ground found under where the clip puts it, set there by two-bone IK, and the body lowered to reach the lower one. About thirty lines, for her alone, in the third person.
- **Things in the way:** furniture whose body has no mass is a static box, cut out of the navigation mesh at the walker's radius (0.35 m) (ADR-0083). A loose object (a chair that can fall, a bucket, a crate) is not in the mesh: a zombie walks into it until its stuck timer (`kStuckTime`) sends it elsewhere.
- **Navigation** links Recast and Detour, and Detour's crowd since D3 (ADR-0210).

## What "natural" means here

- **A path is a curve.** A person does not walk to a corner and turn; they round it, and they slow down before a sharp turn, a doorway, or where they mean to stop.
- **The feet carry the body.** The feet never slide: the body goes as far as the stride takes it. Starting, stopping and turning are movements of their own.
- **Each foot is on the ground under it,** on a stair's tread, on a slope, on a rug's edge.
- **Things in the way are walked round, or pushed.** A chair is stepped round, or knocked aside; a person passes between two chairs where there is room for their legs.

## Plan

Four steps, each one branch, one pull request and one ADR, stacked.

### 39.1 Paths walked as curves

*Done (ADR-0212). Doorways are found by the room there is, without a tag.*

In `engine/navigation` and the AI in `engine/scene`, on D3's crowd:

- **Detour's path corridor** (`dtPathCorridor`, part of the crowd) keeps the way valid as the body moves and shortens it when a shorter one opens, in place of asking `FindPath` again every 0.5 s.
- **Steering ahead:** the body steers toward a point on the way a little ahead of it (pure pursuit), farther the faster it goes, and turns while it walks. Its turning circle grows with its speed, so a fast body rounds a corner wide and a slow one tight.
- **Speed by what is ahead:** it slows before a sharp turn, a doorway and the end of its way, by the curve and the room it has, and arrives without a jolt.
- **Doorways and corridors:** it goes through a doorway near its middle, and keeps off the walls of a corridor. A doorway is known by its door, which already holds the box it blocks on the mesh (`navBox`); an open doorway with no door by a `doorway` tag in the level.
- **Turning on the spot** is kept for a turn of more than about 120° from standing; 39.2 gives it a clip.
- **Tests:** a body on a way with a right angle never stops; its speed falls before the corner and rises after it; it passes a doorway within a quarter of its width from the middle; it ends within 0.1 m of its goal without overshooting.

**Size:** medium. About 600 lines. **Risk:** pure pursuit that cuts a corner into a wall; the point ahead is kept on the corridor, never past a corner it cannot see round.

### 39.2 Feet that carry the body

*Done (ADR-0214). The feet are placed to fit the body, not the body moved by the clip; starts, stops and turns are stepped, without clips.*

In `engine/scene` (animation), for any body:

- **Root motion moves the body.** The walk's own root motion gives how far and which way the body goes each frame; the steering of 39.1 bends it gently toward the way (motion warping, a few degrees and a few centimetres a second), so the feet do not slide.
- **The stride follows the speed asked:** where the breed or the steering asks for another speed than the clip's, the stride is lengthened or shortened (stride warping: the feet placed farther or nearer, the pelvis following), rather than the clip played faster, which makes a fast shuffle.
- **Starts, stops and turns:** clips for starting off, stopping, and turning 90° and 180° on the spot, chosen by the angle and the speed, and blended into the walk. Their root motion is warped to land where the way goes.
- **The body leans into a curve,** a little, by its speed and its turning; the head turns toward what it heard or saw (the look-at, ADR-0142), before the body follows.
- **Breeds set the numbers:** their speeds, turning circle, lean, and clips. **The manor's dead come first** (answer 2): they are on her rig, with clips that carry root motion. The factory's hazmat zombie, whose clips are made in place, keeps today's walk until a later step gives it the same.
- **Clips:** CC0, as the owner's rule for clips is (ADR-0143, and answer 17 of the roadmap). Quaternius' libraries come with root motion; which starts, stops and turns they hold is checked before the step starts. What is missing is made by blending the walk (a start is the walk faded in from a standing pose, its first steps shortened).
- **Tests:** a body that walks a set way leaves footprints (each foot's place while it is down) that do not move while the foot is down, within 2 cm; a start and a stop land within 0.1 m of where they were asked.

**Size:** medium to large. About 900 lines and the clips. **Risk:** too few CC0 clips for starts and turns; blending the walk covers them, less well.

### 39.3 Stairs and slopes

*Done (ADR-0215). Stairs are known by how steep the way is, and not by an area; there are no clips of their own, and no hand on the rail.*

In `engine/scene` (animation) and `engine/navigation`, for any body, hers included:

- **Feet on the ground, in the engine:** ADR-0142's feet on steps moves out of `apps/manor` into the engine, as a part any animated body can have: each foot set on the ground under where the clip puts it, turned to the ground's slope, and the pelvis lowered to reach the lower one. Her third-person body uses it as now; the dead use it too; her body of 31.10 (B3) will.
- **Stairs as an area of the navigation mesh:** Recast marks a stair's polygons (by the steps' run and rise, or by a `stairs` tag in the level). On them a body walks slower, plays stair clips (up and down), and its stride is matched to the treads' depth, so that each foot lands on a tread and not on a nose.
- **Going down** leans back a little and looks down; **going up** leans forward, the hands near the rail where there is one, by IK, when the clip leaves a hand free.
- **Slopes and uneven floors** (a rug's edge, a threshold, a broken board) are the same feet, with no area of their own.
- **Tests:** on the manor's stairs, each foot's place while it is down is on a tread, never more than 2 cm above or inside it; the pelvis never jumps by more than a step's rise in a frame.

**Size:** medium. About 500 lines. **Risk:** stairs whose treads differ; the stride is matched to each tread found ahead, not to one depth.

### 39.4 Things in the way

**Done (ADR-0225),** without the stumble; the footprint turned out to be five plants' boxes.

In `engine/scene` (the AI) and `engine/physics`, beside D8:

- **What is small is pushed:** a loose object lighter than the breed's strength (a chair, a bucket, a box) is pushed aside as the body walks through it, by the character's push on what it touches (Jolt's virtual character pushes dynamic bodies with a strength it is given), with a stumble clip on the body when it is heavy. It is silent (answer 1): a chair knocked over by the dead makes no noise for her or for the other dead, and is only seen.
- **What is heavy is walked round:** loose objects heavier than the breed's strength become obstacles for the crowd's local avoidance (Detour's obstacle avoidance), each a circle round its footprint, while they stand still. What stays in one place a while is given to D8's tile cache instead, and cut out of the mesh.
- **Furniture by what stands on the floor:** a static piece of furniture is cut out of the navigation mesh by its footprint at the height of the feet (a chair's or a table's legs, a cabinet's base) and not by its whole box, where the level marks it (`footprint` on the body, or the model's parts below 0.3 m found at import). A body then passes between two chairs where a person could, and under nothing.
- **A body that is stuck** (pressed against something for more than a second) steps back and asks the crowd for another way, before the stuck timer's old answer.
- **Tests:** a body walks through a row of light chairs and every chair is pushed; it walks round a heavy crate with no contact; it passes between two chairs 0.8 m apart.

**Size:** medium. About 500 lines. **Risk:** pushed chairs that pile up in a doorway; a body that cannot push one way asks for another.

## Not now

- **Motion matching:** choosing, each frame, the frame of a large capture library that best fits the way ahead, as several recent games do. It gives the most natural walking, and needs hours of capture; the large public sets forbid use in a game sold or shared (Ubisoft's LAFAN1 is CC BY-NC-ND). Steps 39.1 to 39.3 with CC0 clips come first; motion matching if a capture library under fit terms is found.
- **Learned locomotion** (a network trained to walk the body): research, with the same need for data.
- **Climbing over a low obstacle** (a fallen bookcase, a bed) by the dead: a link of 36.5 with a clip, when a level needs one.

## Order

39.1 after D3 (it uses the crowd's corridor). 39.2 and 39.3 after A1 (the AI in the engine), and before the owner's playthrough after D6, where the dead are watched most closely. 39.4 after 39.1, with D8.

If only two steps are done: 39.1 and 39.3.

## Sizes

4 steps. About 2,500 lines of C++; clips.

## Risks

- **Clips** (39.2): starts, stops and turns may be thin in CC0 libraries; blending covers them.
- **Cost:** root motion, warping and foot IK per body cost CPU on many bodies; measured with 33.1's tables (A2), and bodies far away keep today's simple walk (a level of detail for walking).
- **Determinism** (36.9): everything runs on the fixed step, with no random numbers, so recorded runs stay the same.

## Questions for the owner

1. **A chair knocked over by the dead:** a noise she hears (it tells her where they are), or silent?
2. **Which dead first:** the manor's people (on her rig, with root-motion clips), the factory's hazmat zombie (clips made in place), or both at once?

## The owner's answers (2026-12-22)

1. **A chair knocked over by the dead:** silent. It is seen, not heard.
2. **Which dead first:** the manor's. The factory's hazmat zombie keeps today's walk for now.

## Sources

- Recast and Detour (path corridor, crowd, obstacle avoidance, area types): https://github.com/recastnavigation/recastnavigation
- Craig Reynolds, *Steering Behaviors For Autonomous Characters* (path following ahead): https://www.red3d.com/cwr/steer/
- Ubisoft La Forge, LAFAN1 (motion capture for motion matching, CC BY-NC-ND): https://github.com/ubisoft/ubisoft-laforge-animation-dataset
- Quaternius, Universal Animation Library (CC0, with root motion): https://quaternius.com/packs/universalanimationlibrary.html
