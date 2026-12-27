# ADR-0228: They walk as people did

- **Status:** Accepted
- **Date:** 2026-12-27
- **Amends:** ADR-0214 (feet that carry the body), ADR-0148 (the house's dead: their walk and their stance)

## Context

The roadmap's D16 and D17, steps 42.1 and 42.2 of `docs/proposals/natural-movement.md`. The owner wants every movement of the enemies to feel like a real human being turned into a zombie. All six of the house's dead had the same walk, one stride of 1.37 s again and again, and wandered as fast as they hunted. The owner judged the butler, moved by recordings of a real person, good; the others are made the same way.

## Decision

**Recordings.** The [100STYLE](https://www.ianxmason.com/100style) dataset (Ian Mason, CC BY 4.0) has one actor walking, hurrying and standing in a hundred ways. `scripts/make_dead_moves.py` puts stretches of it on the models as three clips: `walk`, `hurry` and `wait`. Its table `WHO` says who moves how:

| | First look | Second and third |
|---|---|---|
| Butler | Drags his left leg | Stiff |
| Cook | Heavy, arms away from his body | Slides his feet |
| Groundskeeper | Old, small steps | Bent forward |
| Guest | Drunk, nearly falls | Limps on the left |
| Maid | Gropes as in the dark | Limps on the right |
| Nurse | Leans to a side | Drags her right leg |

- **Loops of three or four strides,** the stretch whose ends are most alike, what is left between them spread over it. No stride is quite the next one.
- **Bowed.** The actor is alive, and stands like it. The back, the neck and the head are bent over what he does, more or less for each.
- **On the floor.** On other legs than his, a foot that stood floated or sank by up to 8 cm. The hips are set so that the foot that stands is on the floor, then each leg is bent so that its own is, and none goes through it in the air.
- **Fingers** are not recorded: they keep the half-closed hands they had, and move a little, each in its own time.

**Two paces.** A model with a `hurry` clip wanders at the pace its `walk` was recorded at, between 0.3 and 0.6 m/s, while it knows of nobody. It hurries, at the paces they had, 1.3 m/s to whom it sees, to what it hears and as it searches. A model without that clip, as the master and the factory's zombies, is as before.

**Feet, for walks of several strides (`Footwork`).**

- Each foot of a walk has as many stands as the walk has strides, found as before.
- A body has two walks, and goes from one to the other, or from standing to either, at the stride that has the feet most as they are. So they do not all set off alike.
- What a foot in the air was off by goes away and does not come back when its step is made longer, and a stride that grows as the body sets off does not drag it along. Both threw a foot across at up to 20 m/s.
- The hips may come down 20 cm, not 12, for a foot far ahead, as when a body stops at the end of a long step.

## Alternatives

- **Better poses in the script:** the way the crawl and the hold are made. They have no weight, no tremor and no fault; this is what the owner sees as a doll.
- **The dataset's own "zombie":** both arms held out in front. It is the cartoon of one.
- **Motion matching:** picks from minutes of recordings at each step. It is for bodies that turn and stop as fast as a player's; these shuffle, and three clips each do.

## Consequences

- Those who wander are slower than they were, and easier to avoid. Those who hunt are not.
- Each model is 0.3 to 0.4 MB larger.
- Whoever ships the manor credits the dataset's authors: `assets/credits.txt` and `assets/Manor/Characters/LICENSE.md` do.
- The lunge, the hold, the crawl, the falls, the blow and getting up are still the old clips: D18.
