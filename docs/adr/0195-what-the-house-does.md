# ADR-0195: What the house does: its events, its breath, and the quiet

- **Status:** Accepted
- **Date:** 2026-12-07
- **Amends:** ADR-0067 (a fourth mix state, the house's quiet), ADR-0170 and ADR-0180 (the house moves doors on hinges)

## Context

Step 31.3 of the manor's feel (`docs/proposals/manor-feel.md`). Step 31.2 (ADR-0194) gave the house a mind that knows when it may act. This step gives it things to do: the events of the proposal's Appendix A, the house's breath, and silence.

The rules from the proposal still hold:
- the house never changes the floor plan, a lock or a key;
- it never acts in a safe room;
- what it moves, it moves out of her sight.

## Decision

**Each event is a level entity tagged `"kind": "house"`** (`HouseEvents.hpp`, read by `ReadHouseEvent`), so that the editor places and tunes them. Its tags:
- `event`: what it does;
- `needs`: the mood it needs (watching, awake or hostile);
- `weight`, `cooldown`, `once`: how the mind's `ChooseEvent` picks it;
- `cost`, `peak`: what it spends of the menace, and whether the house rests longer after it;
- `startle`: how much it adds to her fear at once;
- `near`: meters from her within which it is noticed;
- `unseen`: whether it must happen out of her sight, true by default;
- `target`, `show`: entities by name, and a name ending in `*` names all that start so;
- `rooms`: the map rooms (ADR-0151) she must be in;
- `clip`, `volume`, `place`, `ducking`: its sound.

**The acts:**
- `door`: a door on hinges that is not locked or held shut is closed if open, opened if closed. The doors' own step moves it, as a hand would, never onto someone (`MoveDoor`, `Door::houseWants`).
- `slam`: an open door shuts with the recorded slam on the blow, and the house exhales with it.
- `candle`: a flame's emitter stops, and the lamps within half a meter go out with it. It stays out.
- `circuit`: a room's lights die with her in the room (ADR-0183), until she finds its switch.
- `swap`: its targets are hidden and its `show` entities appear, once (a chair turned to face the door).
- `sound`: a sound placed where the entity is, or around her: `above` (three meters up, aside), `behind` (two meters back), or `near` (five meters away, to the side she does not look at).
- `steps`: six of the recorded steps on wood, from five meters aside on the floor above to stand over her.
- `exhale`: every draught gusts four times as hard for 2.5 s, the flames and curtains with them, and its breath is heard.

**Out of her sight** (`OutOfSight`) means:
- outside a wide view, 88° high and 16:9 across, plus 0.15 rad on every side, wider than any field of view the menu allows;
- or behind something a ray from her eyes meets.

Sounds need no such check. A door also never moves with her within 2.5 m of it.

**Every half second**, when the mind may act, each event is tried on a random one of its targets that is possible now. `ChooseEvent` picks one by weight. The mind then spends its cost and rests, and the startle goes into her fear. Every act is logged (`[house] House slams a door: Door … (awake house, her fear 0.64)`).

**A save keeps** when each event last happened and on what. Loading puts back the candles that went out and the swaps that were made, silently.

**The house breathes** (`BreathOf`):
- every draught (`HouseDraught` keeps it as the level placed it) swells by up to 60 % over a 14 s breath: in over two fifths of it, out over the next two, then still;
- the candles and curtains, moved by the draughts, lean with it.

**The quiet:** awake, with the dead's tension under 0.05 and her out of the safe rooms, the mix goes to a fourth state. The score falls to 30 % over six seconds, so that only the house is heard.

**In the manor**, `place_house_events.py` (content scripts) places 32 entities in the editor folder "House":
- a flame snuffed, from 100 candles and sconces (the cellars' left alone);
- a door moved, and a door slammed;
- the lights killed in each of the nine rooms with a circuit;
- two dining chairs, one turned to the hall's door, one pulled out;
- the servants' bells, a piano key, the nursery's music box;
- a floorboard and a chair dragged above the rooms that have a floor over them, and steps up there;
- the pipes in the kitchen, bathroom and boiler room;
- knocks inside three walls, and behind two locked doors;
- the exhale;
- and, only when the house is hostile, a whisper behind her: a peak.

**The sounds** are ten CC0 recordings from Freesound, cut by `make_recorded_sounds.py` into `Manor/Sounds/House/`, each at its kind's loudness (ADR-0190), and listed in `RECORDINGS.md`.

**For a developer's test**, `+house.restless true` wakes the house at the start, hardly rests it (4 s, 8 s after a peak), and does not wait for her progress.

## Measured

A restless house, with her standing in the dining room and turning slowly, did 18 things in its first 127 s:
- doors moved and slammed upstairs;
- two flames snuffed in other rooms;
- the chair turned;
- the bells, the note and the music box;
- knocks, steps, creaks and a chair dragged above;
- the exhale;
- and the whisper, once hostile.

It held back whenever her fear passed 0.7.

The 5 unit tests (`tests/unit/sandbox/HouseEventsTests.cpp`) cover:
- the tags read, unknown acts, and the defaults;
- names with `*`;
- where above, behind and near are;
- the breath's shape.

## Consequences

- **The house now changes what she sees.** A snuffed candle stays out, so a long game darkens rooms: the house wins ground. The candle event's cooldown (90 s) is the tuning to watch at the owner's playthrough.
- **A swap's hidden entity keeps its collision.** A chair turned in place is fine; a swap that moves something far should hide only things without a body.
- **Rooms' own room tones are not in this step.** The rooms have their loops (rain, fire, the music box), and the house's breath and settling sounds are what is new. Room tones per room go with 31.4's revisits if the playthrough asks for them.
- **The factory has no house:** none of this runs there.

## Alternatives

- **Events in code by place:** the editor could not place or tune them, and the next house would need code.
- **A sound with every act:** the doors and the candle that the house moves unseen are found, not heard. That is the point.
- **Lowering the score whenever there is no threat:** in the factory and before the house wakes, the score is the game's own; only an awake house earns the quiet.
