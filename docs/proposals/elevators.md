# Proposal: elevators and floors that move, Phase 37

*2026-12-19. Draft for the owner, who asked whether elevators are an engine feature or a game feature. Both: what moves and carries is the engine's, what an elevator is to the player is `apps/game`'s, and where one stands is a level's. Read from the code (`physics::PhysicsWorld`, `scene::KinematicBody`, `scene::Sequence`, the doors in `apps/sandbox/src/Factory.cpp`, `audio::SteamAudio`'s movable meshes, `renderer::VisibleCells`) and the ADRs. Nothing here is measured; sizes are guesses from reading the code.*

*It follows the owner's rule of 4 December 2026 (ADR-0185): every step lands in the engine or `apps/game`, and a game only places it. It leaves out what is planned already: off-mesh links and a navigation mesh that changes (`engine-systems.md`, 36.5, the roadmap's D8), which the dead's rides are built on; the doors moved to `apps/game` (the roadmap's A1), which the elevator's doors are.*

## Where things are

The parts exist, but nothing joins them into a floor that carries:

- **Kinematic boxes** (`PhysicsWorld::AddKinematicBox`, `MoveKinematic`) move doors and push characters out of their way. A `scene::KinematicBody` must be at the root of the hierarchy or under parents that do not move (`Components.hpp`), so a car cannot carry doors or a gate of its own.
- **Characters do not ride.** `MoveCharacter` asks Jolt for the ground's velocity (`UpdateGroundVelocity`) and then sets the walking velocity in its place, so nothing adds the ground's movement. A rising floor most likely lifts her in jerks, by pushing her out of it, and a falling one drops away under her feet. Not tried in a running game; 37.1's first test shows it.
- **The `move` cue** of sequences (ADR-0071) slides an entity to a position over seconds: one way, no stops, no riders, nothing checked in its way.
- **Doors** slide and rise as well as swing, check that nothing is in the way before they close (`message.door_blocked`), are saved, and block the navigation mesh while shut (`NavMesh::SetBlocked`). They are still in `sandbox_game`; A1 moves them to `apps/game`.
- **Sound** already takes geometry that moves: a door is a movable acoustic mesh (`MoveAcousticMesh`, ADR-0065), and a voice can follow an entity.
- **The picture** already takes things that move: moving draws get motion vectors and their place in the ray-tracing structure each frame, and visibility tests each draw's bounding sphere against the cells seen (ADR-0089), so a car in a shaft is drawn when its shaft is.
- **Navigation** has no way between floors but stairs. Off-mesh links come with 36.5.
- **The factory's lift room** has the lift's material (`lift_d.png`) in the level's geometry, but the lift is part of the static mesh, not an entity of its own.

## Plan

Four steps, each one branch, one pull request and one ADR, stacked.

### 37.1 Floors that carry

*Done (ADR-0217).*

In `engine/physics`, for every game, whatever moves under a body:

- **Characters ride:** standing on a kinematic body, a character moves with the ground's velocity (Jolt's ground velocity, from the body's linear and angular velocity at the point she stands on), plus her own walking. On every character, so the player and the dead alike.
- **Her own speed** stays her own: `CharacterVelocity` gives the speed relative to the ground, so footsteps, the noise she makes (ADR-0070), her animation and the fear of 31.7 do not take a ride for a run.
- **The fixed step's order** is written and tested: the kinematic targets are set, the characters are moved with their ground's velocity for that step, then Jolt steps. No gap and no sinking over a ride of 10 m, up and down.
- **Loose things and ragdolls** already ride through their contacts; tests check that a crate, a bottle and a ragdoll stay on a car that rises and falls at 1.5 m/s with the mover's easing (37.2).
- **Off it:** stepping off a moving car onto a landing, and jumping inside one, keep the car's velocity as Jolt does, then lose it on the ground.

**Size:** small. About 250 lines, mostly tests. **Risk:** small hitches where the step's order is wrong; the tests ride for seconds and check every step.

### 37.2 Movers

*Done (ADR-0218).*

In `engine/scene`, a component for anything that moves between places and carries what is on it:

