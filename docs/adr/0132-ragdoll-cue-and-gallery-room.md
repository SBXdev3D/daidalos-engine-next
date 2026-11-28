# ADR-0132: The ragdoll cue and the gallery's Ragdolls room

- **Status:** Accepted
- **Date:** 2026-11-29
- **Amends:** ADR-0071 (a `ragdoll` cue), ADR-0127 (a held body's mass), ADR-0128 (an eleventh room)

## Context

Step 22.3 of Phase 22 (`docs/proposals/ragdoll.md`). The owner chose corpses only from zombies that die in play, not as level set dressing. This step was left with the editor and the physics gallery's room of falling bodies.

## Decision

- **A `ragdoll` cue:** `{"ragdoll": {"entity": "Zombie", "velocity": [0, 0, 2]}}`.
  - The model that the named entity places falls as a ragdoll from where it stands, moving at the velocity, with the `.ragdoll.json` beside its glTF.
  - It is played by the scene, so it works in the editor's Simulate as in the game.
  - A name that places no model, or a model without a ragdoll, is a warning.
- **The sandbox treats a zombie whose model became a ragdoll as dead:** its character goes and it thinks no more. A cue can then fell a zombie that no shot killed.
- **Editor:**
  - **The sequence panel** offers the cue: the model by name, and the velocity.
  - **The map check** checks its name as it checks the other cues'.
  - **Outlines:** the viewport's body outlines (ADR-0125) already show every dynamic body, so a ragdoll's parts show as it falls while Simulate runs.
- **The Ragdolls room**, the gallery's eleventh, comes before the finale in the tour (18 s, `make_physics_gallery.py`):
  - **2 s:** a zombie at the edge of a 2.4 m ledge, shot in the back with the rifle, flies off it.
  - **7 s:** a zombie by the south wall, felled by a `ragdoll` cue as a blast beside it throws it across the floor. The blast strength is 60: a blast pushes each part, so 90 threw the body five meters into the stairs.
  - **13 s:** a zombie at the top of a flight of stairs, felled with a push forward, slides head first down the steps.

  The zombies are the game's, standing in their `wait` clip until their cue. The gallery's rooms are closed off from each other, and the player starts in the first, so they never see the player.
- **A held body keeps its mass.** `PhysicsWorld::BodyMass` asked Jolt for a dynamic body's inverse mass, and a held body is kinematic until released (ADR-0127). Jolt asserts on that in Debug builds: the physics gallery crashed in Debug on its first step, and `LevelInstanceTest.SequencesPushReleaseBreakAndDrive` aborted on main since ADR-0127. It now reads the stored mass unchecked. Release builds have no Jolt assertions, which is why the gallery's recordings never showed it.

## Consequences

- A `ragdoll` cue on a zombie the player hasn't killed doesn't count as a kill.
- The rooms' entity ids after the Ragdolls room moved, because ids follow the order the rooms are made in. The finale room's ids changed, but not what it does.
- Tested:
  - **Sequences:** `ragdoll` cues parse and write back; one without an entity is an error.
  - **Physics:** a held body keeps its mass.
  - **The Ragdolls room,** filmed at 30 fps in Debug: the three falls as described.
  - **The full suite** passes, the formerly aborting test included.
