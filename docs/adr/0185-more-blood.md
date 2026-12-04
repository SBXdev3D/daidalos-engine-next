# ADR-0185: More blood: stains where drops land, wounds that bleed, a pool under the dead

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0053 (effect files: `hitDecal`), ADR-0060 (decals that come and go: along a way, spreading), ADR-0147 (what a hit on a body shows)

## Context

The project's owner, after playing the manor (4 December 2026): "More blood coming out of the enemies", and "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What there was:

- **A puff.** A hit on flesh raised twenty particles of mist, gone in half a second. A wound was drawn on the body (ADR-0147), and a splash on what was within 2.5 m behind it (ADR-0060).
- **Nothing fell.** No drop left the body, nothing stayed on the floor, and a body lay on a clean floor.
- **Hits nobody read.** Since ADR-0053 an effect can report where its particles land (`Renderer::ParticleHits`), "for decals and sounds". Nothing used it.

## Decision

### In the engine

**Effects leave marks.** An effect file may give a `hitDecal`: the mark its particles leave where they land.

```json
"collision": "die",
"hitDecal": {"texture": "../Decals/blood_drop.png", "size": [0.1, 0.3], "roughness": 0.85,
             "lifetime": 150, "fade": 20, "spacing": 0.2, "chance": 0.3, "most": 24}
```

- `texture` is relative to the file, as the effect's own. `size` is a number, or the two it is picked between.
- `chance` is the share of the impacts that leave a mark.
- `spacing`: no mark within so many meters of another of the same image. Drops that land together leave one stain.
- `most`: one more of that image takes the oldest away. Two effects with one image share the count.
- An effect with a `hitDecal` reports its hits without asking, and needs a `collision`: the file is refused without one.

`AssetLibrary` reads the image with the effect and keeps the mark by effect (`HitDecalOf`); a file changed while the game runs changes its mark too. `Scene::LeaveMarks` takes the frame's hits and spawns the decals; the application hands it `Renderer::ParticleHits` before the scene is extracted. It is any game's: oil under a machine, rain on dust, the scorch of a spark.

**Decals that lie along a way.** `Scene::DecalSpawn::along` puts the image's X along a direction, as nearly as the surface lets it, in place of the random angle: for what a shot throws on a floor, which goes on from where it lands.

**Decals that spread.** `DecalSpawn::grow` and `from`: the decal reaches its size over so many seconds from a share of it, fast at first and slower as it ends. It is applied as the scene is extracted, so the decal is spawned once.

The three rules are pure functions (`scene/Decals.hpp`: `DecalFrame`, `DecalGrowth`, `ClearOfMarks`), tested.

### In the shared rules

In `apps/sandbox/src/Combat.cpp`, which the factory and the manor both play by, with effects and images in `assets/Factory`.

- **A hit on flesh** raises 36 particles of mist, finer and darker than before, and throws 8 drops back out of the wound (`blood_drops.effect.json`). The shot throws 12 more out of the body's far side, along its way, unless a wall is within 0.3 m of it. Drops fly, fall, and three in ten leave a stain where they land.
- **Behind the body**, the splash is as before where the shot meets a surface square. Where it meets it at a slant, it is a spray (`blood_spray.png`) laid along the shot and starting where it lands. On a floor it is wet; on a wall it is dull.
- **A wound bleeds** for 6 seconds after the last one: two drops every 0.4 s (`blood_drip.effect.json`) from the place of the wound in the bone it struck, wherever the body goes. Their stains are a trail.
- **A body that fell lies in a pool**: 2.5 s after its death, on the floor under its last wound (`FloorUnder`: not on the body, whose parts a ray down meets first while it falls), 1.15 m across for a creature 1.6 m tall, spreading over 12 s from an eighth of that. It stays seven minutes.
- **A part that comes off** (ADR-0147) spurts 60 particles and throws 18 drops.

The images are made by `make_decals.py`, in the content scripts' repository, as the splash was.

### The budget

The scene keeps 96 decals that come and go, and the renderer draws the 64 nearest of all decals (ADR-0060). Neither changes. The drops' stains are 24 at most, a body has one pool, and a shot leaves one splash at most.

## Consequences

- A fight leaves its trace for some minutes: stains on the floor and the walls, a trail where a wounded one walked, a pool where it fell.
- Stains come where particles collide: on what casts a shadow, and on glass (ADR-0053). Not on characters, not on what the player holds.
- A stain comes two or three frames after its drop lands: the hits are read back when their frame's slot comes round again. It is not seen.
- A smooth dark stain on a wall that faces the player turned white under the flashlight, which is held at the eye: the highlight of the lamp was brighter than the stain's own red. Stains on walls and the drops' stains are dull (roughness 0.85 and 0.9). The mist was pink in that light because its colour was light; it is darker.
- At arm's length the flashlight still burns out what it lights, a pool of blood with it, which then reads salmon. That is the exposure under the flashlight, not the blood, and it is left as it is.
- In a room dense in the level's own decals (the manor's have up to 76 within 8 m of one another), the 64 nearest are drawn: fresh blood near the player can take the place of a far stain of the level. Drawing more needs wider masks in the material grid (ADR-0094).
- What bleeds is not saved: a game loaded has its bodies, without their pools.
- The editor's effect panel does not edit a `hitDecal`. It keeps the key as it is (ADR-0114), and the editor's list of what a file refers to knows its image.

## Checked

By films of the manor's east corridor, played by input scripts, with the flashlight and by the candles alone: the mist, the drops in flight, their stains on the carpet and on the wall at the corridor's end, the pool spreading under the head of the body.

Unit tests: the `hitDecal` of an effect file and its errors, a decal's frame with and without a way, its growth, the spacing of marks.

## Alternatives considered

- **Decals spawned by the game where it guesses drops land**, with rays on the CPU. The particles already find where they land, on the GPU, against the same world that is drawn.
- **Stains as particles that stick** (`"collision": "stick"`). They face the camera or lie flat as quads, do not follow the surface's shape, and live as long as particles do.
- **More mist alone.** It was the cheapest and the least seen: it is gone in half a second.
- **Raising the 64 decals drawn.** Each cell of the material grid names its decals in 64 bits; twice as many is another word per cell and per draw. Not needed for this.
- **Blood that soaks the body's clothes.** The wounds are decals on bones (ADR-0147) and stay as they are.
