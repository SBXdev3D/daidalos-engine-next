# ADR-0226: The butler looks dead

- **Status:** Accepted
- **Date:** 2026-12-26
- **Amends:** ADR-0148 (the house's dead: the butler's model and textures), ADR-0222 (how the dead lunge and hold her)

## Context

The roadmap's D13, step 41.1 of `docs/proposals/zombie-look.md`. The manor's dead were living people painted pale: full cheeks, wet brown eyes, a mouth with nothing in it that never opened, one skin texture without relief. One of them, the butler, is finished first and judged by the owner before the others.

The owner chose: made by scripts from today's heads, dead for a few weeks, a missing eye or an open cheek on only a few, and the factory's hazmat zombie left as it is.

## Decision

**One script makes him:** `scripts/make_dead_look.py`. It works on the glTF file itself, without Blender, with numpy, scipy and Pillow. It starts each time from the model and textures of version 0.24.0, taken from Git, so that running it again gives the same result. `--draft` writes PNG files to look at.

- **The head** is cut finer where it is looked at, then sculpted: hollow cheeks, temples and eye sockets, a neck of cords, lips drawn back. Its texture is laid out anew, most of it for the face.
- **Teeth, gums and tongue** are a mesh of their own, with 28 teeth.
- **The jaw is a bone,** `jaw`, under `head`. The other bones keep their names and places, so clips, ragdolls and cuts work as before. A shot on it counts as one on the head.
- **It moves in every clip:** `make_dead_clips.py` keys it. It hangs as he walks, gapes in the lunge and shuts on the bite.
- **Textures** have colour, relief, and occlusion with roughness: 2048 for the head and the clothes, 1024 by 2048 for the hands, 1024 for the mouth and the shoes. Occlusion and roughness are at half the size. Everything is painted from noise in space, so no seam shows.
- **The clothes** are one opaque material. Tears and claw marks are painted as a step in the relief with dead skin under them, not cut out: a hole would make rays test the texture's transparency.
- **The hair** is matted and thin, with bare patches, and has lost the hair shading: dry hair has no sheen.
- **The caps** that close a cut limb were seen through the cloth as red scraps. Each is now a little smaller and moves stiffly.

`texture-tool unpack` writes a KTX2 texture as a PNG file, which the script needs to read its sources.

**The hold is a real one,** asked for by the owner on seeing the bite, and for all six:

- They held her at 0.7 m by outstretched arms, with their hands before her eyes. They now stand against her (0.62 m, where the two bodies touch), lean on her with their arms round her back, and come at her face. She sees no hand.
- In the lunge the arms are wide open, and close round her as it lands.
- The tall stoop to her face and the short stretch up to it: `make_dead_clips.py` fits the hold to each one's size.
- While she is held, her view cuts away what is nearer than 3 cm, not 10, and is turned to the middle of the face.

What a grab costs and how it is shaken off are as before.

## What it costs

| | Before | Now |
|---|---|---|
| Triangles of the head and mouth | 8,600 | 35,900 |
| Files | 5.4 MB | 25 MB |

The time of a frame on a ray-tracing card is not measured: there was none. The proposal asks for a room with six of them before 41.2 starts.

## Alternatives

- **A free model from the web:** rejected by the owner in favour of scripts. The five other people share the butler's texture layout, so what is sculpted and painted for him can be carried to them.
- **Tears cut out with transparency:** see above.

## Consequences

- `make_civilians.py` would undo this; run `make_dead_look.py` and then `make_dead_clips.py` after it.
- `Manor/LookGallery.level.json` shows him waiting, biting, clawing, walking and crawling.
- The other five look as before until the owner has judged him.