- **A `mover` in the level:** its stops (positions, with a rotation for each if it turns), its speed, its acceleration, and how long it waits at a stop. It moves in a straight line from stop to stop, eased so that nothing lifts off (at most 1 m/s² by default).
- **What it carries:** its children move with it, kinematic children included: a car's own doors, its gate, its lights, its sound sources, its model. `KinematicBody`'s rule (at the root, or under parents that do not move) goes.
- **What is in its way:** before each step it sweeps its kinematic shapes along that step's movement. A body in the way that is not standing on it (a character under the car, a crate on a landing's edge) stops it; it waits, then goes back to the stop it left, and says why, as a door that cannot close does.
- **What it says:** leaving a stop, arriving at one, stopped by something, as events the game takes (`Scene::TakeEvents`, ADR-0071).
- **A cue:** `{"ride": {"entity": "lift", "stop": 2}}` sends a mover to a stop, and `{"ride": {"entity": "lift", "halt": true}}` stops it where it is, so a sequence can take a lift between floors and leave it there in the dark (the house's events, ADR-0195).
- **Saved:** the stop it stands at, or the stop it was going to. A game saved during a ride loads with the mover at that stop and its riders on it.
- **The editor** shows each stop as an outline of the mover, and a slider moves it between them to try a ride without playing. The inspector edits the stops; once 34.1 (H1) exists, the component is one of its types.
- **Sound:** a mover with a movable acoustic mesh moves it with itself, as a door does. The baked pathing (ADR-0066) stays as it was baked; a car is small next to its shaft.

**Size:** medium. About 900 lines. **Risk:** riders and children moved in the wrong order; one test level with a car, its doors, a crate and the player covers it.

### 37.3 Elevators

*Done (ADR-0219).*

In `apps/game`, for every game, after A1 has moved the doors there:

- **A car:** a mover with doors on it (37.2), the shaft's doors at each landing (the doors of A1 that slide), and the rule that both open only where the car stands level with a landing. A car with no doors (a platform, a cage with a gate) is the same with fewer parts.
- **Buttons:** a call button at each landing and a panel in the car, used with the action button (ADR-0180) and its hand mark (ADR-0193). A call is remembered; calls are served in the order the car passes them, as lifts do. A button can need power (32.2's fuses) or a key (the doors' locks).
- **Its sounds:** the motor's loop on the car, louder with speed, the chime, the doors. Recorded or found under CC0, as ADR-0189.
- **The player inside:** the camera rides with her (37.1); the doors close behind her only when nothing is in them, as doors already check.
- **The map** (ADR-0151) shows a lift as a mark on each floor it serves.
- **Saved:** where the car is, the calls waiting, and whether it has power.
- **The factory's lift** (answers 1 and 3): the lift room's open platform, today part of the level's static mesh (its `lift_d.png` faces), is cut out into an entity of its own: a mover with no doors, its landings, and their call buttons. It is the first lift a player uses.
- **A test level,** with a car with doors between three floors, a crate, the player and a scripted run, as the effects and physics galleries are: the kinds the factory does not have (answer 3).
- **The dead do not ride** (answer 2): a lift is a way to leave them. Their search goes on from the landing she left, and they reach another floor only by its stairs.

**Size:** medium. About 1,000 lines, sounds, a car model and panel models. **Risk:** a player trapped in a car that something stopped; the car always goes back to its last stop and opens.

### 37.4 The dead ride

*Put aside by the owner's answer 2: the dead do not ride. Kept for a later game that wants them to.*

In `engine/scene` (the AI, once A1 has moved it) and `engine/navigation`, on 36.5's off-mesh links:

- **A link of kind `lift`** between each pair of the lift's landings, placed with the lift and costed by the ride's time and an expected wait.
- **Using it:** a body whose path takes a lift goes to the landing, calls the car, waits, walks in when the doors open at its floor, rides as a character on the car (37.1), and walks out at the far end, where its path goes on. Detour's crowd (36.4) lets it go while it rides and takes it back on the landing.
- **What can go wrong:** the car does not come (no power, stopped), so the body takes another way or gives up after a while; the car is full; she is in the car. Each ends in the body choosing again, never in waiting forever.
- **The house's servants** (ADR-0196) use a lift to come from where she does not look, if the level gives them one.

**Size:** small to medium. About 500 lines. **Risk:** bodies that wait at a landing forever; the bot of 36.9's second half (C2) reports a body that has not moved for a minute.

## Not now

- **Moving along a path** (a curve through points rather than straight lines between stops): a train, a cable car. The mover's stops cover lifts, drawbridges, sliding walls and platforms.
- **Turntables:** a floor that turns turns her with it only by Jolt's ground velocity; turning her view with it waits for a level that has one.
- **Escalators and moving walkways:** a static box's conveyor already carries what is on it (ADR-0127); a level can build one.
- **A dumbwaiter that carries things between floors** for the player to send and fetch: a mover with no doors and a small car, made by 37.2 and 37.3 if a game asks.

## Order

After the roadmap's A1 (37.3 needs the doors in `apps/game`). 37.1 can be done at once: it is small, and any floor that moves needs it. Then 37.2 and 37.3, which makes the factory's lift work. 37.4 is put aside (answer 2).

If only one step is done: 37.1.

## Sizes

3 steps, with 37.4 put aside. About 2,150 lines of C++; the factory's platform cut out, a car, its panels, a few sounds and a test level.

## Risks

- **A trap:** a lift that strands her, or a lift the dead use to reach her anywhere. Each lift is placed by the level, with stairs nearby; the dead do not ride (answer 2).
- **Saves during a ride,** where riders and the car must agree: the car is put at its next stop and its riders with it.
- **Determinism** (36.9): the mover runs on the fixed step, with no random number, so recorded runs stay the same.

## Questions for the owner

1. **Where is the first lift:** the factory's lift room (its car cut out of the static mesh), the manor (a service lift between the kitchen, the cellar and the floors above), or a test level only until a game asks?
2. **Do the dead ride** (37.4), or only the player and the house's servants?
3. **Which kinds:** a car with doors, a cage with a gate, an open platform?

## The owner's answers (2026-12-21)

1. **The first lift:** the factory's lift room. 37.3 cuts its platform out of the static mesh and makes it work.
2. **The dead ride:** no. 37.4 is put aside; a lift is a way to leave them.
3. **Kinds:** any. The factory's is an open platform; the test level has a car with doors.

## Sources

- Jolt Physics, `CharacterVirtual` (ground velocity, moving platforms in its samples): https://jrouwe.github.io/JoltPhysics/class_character_virtual.html
- Recast and Detour (off-mesh connections, the crowd's off-mesh state): https://github.com/recastnavigation/recastnavigation
- Steam Audio, programmer's guide (instanced meshes that move): https://valvesoftware.github.io/steam-audio/doc/capi/guide.html
