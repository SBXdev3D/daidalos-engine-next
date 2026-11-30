# ADR-0154: Reverb per room

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

The manor plan's step 26.5, split from 26.4 (ADR-0153): each room has its own reverb, and a sound takes the reverb of the room it is in.

**How reverb worked (ADR-0066):** the worker traces reflections around the listener every 50 ms, and every voice sends to the one reverb that plays them. A zombie in the hall heard from a cupboard therefore rang like the cupboard. The step's first draft wrongly took per-room reverb as done; the plan said otherwise.

**A constraint of Steam Audio:** its parametric reverb is the energy that reaches the listener. Traced from a source in another room with the listener where they are, it measures the listener's room again.

## Decision

- **Three more reverb nodes** in the audio engine, one per room of the sounds behind walls, besides the listener's.
- **Which sounds:** a voice whose direct path is mostly hidden (under half heard), more than 2 m from the listener, rings in the reverb traced where it is.
  - **Sharing:** sounds within 4 m of a room's anchor share its reverb.
  - **Keeping a room:** a room keeps its anchor while sounds near it go on. Others take a free room, anchored where they are.
  - **Overflow:** with no room free, a sound keeps the listener's reverb.
- **Tracing:** a room's reverb is traced once, when its anchor is set, with both the listener and the source at the anchor. That is one more run of the reflections, kept while the room is used, since rooms do not move.
- **The send:**
  - A voice's send moves between reverb nodes (`SpatialNode::SendTo`), from the worker, as miniaudio allows while the audio thread runs.
  - The send's gain is as before: only what comes through the walls. A hall's reverb heard from a cupboard is as muffled as the hall's sound.
- **Inspecting it:** `SoundWorld::ReverbTime(voice)` gives the seconds of the reverb a voice rings in, for tests and the developer tools.
- **No room data needed:** the audio engine needs no rooms from the level, which keeps it general.

## Consequences

- **Tested:** a listener in a 3 m concrete room hears a sound beside them ring 0.10 s, and a sound in a 24 m concrete hall beyond 1.13 s. All the audio tests pass.
- **Room traces are rare:** a room is traced only when anchored, as when a sound moves 4 m from its room's anchor. A walking zombie re-traces now and then, not every round.
- **At most three rooms at once:** more sounds behind walls, in a fourth room, ring as the listener's room. Three suit the house's sound sources.
- **The hidden test uses the direct path:** a sound behind an open doorway, heard straight through it, keeps the listener's reverb, though it is in the next room. Its own reverb then comes through the doorway's path (ADR-0066) only as the listener's. This is good enough for the house's rooms, which open to each other through doors.
- **Not listened to in the house:** the tests check the reverb times, not how it sounds. The slice (28.3) is where it is heard.
