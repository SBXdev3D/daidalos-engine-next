# ADR-0186: Cloth that hangs, moves in the wind and gives way

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0037 (motion vectors: joints given as matrices), ADR-0053 (the wind, read on the CPU too), ADR-0115 (a level entity's geometry of its own: `cloth` beside `block`), ADR-0168 (skinned meshes whose joints are no entities)

## Context

The project's owner, after playing the manor (4 December 2026): "Can you make curtains that have physics and move with the wind ?", and "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What there was:

- **Drapes baked into the rooms.** The kit modelled each draped window's curtains into the room's shell (ADR-0172): folds of velvet as still as the walls.
- **Wind for particles alone.** The level's wind (`Atmosphere::wind`) and boxes of wind (`scene::WindVolume`), with gusts, moved particles on the GPU (ADR-0053). Nothing on the CPU read them.
- **Jolt's soft bodies.** Jolt (ADR-0018) can make a sheet of cloth as a soft body, in its world of bodies, against everything in it.

## Decision

### In the engine

**A cloth of its own, in `physics`.** `physics::Cloth` is a sheet of points hung by its top edge (`ClothDesc`: its size, points across and down, how gathered it is and in how many folds, its weight in kg/m², how limp it is). It knows no renderer and no world of bodies. Position-based, in four substeps a frame:

- The points fall, and the air pushes on each point's face as the square of the air's speed across it, over the cloth's weight, and drags it along. A light cloth is moved further than a heavy one.
- Links hold the points apart, solved kind by kind: to the next point but one (bending, which gives by how limp the cloth is), across each square (shear, the two diagonals together, so a square is not turned), then to the next across and the next down, which do not give. Then a tether: no point is further from its column's top than the cloth between them is long, so it never hangs like rubber.
- It stays out of capsules (who walks into it) and on its side of planes (the wall behind it, the floor under it), and what touches loses a fifth of its speed.
- A gathered cloth hangs its top edge in folds as deep as take its whole width over the rail, found by halving.
- A long frame is stepped as one of 1/30 s. A rail moved more than a meter at once hangs the cloth again there, at rest.

**A level's cloth.** A level entity may have a `cloth` (`scene::LevelCloth`):

```json
"cloth": {"size": [1.6, 3.0], "gather": 0.5, "folds": 4, "weight": 0.36, "limp": 0.55,
          "color": [0.26, 0.04, 0.05], "material": "Kit/Materials/velvet", "tile": 0.28, "sheen": 0.35}
```

Its top edge lies along the entity's X with its middle at the entity, it hangs down -Y, and its face looks along +Z; the entity's scale does not size it. `material` is a set of textures under the level's directory, as a block's (ADR-0159), which `color` tints. Only `size` is needed; values out of range are errors that name them.

**Drawn as a skin.** `LevelInstance` makes the cloth's model (`MakeClothModel`): the cloth laid flat, one vertex and one joint for each point, double-sided, with sheen. Cloths of one size and look share it (`ClothKey`). The entity gets a `SkinnedMeshRenderer` without joint entities, a `JointMatrices` component and a `HungCloth`. `ExtractScene` reads the joints of such a renderer from `JointMatrices`, now and where they were in the last view, for motion vectors. The cloth is skinned, shadowed and traced as any skinned mesh. A joint matrix takes the flat vertex to its point and turns it as the cloth is there, so its normal and its texture follow.

**Stepped by the scene.** `Scene::Extract` calls `scene::StepCloths` after the transforms are known, with the frame's time (none while paused) and the camera or the cinematic's eye:

- **The wind.** `AirOf` and `AirVelocity` give the air at each point as the particles have it, gusts and all (ADR-0053), and `WithEddies` adds the eddies no wind is without: an even wind swings a cloth like a board, eddies ripple it.
- **Who walks into it.** `PhysicsWorld::Characters()` gives each character's feet, height now and radius: a capsule for the cloth.
- **The level around it.** Once, rays that meet the level alone (`PhysicsWorld::CastRayAtLevel`, which passes through bodies and characters) find the wall behind it, what is in front, and the floor under it.
- **Those near, a few.** Cloths within 18 m of the eye, or 5 m behind it, are stepped, nearest first, 3200 points a frame at most (some six curtains); those left out go first in the next frame and are moved by the time of both.
- **Left to hang.** A cloth that has hung still for a second in still air, with nobody near and its rail where it was, is not stepped until something changes: most of a house's curtains, most of the time.

**In the editor.** Create > Cloth, a Cloth section in the inspector (size, gather, folds, weight, limp, color, material, tile, sheen), and "C" in the entity list.

### In the manor

`dress_cloth.py`, in the content scripts' repository, hangs two curtains of the kit's velvet at each window the plan drapes (22 curtains), on a pole the kit now models in place of the baked drapes (`kit2/pieces.drape_pole`), and a box of wind through the old sashes at each window (11 draughts): 0.75 m/s into the room, gusting to twice that and falling to nothing. The six rooms with drapes were built again. The test room has four cloths and two draughts.

### The cost

Measured on the CPU, Release, on the development machine (`StepCloths.ARoomOfCurtainsInADraughtIsMovedWithinTheFramesPoints` prints it):

- A curtain of the manor's (1.6 by 3 m, 25 by 20 points) costs 0.195 ms a frame in the solver alone: four substeps over some 2,800 links.
- Eight of them in gusting draughts, six moved a frame (3000 points): 1.55 ms a frame on the main thread, 1.17 ms of it the solver and the rest the air, the eddies and the joints.
- A room whose curtains hang in still air costs next to nothing once they sleep. The manor's draped rooms all have a draught, so their curtains never sleep while the player is within 18 m.
- The GPU skins some 500 vertices a curtain and refits their ray structures as for any skinned mesh (ADR-0156).

That is more than was hoped for. The budget of 3200 points is the lever: halved, cloths take turns at 30 frames a second.

## Consequences

- Curtains sway in a draught, ripple, settle when it falls, and part around who walks through them, the player and the dead alike.
- A cloth does not meet itself. Light net cloth in a draught of 1.6 m/s crumpled through itself, so the manor's draughts are 0.75 m/s and its curtains velvet.
- A cloth meets characters, the planes found around it and nothing else: not furniture, loose objects or ragdolls, and shots pass through it without moving it.
- A cloth takes no age from its material (ADR-0172): stains laid in the world would stay in the air as it moved.
- A cloth is not saved: a game loaded hangs it anew, and it settles in the first frame.
- Cloths farther than 18 m hang as they were last moved, which in a wind is mid-sway; that far, it is not seen.

## Checked

By films of the manor's entrance hall and of the test room, with the draughts and with the player walking through the curtains.

Unit tests: the cloth hangs flat and in folds, is pushed by the air and the lighter further, comes to rest, stays out of a capsule and behind a plane, follows its rail and is hung again when it jumps, survives a gale and long frames; a level's cloth's points and model, the wind's gusts and boxes and eddies, a cloth hung and given its joints, moved by a box of wind and the level's wind, left to hang in still air until a character walks into it, only those near the eye moved and those left out taking turns, kept over the floor and before the wall, not sized by its entity's scale; the level file's `cloth` and its errors, `Relocate` moving a cloth's and a block's material; joints given as matrices in `ExtractScene`; `CastRayAtLevel` and `Characters`.

## Alternatives considered

- **Jolt's soft bodies.** They would collide with every body of the level each step, and the curtains need what the engine would have written around them anyway: the wind as the particles have it, eddies, a budget by distance and sleep. A solver of its own is some three hundred lines that know no world, tested alone, and it meets the level as a few planes found once.
- **Cloth on the GPU.** It would take the 1.5 ms off the main thread, but the characters and the level are on the CPU, and the joints would have to reach the skinning pass without a round trip. Worth it for a field of flags; for a house's curtains, a smaller budget or a worker thread comes first.
- **Vertex animation in the shader** (a sway by noise). Cheap, but it does not part around who walks through it, rest when the air is still, or hang in folds that are the cloth's own.
- **Self-collision.** Doubles the cost for what the manor's heavy velvet in a light draught does not show.
- **A joint entity for each point.** Hundreds of entities a curtain, each with a transform the scene would propagate for nothing: the cloth gives its matrices instead.
