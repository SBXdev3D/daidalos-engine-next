# ADR-0207: Bodies that do not move

- **Status:** Accepted
- **Date:** 2026-12-24
- Step F1 of the roadmap: 33.2 of `docs/proposals/frame-performance.md`. Changes ADR-0156, which kept skinning every frame.

## Context

Every skinned draw was skinned every frame, and its ray-tracing structure refitted every frame in view or within 10 m, once in eight frames elsewhere (ADR-0156). A dead body on the floor cost as much as one that walks. ADR-0168 measured skinning and refits at about 1.1 ms of the GPU's 12.6 on the RTX 3090.

## Decision

**A skinned draw keeps its vertices while its joints are where they were.** The vertices of a draw depend on its mesh, its joints' matrices, and those of the frame before (for motion vectors). `MeshPass` hashes the matrices of each skeleton, once for all the parts that share it:

- **Nothing changed:** the draw is neither skinned nor refitted.
- **It has just stopped:** it is skinned once more, as where it was before changed. Its structure is not refitted: rays see no change.
- **Its place among the frame's skinned draws changed,** as when a body appears or goes, or the vertices moved to a larger buffer: it is skinned and refitted, whatever its turn.

**A body out of sight and far away is skinned when its turn to refit comes,** and not in between. Its vertices and its structure now always hold the same pose; until now a ray could meet the shape of a few frames ago and read this frame's normals. It takes its present pose the frame it comes into view.

**Nothing asks a body whether it moves.** Frozen ragdolls, finished clips and statues are all found by their matrices, so no game code has to say so.

## Measured

The hall's tour on the cloud machine, with a software renderer at the smallest settings, 149 frames, before and after. The GPU's figures say how much work went away, not what a graphics card gains:

| Mean of a frame, ms | Before | After |
|---|---|---|
| Skinning | 55.5 | 9.0 to 10.1 |
| Acceleration structures, the scene's included | 314 | 180 to 192 |
| All the GPU's passes | 809 | 562 to 607 |
| `MeshPass::Prepare` on the CPU, hashing included | 1.7 | 2.0 |

**Still to be measured** on the RTX 3090, with ADR-0206's command. ADR-0168's 1.1 ms is the most there is to gain there.

## Not done, and why

- **Bodies no ray can reach are not left out of the scene's structure.** The proposal counted on the cells, but the cells of doorways stay open when the doors shut, so all of the house's rooms are connected and rays may reach any of them. Leaving a body out would lose shadows and reflections. It needs doors that close their cells first, which would also spare the camera the rooms behind them. What is left to gain is small: an instance in the top level, and a refit in eight frames for those that move.
- **Animation is not skipped for bodies at rest.** All of it takes 0.3 ms of CPU a frame here, and a frozen ragdoll already has no animator. F2 spreads the rest over the workers.

## Consequences

- A body that breathes or sways moves: it is skinned as before.
- Two poses with the same 64-bit hash would be taken for one. The odds are one in 10^19 for each change.
- `FrameStats::posedDraws` counts the draws skinned in a frame.
- **Tested** (`MeshPassTest`): a still body is skinned once and stays drawn; one that stops loses its motion vectors and is not refitted; one moved out of sight stands where it should once seen; bodies whose place changes, or whose buffer grows, are skinned anew; one far behind the camera takes its turns.
