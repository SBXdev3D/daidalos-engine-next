# ADR-0156: Culling for rays and skinned meshes, and loading

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 27.2 (`docs/proposals/manor.md`). It listed three things and asked for the numbers first, measured in the grey box with the slice's expected draw count, so that the step only does what they ask for:
- skinned meshes in rooms that can't be seen, far from the player, not skinned every frame;
- objects far from every visible room taken out of the TLAS;
- GPU objects created off the main thread, and the house loaded per wing, if one load is too long.

**Measured** in the grey-box house (`Manor.level.json`: 30 rooms, every person, zombie and dog of the plan placed), on High at 1080p on an RTX 3090, with `renderer.pass_times` (start of 27.2, main + #164):

| | the hall | the court |
|---|---|---|
| Acceleration structures | 1.21 ms | 1.03 ms |
| of which skinned structures (refits) | 0.95 ms | 0.79 ms |
| of which the scene's structure (TLAS) | 0.25 ms | 0.24 ms |
| Skinning | 0.25 ms | 0.22 ms |
| Whole frame | 8.27 ms | 4.54 ms |

- **Loading:** from the launch to the last model loaded took about 3.2 s in Release.
- **A first reading was wrong:** a second copy of the game, left running, made every pass look twice as slow (2.2 ms of refits). The numbers above were taken alone.

## Decision

- **Skinned draws out of sight refit their ray-tracing structure in turns.**
  - **Every frame:** a skinned draw the camera may see (within the view and the visibility cells seen), or within 10 m of the camera.
  - **Otherwise:** once in eight frames, each draw in its turn (by its id). Its structure keeps the last refit's shape in between.
  - **Which draws:** a skinned draw's bounds move with its pose, so it is tested against the view with a sphere half as wide again as its bind pose's, plus half a meter. Until now, every skinned draw counted as seen.
  - **What a stale pose shows:** such draws show only in shadows, reflections and bounced light, where a pose a few frames old doesn't show. A new structure is always built.
- **Skinning itself is kept every frame.** Skinned vertices are packed anew each frame, so a draw that skipped skinning would need a place of its own that lasts. For 0.2 to 0.3 ms, that isn't worth it yet.
- **The TLAS keeps every object:** 0.25 ms for the whole house.
- **No loading off the main thread or per wing:** 3.2 s for the whole house.

## Consequences

- **Measured alone, before and after:**
  - **The hall:** skinned structures 0.95 to 0.29 ms, whole frame 8.27 to 7.61 ms.
  - **The court:** skinned structures 0.79 to 0.22 ms, whole frame 4.54 to 3.92 ms.
- **Tested:** in view, 4 m behind the camera, and 20 m behind it, the three draws refit 16, 16 and 2 times in 16 frames (`MeshPassTest.SkinnedDrawsOutOfSightRefitTheirStructureInTurns`).
- **Measure again when the slice's rooms are dressed (28.x):**
  - the TLAS, if props multiply the instances;
  - skinning, if the house holds many more people;
  - the load time, once the kit's and props' textures are in.
