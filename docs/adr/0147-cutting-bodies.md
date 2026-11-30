# ADR-0147: Cutting bodies

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 25.3 of the manor (`docs/proposals/manor.md`), done after the civilians (ADR-0148), whose bodies it cuts. The proposal chose meshes cut in advance, not at run time:
- a Blender script cuts each zombie at fixed places and caps the stumps;
- at run time a limb shot enough is hidden, and its piece is thrown as a small ragdoll with blood.

## Decision

- **The cut, in `make_character_in_blender.py`,** when the spec asks for it (`"cut": true`, the civilians):
  - **Parts:** each mesh, body and clothes alike, is split into the parts a shot can take off. They are the head (neck and head), the upper arms, the forearms (with the hands and fingers), the thighs and the shins (with the feet), and the torso for the rest.
  - **Faces:** each face goes to the part most of its vertices' strongest bone belongs to. Only the rig's bones vote: MPFB2's body has other vertex groups at full weight (its helpers, "body"), which made the whole body torso in the first try.
  - **Caps:** the edges between parts are marked as the cut's, and only holes made of those edges are filled, with a "Stump" material of dark wet flesh. Sleeves, collars and trouser legs stay open.
  - **Names:** each part is a mesh named `<mesh>.<part>`. MPFB2 deletes the skin under the clothes, so the body has no thigh parts and the trousers carry them.
- **The parts by bone name** (`Wounds.hpp`): `PartOfBone` for both rigs' names, the parts hanging from one (`PartsFrom`: an upper arm takes its forearm), and the damage that takes each off (`SeverDamage`).
  - It takes 12 for a forearm, 15 for an upper arm or a shin, 20 for a thigh and 45 for the head, counted in damage dealt by zone (ADR-0146).
  - So with the handgun: three shots on a forearm, or two to the head.
- **At run time** (`Sever` in the zombies' code), when a part's damage reaches its threshold:
  - **On the body:** its meshes and those hanging from it lose their renderer.
  - **The piece:** the same model is made again and posed as the body was, by copying each node's transform. Its animator is removed, and it shows only those parts.
  - **The throw:** the piece rides a dynamic box where the shot struck, thrown along the shot and up, spinning. It follows the box each frame, the copy's root kept in the box's frame. The oldest go beyond 24.
  - **Blood:** a spurt of 40 particles.
  - **The head** kills the zombie, which then falls as its ragdoll, headless. A lost leg leaves it at its slowest limp.
  - A model with no such parts (the hazmat zombie) loses nothing.
- **Testing without input:** the test room's target is now the cook, and `Manor/Sequences/sever_test.sequence.json` shoots its forearm, then twice at its head.

**Tests:**
- `WoundsTests` covers the parts of both rigs' bones, the parts that hang from one, and the thresholds' order.
- **Checked in play:** the log shows the head taken off (six meshes: skin, eyes, eyebrows, eyelashes, hair and the shirt's collar), and the capture shows the body headless by the stairs. The forearm shots landed nearer the hip and spine than the elbow, and took nothing off.

## Consequences

- **Pieces are rigid:** a box carries the whole piece, which does not flop like a ragdoll limb. At the size of a forearm or a head, falling and rolling, that reads well enough.
- **Crawling:** a zombie that loses a leg limps slowest, but doesn't crawl, until a crawl clip comes (CMU, or keyed).
- **Saves:** they don't keep lost parts. A zombie loaded from a save has them all again.
- **Size:** each civilian's file has 25 meshes instead of 7, about 3% larger.

## Alternatives considered

- **Collapsing bones at run time** (scaling a limb's bone to nothing): no cut in Blender, but the stump is a pinch of stretched skin, no cap, and the piece would need the rest collapsed by inverse scales.
- **Cutting meshes at run time** along a plane: any cut anywhere, but caps and skin weights made on the fly. The genre's fixed places read as well.
