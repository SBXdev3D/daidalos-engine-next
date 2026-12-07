# ADR-0196: Revisits, and the house's servants

- **Status:** Accepted
- **Date:** 2026-12-07
- **Amends:** ADR-0195 (stages, the dead sent, sounds that carry far), ADR-0188 (the front door's slam is the house's first act)

## Context

Step 31.4 of the manor's feel (`docs/proposals/manor-feel.md`), the last before the owner's review of the house.

The plan:
- the rooms she comes back to are never the same twice, the hall above all;
- the house sends its dead;
- its dogs howl as it wakes;
- the front door's slam becomes the house's first act.

## Decision

**Stages** are the events of ADR-0195 with an `after` tag: her progress through the house (the share of its rooms entered, ADR-0194) before which they cannot happen.
- A stage is a swap. It happens once, chosen as any event is, when the house is at least watching.
- What a swap hides and what it shows must all be out of her sight, every entity of it: a trail of footprints, a whole corner of a room.
- A swap now also hides what its entities give off: a fire's flames, its light and its crackle, and a decal.

**In the manor**, `place_house_events.py` (content scripts) adds ten stages.

The hall has six:

| After | What changes |
|---|---|
| 12 % | the armchair by the fire turned to face the stairs |
| 22 % | the geest portrait gone from its wall |
| 32 % | wet bare footprints between the front door and the stairs |
| 42 % | a place set for one on the fire's side table |
| 55 % | the fire out, dark and silent |
| 70 % | a dining chair in the middle of the hall, facing the front door |

The dining room and the drawing room have two each:

| Room | After | What changes |
|---|---|---|
| Dining room | 30 % | a broken plate by the table |
| Dining room | 60 % | wet footprints from the hall's door down the aisle by the windows |
| Drawing room | 25 % | the piano's stool pulled out to face the door |
| Drawing room | 50 % | the bust on the piano turned |

The footprints are a new decal, a bare foot, made by `make_footprint.py` (`Manor/Decals/footprint_left.png` and `footprint_right.png`): dark, smooth and wet.

**The house's servants:**
- **The dead.** The `send` act (`SendZombie`) takes the nearest of the dead that idles out of her sight, from 8 m to its `near` (30 m) away, and sends it to where she is, as to a noise it heard. If none can come, nothing happens and the house does not rest. Awake, every 4 min at most.
- **The dogs.** The kennels' dogs howl as the house first wakes (a `sound` event, awake, once, weight 8, so it comes first). An event's `reach` tag now sets how far its sound carries: the kennels' 120 m are heard from the house. The howl is a CC0 recording of dogs at night across a valley (Freesound 463694, cut by `make_recorded_sounds.py`).

**The front door** (`manor_story.py`, `first.sequence.json`):
- the house's breath goes through the hall before the door moves;
- the slam wakes the house (the `house` event, now in the script that writes the scene);
- the hall's lights dip as the door hits the frame, back 0.8 s later.

**For a developer's look**, `+house.all_stages true` makes every stage as the level starts. A restless house (`house.restless`) now also counts her progress as complete, so its stages come too.

## Measured

- **A restless house** in the dining room, over two minutes:
  - made every stage of the hall and the other rooms;
  - woke the dogs (it filled its menace so fast that it was already hostile);
  - sent one of the dead;
  - went on with its other events;
  - kept her fear near 0.6, touching 0.7 once.
- **With every stage made**, the hall shows the dining chair at the foot of the stairs facing the front door, and the footprints on the hall's rug. The prints are faint in the hall's low light; their strength is a tuning for the review.
- **Unit tests:** one more (`StagesWaitForHerProgressAndTheDeadAreSent`), on `after`, `send` and `reach`.

## Consequences

- **The hall changes about every tenth of the house** she enters, never while she sees it, and stays changed after a save.
- **Turned copies keep collision**, as ADR-0195 says, and so do the hidden originals: the stool and the chairs stand near where they were, so nothing blocks a way.
- **Review point:** the owner plays the house now, before the colour work (31.5). The tuning to judge:
  - `HouseTuning` (ADR-0194): the menace, the rests, the moods;
  - the events' weights and cooldowns, and the number of candles it snuffs;
  - how visible the footprints are;
  - how loud the house's sounds are.

## Alternatives

- **Staging by scripted triggers at doors:** fixed, and seen the same on every play. The house's events already know when she cannot see.
- **Moving the dead along a path the director plans:** the dead already go to a noise along the navigation mesh. Telling one it heard her is enough, and keeps one behaviour.
- **Footprints that appear as she watches:** striking once, but it breaks the house's rule that it never moves while seen.
