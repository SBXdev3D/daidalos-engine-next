# Proposal: enemies that look like zombies, Phase 41

*2026-12-26. Draft for the owner, who wants the manor's enemies to look like zombies: models of higher quality, with better faces and teeth, and much better textures. Read from the models in `assets/Manor/Characters`, `scripts/make_dead_clips.py` and the ADRs. Nothing here is measured; sizes are guesses.*

*What the owner had started on their own computer is set aside, at their word: this starts from the models in the repository.*

## Where things are

The house's dead are six MakeHuman people whose textures a script ruined (ADR-0148). They are living people painted grey, and it shows:

- **The face is healthy.** Full cheeks, whole lips, whole skin, lashes and brows in place. Nothing of its shape says dead.
- **The mouth has nothing in it.** There are no teeth, no gums and no tongue in the models, and the rig has no jaw: its one bone up there is `head`. The mouth never opens, not even in a bite (ADR-0222).
- **The eyes are the living's:** one brown eye texture for all six, clear and wet.
- **The skin is one 1024 texture for the whole body,** head included, and nothing else: no normal map, no roughness map (0.7 all over). No pore, wrinkle, vein or wound has any relief, and a wet wound shines no more than dry skin.
- **The clothes** are at 1024 too. The butler's suit has no normal map. They are stained, not torn: ADR-0148 left tears for later.
- **The triangles are not where they are looked at:** 28,000 to 36,000 a body, of which about 8,600 for head and neck.

What is there and stays: the rig and its clips, the ragdolls, the parts that shots take off and their stumps (25.3), the wounds' decals (ADR-0146). The renderer already has skin that scatters light, hair and eyes with depth (ADR-0143 on), and reads normal and roughness maps; the dead only have to use them.

## What "like zombies" means here

- **Dead for a while:** sunken cheeks and eye sockets, skin drawn tight on the skull, thin lips drawn back from the teeth, a neck of cords.
- **A mouth to be afraid of:** long, stained, broken teeth in receded gums, seen as it comes and when it bites.
- **Eyes gone milky,** the whites yellow and bloodshot; one missing here and there.
- **Skin that has relief:** veins, cracks, peeling, open wounds that are wet inside, dried blood that is matt.
- **Still the house's people.** The cook, the maid and the butler are recognised by their clothes, hair and build. That is the manor's story, and what sets them apart from the factory's zombie.

## Plan

Four steps, and three for the hair added later, each one branch, one pull request and one ADR, stacked. The first is one whole character, judged by the owner before any other is made.

### 41.1 One of the dead, finished: the butler

- **The head remade** at about 25,000 triangles, on the same skeleton: the shapes above, sculpted, with the fine relief baked into a normal map.
- **Teeth, gums and tongue** as their own meshes, and a **jaw bone** under `head`. The bones there now keep their names and places, so that every clip, ragdoll and wound still works.
- **The jaw moves:** hanging a little as it walks, open in the lunge, shut on the bite, slack once it is down. `make_dead_clips.py` keys it.
- **Textures:** the head has its own set at 2048, the body another at 2048: colour, normal, and roughness with occlusion. Wet wounds shine, dry skin does not.
- **Eyes:** milky, bloodshot, set deep.
- **Clothes:** a normal map, tears cut into the cloth with skin under them, dirt and blood with their own roughness.
- **Judged** in a gallery level: close by flashlight, in candle light, and at the distance where one first sees it, beside today's butler.

**Size:** the largest: the way of working is made here. About 500 lines of scripts and a few of C++ (the jaw on hits and deaths). **Risk:** the model itself. A script can thin a face and paint a texture; a sculpted head that stands a close look needs an artist's hand or a good source (question 1).

### 41.2 The other five

The cook, the groundskeeper, the maid, the guest and the nurse, by the way 41.1 settled. Each has its own decay: one with its cheek torn to the teeth, one with an eye gone, one bloated, one whose scalp is bare in places. **Size:** medium.

### 41.3 No two alike

There are more dead in the house than models. Each of the six gets two or three sets of wounds, stains and hair, picked by its place in the level, so that two butlers met in one evening are not the same man. **Size:** small, about 200 lines: a variant chosen in the level or by the entity's number.

### 41.4 The master and the dogs

- **The master:** the same quality for the boss, with his arm, his hump and his sacs.
- **The dogs:** 7,600 triangles and 1024 textures today: teeth, gums, tongue, wet nose, wounds with relief.

**Size:** medium.

### 41.5 to 41.7 Hair

*Added on 2026-12-27, when the owner asked whether the enemies' hair is well made. It is not: smooth shells with holes, no roots, and an engine that shines too much on hair and cuts its edges hard.*

- **41.5 The light on hair, and the nurse as a trial:** the engine's strand directions, highlights and soft edges put right, for the heroine too; the nurse's hair grown in locks from a painted scalp with bare patches (ADR-0230).
- **41.6 The other five** the same way, once the owner has judged the nurse's.
- **41.7 Hair that hangs and swings:** long hair follows the head late and falls to the floor with the body; the heroine's ponytail too.

## What it costs

- **Memory:** a character's textures grow to about four times theirs, or more with the maps added. Measured on the 8 GB tier; F7 (textures streamed under a budget) is what makes room if it is too much. The download grows by some 20 MB a character, a guess to check in 41.1.
- **Frame time:** more triangles to skin and to refit in the ray-tracing structures, for the few that are near and move. F1 already leaves alone those that do not move. 41.1 measures a room with six of them on a ray-tracing card before 41.2 starts. If it is too much, a lighter model is used far away.
- **Clips:** the models are written anew, so `make_dead_clips.py` is run on them after, as `Characters/LICENSE.md` says. `make_dead_clips.py --check` tells what is missing.

## Questions for the owner

Answered on 2026-12-26: scripts (a), a few weeks, wanted but on only a few, the hazmat zombie left. 41.1 is made (ADR-0226) and waits for the owner's judgement.

1. **Where does the sculpted head come from?**
   - **a.** Made by Blender scripts from today's MakeHuman heads: free, CC0, repeatable, the least good up close.
   - **b.** A free model whose licence allows commercial use (CC0, or CC-BY with credit) as the base of the head and its textures, fitted to the rig. *Recommended, if one good enough is found; a list is shown first.*
   - **c.** A bought model or an artist's: the best and the surest look, at a price; its licence must allow it in a public repository, which most shops' do not.
2. **How far gone are they?** Freshly dead (pale, bloody), some weeks (sunken, torn, teeth bared; *recommended*), or almost skeletons?
3. **Is a missing eye, an open cheek or a bare skull too much** for the game's tone, or is it wanted?
4. **The factory's hazmat zombie:** left as it is (*recommended*: its mask hides its face), or done as well?
