# Proposal: enemies that move like people, Phase 42

*2026-12-26. Asked for by the owner: every movement of the enemies, crawling, climbing and walking, must feel like a real human being turned into a zombie, not like a doll or a cheap animation. Agreed the same day, to start with a trial on the butler. Read from the clips in `assets/Manor/Characters`, `scripts/make_dead_clips.py`, `Footwork.hpp` and the pages of the sources below. Sizes are guesses.*

## Where things are

- **Six of the 18 clips are a library's** (Quaternius, CC0): the walk, the wait, the blow, the hits, the death, getting up from the back. They are clean, and the same for all six people. The walk is one stride, 1.37 s long, again and again.
- **Nine are poses in a script** (ADR-0221, ADR-0222, ADR-0224) with curves drawn between them: the crawl, the lunge, the hold, the falls, the climb. A body that is moved so has no weight, no tremor and no fault, and both its sides do the same. This is where the doll is.
- **They wander as fast as they hunt,** 1.3 m/s: a living person's brisk walk.
- **What the engine does already stays:** feet that hold the ground (ADR-0214), curves and stairs (ADR-0212, ADR-0215), hits and falls by physics (ADR-0221).

## Where movements come from

| Source | What it has | Terms |
|---|---|---|
| [100STYLE](https://www.ianxmason.com/100style) | One actor walking, hurrying and standing in 100 ways: dragging a leg, limping, drunk, old, stiff, groping in the dark, as a zombie. No fingers. | CC BY 4.0: free for any use, its author credited |
| [Carnegie Mellon's library](https://mocap.cs.cmu.edu) | At least one crawl | To be read: its site did not answer |
| The owner, filmed | Whatever is asked for: the hold, the lunge, falls, getting up | The owner's own; the tool that reads the film must allow commercial use |

## Plan

### 42.1 The butler, as a trial

- **The engine takes walks of several strides,** no two alike, and two walks for one body: one to wander with, one to hurry with, from one to the other without a foot that slips.
- **His walk, his hurry and his stance** are 100STYLE's, put on his bones by a script. He shuffles at 0.6 m/s until he sees or hears her.
- **Judged by the owner** beside today's.

### 42.2 Each their own

The other five, each with a gait and a stance that suit who they were. Two of the same look are never in step.

### 42.3 Down, up, and at her

The crawl, the lunge, the hold, the blow, the falls and getting up, from recordings: the library's if its terms allow it, the owner's otherwise.

### 42.4 Alive under the clip

What no loop has, made by the engine and different for each: breath, a twitch, a head that hangs and catches up, arms with weight, uneven time.

## Questions for the owner

1. **Which gait for whom?** Proposed from films of 42.1.
2. **For 42.3, can the owner be filmed** acting the hold, the crawl and the falls, with one or two cameras?
