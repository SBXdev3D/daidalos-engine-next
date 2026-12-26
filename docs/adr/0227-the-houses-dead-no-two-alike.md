# ADR-0227: The house's dead, no two alike

- **Status:** Accepted
- **Date:** 2026-12-26
- **Amends:** ADR-0226 (the butler's dead face), ADR-0148 (the house's dead: their models and textures)

## Context

The roadmap's D14, steps 41.2 and 41.3 of `docs/proposals/zombie-look.md`. The owner judged the butler good, so the cook, the groundskeeper, the guest, the maid and the nurse are made the same way. And there are more dead in the house, 23, than models: the same cook was met four times.

## Decision

**One script for all six.** `make_dead_look.py` says every shape, wound and tear in metres on the butler's body. The six share MakeHuman's texture layout, so the script finds where each point of another's head lies on his, sculpts and paints there, and carries the result back at that person's size. What differs is a table, `WHO`: whose textures, which skin is bare, wounds, tears, and the decay:

| | Decay |
|---|---|
| Cook | Bloated, greenish, veined |
| Groundskeeper | A cheek torn open to the teeth: a real hole, onto the mouth behind it |
| Guest | An eye gone |
| Maid | The most sunken, pale, veined |
| Nurse | Her hair in strings, a side of the scalp bare |

- **Bare arms, legs and chests** have a texture of their own, and the normals of the whole body, so that the cuts between its parts do not show.
- **Clothes keep their colours,** faded, and the folds of the normal maps they came with, under the new relief.
- **Dark skin** goes grey, like ash, in patches.

**Bodies that bend like bodies.** Seen close and in motion, the arms and legs were a doll's: tubes of a few triangles, folded at one line. For all six, the butler included:

- **Shape.** Bare skin is made finer and sculpted: the point of the elbow, the kneecap and its tendon, the shin's edge, the calf's two heads, the wrist's knob, the collarbones, ribs and hips.
- **Joints.** The elbow's point goes with the forearm, the kneecap stays with the thigh, and the inside of a joint folds over a few centimetres. Cloth turns over a longer way than skin, and is finer near a joint.
- **Under clothes.** Skin that a cloth covers follows that cloth's bones, is drawn in under its edge, and is gone further in: it no longer comes through a sleeve. The bites that the models had in their shoulders are closed.
- **Cut ends.** The red flesh where a part can come off was always drawn, and came through the skin of a bent joint. Each end is now a mesh of its own, `<mesh>.<part>|<beyond>`, which the game keeps out of sight until what was beyond it is gone (`CutEndOf`, `ShowsCutEnd`). A model without such meshes is as before.

**Three looks for each,** as models that a level names; the engine has nothing new to know.

- **The first:** `butler.gltf`.
- **The second,** `butler_b.gltf`: another face, wounds, teeth, hair, and other tears in clothes of another colour. It has its own textures for the head, the clothes and the hair, smaller than the first's, and shares those for the hands, bare skin, shoes and mouth.
- **The third,** `butler_c.gltf`: the second's head on the first's clothes, dyed by the material's colour. The men have no hair, the women the first look's. It adds no texture and no geometry.

The house's dead take the looks in turn. A test checks that no two of the same look stand within 15 m of each other.

## What it costs

| | Before (0.26.0) | Now |
|---|---|---|
| Files of the six, all looks | 57 MB | 249 MB |
| Triangles of one, whole | 28,000 to 63,000 | 69,000 to 87,000 |
| Video memory of the manor, once built | 2.4 GB | 3.2 GB |

Most of the memory is textures. Skin is at its finest only within a few centimetres of the elbows and knees: fine all over, the guest had 133,000 triangles, and two manors no longer fitted in the 16 GB of the machine that runs the smoke tests.

The time of a frame on a ray-tracing card is still not measured: there was none.

## Alternatives

- **The look picked by the entity's number, in code:** a level that names it is simpler, shows it in the editor, and needs no code.
- **Three full sets of textures for each:** about twice the size, for what a dyed coat and a bald head already do.
- **Shapes that correct a joint at each angle (morph targets):** the usual next step for a joint seen as close as a face. The engine has none, and the weights alone hold at the angles that the clips reach.

## Consequences

- The order is `make_dead_look.py`, `make_dead_clips.py`, `make_dead_look.py --third`.
- A second or third look falls by a copy of the first's `.ragdoll.json`, which the script makes.
- `Manor/DeadGallery.level.json` shows all eighteen.
