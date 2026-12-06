# ADR-0194: The house's mind: her fear, the house's mood, its menace and its rests

- **Status:** Accepted
- **Date:** 2026-12-07
- **Amends:** ADR-0068 (the score's tension, now also a cause of her fear), ADR-0188 (the front door's slam wakes the house)

## Context

Step 31.2 of the manor's feel (`docs/proposals/manor-feel.md`). The owner wants the manor to be its own entity, the story's villain. Until now the house did nothing but five scenes, each played once.

The plan takes a director after Alien: Isolation's:
- a director that always knows where the player is;
- a "menace" that sends the threat in, and holds it back after the player has been under pressure too long;
- behaviours that are not predictable.

From Left 4 Dead's director it takes the cycle of build-up, peak and rest. From Resident Evil Requiem's team it takes the warning that the same kind of fear, over and over, numbs.

This step is the mind only. What the house does is the next step's (ADR-0195).

## Decision

**In the shared game library** (`apps/game`, `game/House.hpp`), with no scene in it, so that it is all tested as it is:

- **Her fear**, from 0 to 1 (`NextFear`). Its causes:
  - the dead about: the score's tension (ADR-0068);
  - the dark where she stands, by the lamps alone, its fear halved by her flashlight;
  - her wounds, from Caution down (ADR-0193);
  - a startle, added at once.

  Each cause adds to what the others leave, so only the dead come near the whole of it: the dark alone reaches 0.45, wounds alone 0.6. It rises at 0.6 a second towards what its causes say and falls at 0.03 a second. A safe room takes it down at 0.25 a second. Death ends it.
- **The house's mood** (`HouseMind`): dormant, watching, awake, hostile.
  - It sleeps until it has woken.
  - Its **menace** grows by the second. It grows more as she has entered more of the house's rooms, as she makes noise (a walk, a run, a shot), and as she is calm: a calm player is the house's to frighten.
  - It grows nowhere in a safe room: the house waits outside.
  - The mood follows the menace: watching from 0.15, awake from 0.45, hostile from 0.8. Waking needs 15 % of the house entered, and hostility 50 %, so that early in the house it only watches, however long she waits.
- **When it may act** (`MayAct`):
  - it is in the mood the event needs;
  - it is not resting;
  - she is not in a safe room (the owner: safe rooms stay safe);
  - she is not already too afraid, over 0.7: then the dead are doing its work.
- **After an event** (`Acted`), its cost is taken from the menace and the house rests: 20 s, or 75 s after a peak. Her fear passing 0.7 is a peak too.
- **Which event** (`ChooseEvent`): one drawn by weight among those possible now. Each needs its mood, keeps its cooldown, and some happen once only.
- **Whether something is in view** (`InView`): a sphere against the camera's view, widened by a margin on every side, so that what the house changes is never at the edge of the view either. Whether a wall hides it is the game's ray to cast.

**In the game** (`apps/sandbox`, shared by both games and switched on by `FactoryOptions::house`, which the manor sets):

- **A `House` component** on the player's entity. A system after the score's (`House`) runs it outside the scenes:
  - It measures the dark at her chest four times a second (`scene::Illuminance` without her flashlight).
  - Her health falling startles her by 0.15.
  - Progress is her share of the map's rooms entered (ADR-0151).
  - It keeps her fear on the player (`Player::fear`), for her body and voice to come (31.7).
- **It wakes at a sequence's `house` event:** in the manor, the front door's slam (`first.sequence.json`), as the door is sealed. Until then it sleeps.
- **A save keeps** whether it has woken and its menace. Her fear and its rests start anew.
- **Every change of mood is logged** (`[house] The house is awake (menace …, her fear …, …% of the house)`).
- **The developer tools' "House" window** shows its mood, menace, rest and clock, her fear, the dark, her noise and progress. Its buttons wake it, fill its menace and end its rest.

## Measured

Played in the entrance hall:
- The house woke at the slam.
- It watched 28 s later at a menace of 0.15.
- Her fear reached 0.99 as the hall's zombie took her.
- At her death it slept again.

The 12 unit tests of the mind (`tests/unit/game/HouseTests.cpp`) cover:
- fear's rise, its lingering, the flashlight, a startle, the safe room and death;
- the mood asleep, watching early, waking and hostility by progress;
- the rest after an act and after a peak;
- holding back when she is afraid or safe;
- a calm, loud player drawing it sooner;
- the choice by weight, mood, cooldown and once;
- the view ahead, behind, aside, with a margin, and turned.

## Consequences

- **Nothing new happens in play yet.** The mind decides, and step 31.3 gives it things to do.
- **The tuning is a first guess:** at half the house, calm, the menace reaches "awake" in about half a minute, then rests. The numbers are in `HouseTuning`, to tune after the owner's playthrough at the end of 31.4.
- **The factory has no mind:** its option is off.

## Alternatives

- **A fixed script of house events by place**, like the five scenes: predictable on the second play, and it would not hold back when she is already afraid.
- **Fear as the score's tension alone:** the dark and her wounds frighten without the dead, and the house acts on a calm player, which the tension cannot tell from a frightened one.
- **Saving her fear and the rests:** a save is made in a safe room, where fear falls and the house does not act, so nothing is lost.
