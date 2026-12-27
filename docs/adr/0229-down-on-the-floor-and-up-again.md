# ADR-0229: Down on the floor and up again, from generated movements

- **Status:** Accepted
- **Date:** 2026-12-27
- **Amends:** ADR-0221 (falls and getting up), ADR-0222 (without a leg they crawl), ADR-0224 (through the vents), ADR-0228 (where movements come from)

## Context

A part of the roadmap's D18, step 42.3 of `docs/proposals/natural-movement.md`. The house's dead walk as a recorded person did (ADR-0228), but the crawl, the drop to the floor and getting up from the front were poses in a script with curves between them, the same for all of them, and getting up from the back was one clip for all.

No free recording has them all. Ohio State's Open Motion Project (CC BY 3.0) has one crawl and one way up; the libraries of Simon Fraser University and Bandai Namco are not for commercial use; Carnegie Mellon's site did not answer. The owner allowed movements that a model generated.

## Decision

**Source.** [SprongMotion-100K](https://huggingface.co/datasets/SegerEnd/SprongMotion-100K) (Seger Endendijk, CC BY 4.0): 100,000 movements made by NVIDIA's Kimodo, a model that learnt from 700 hours of recorded people. Its descriptions are loose, so what is used was found by the movement itself: how high the hips and the chest are, which way the belly faces, how far it gets.

**Five clips each,** put on the models by `scripts/make_dead_downs.py`, whose table `CLIPS` names the movement and the seconds of it: `crawl`, `crawl_wait`, `fall_front`, `get_up_front` and `get_up`. The twelve who move differently, six people and their second looks, each crawl, drop and rise otherwise; a few share a movement with left and right exchanged. A third look moves as the second.

- **On the floor by the skin.** Bones do not say where a sleeve or a belly touches. Points of the skin and the clothes do: the body is set down until its lowest is on the floor, a hand under it is raised by its arm, and an elbow under it holds the body up.
- **The place.** The game plays these clips on the spot, so what a body travels as it goes down or up is taken away while it is between standing and lying.
- **From one to the next.** The last half second of a clip goes to the first pose of the one that follows: the drop ends as they lie, getting up ends in their own stance.
- **The crawl** is one round of the movement, the one whose ends are most alike and that gets on, at the 0.45 m/s of the game.
- **The head** is raised while the belly is down: they look at her, not at the floor. As they lie in wait it turns, slowly, one way and the other.

**The clips of `make_dead_clips.py` that this script has made are left alone by it.** The claw from the floor starts from how each one lies.

## Alternatives

- **The one crawl that was recorded, for all:** real, and the same for twelve.
- **The owner, filmed:** still the best for the lunge, the hold and the blow. None of the movements searched, some 60,000, has a lunge or a hold to use.

## Consequences

- The lunge, the hold, the blow and the claw from the floor are still the old clips. The rest of D18 waits for a film of them.
- Falls after a shot are still the bodies' physics (ADR-0221).
- Whoever ships the manor credits Seger Endendijk and names Kimodo: `assets/credits.txt` and `assets/Manor/Characters/LICENSE.md` do. Some shops ask whether a game holds generated content: it does.
- A test reads every model: nothing in the floor, no limb thrown, each clip ends where the next begins, and no two alike.
