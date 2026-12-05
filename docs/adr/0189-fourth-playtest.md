# ADR-0189: The fourth playtest: recorded wooden doors and footsteps, sounds as loud by kind, no stinger when a zombie hunts, no level heard behind the menu, a flashlight left on

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0067 (footsteps by surface), ADR-0068 (stingers), ADR-0122 and ADR-0163 (the room sounds' levels), ADR-0166 and ADR-0188 (the hall's scene), ADR-0165 (the chapel's scenes), ADR-0170 (doors on hinges)

## Context

The project's owner, after the third playtest (ADR-0188), on 4 December 2026:

- "some sounds do not match the game feel. Find and download other sounds for: Doors, i want real wood door sounds; Steps, the one used are low quality, too loud; The big sound when an enemy sees me ? Remove it. => I want realistic sounds, and prefer you to find high quality free sound instead of creating ones."
- "I could not see the flashlight because if was in the dark. Turn it on on the table so we can see it"
- "Sound equalization: ambient sounds should have a volume close to each other. For example, the steps are too loud."
- "Bug ? I can hear the rain sound quite loudly while starting the game, there should not be level sound in the main menu."

And, standing since the first playtest: "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What there was:

- **Footsteps** were synthesized (`make_surface_sounds.py`, ADR-0067): a thump and filtered noise per surface, played over the legacy demo's footstep. Concrete, metal, wood, tile and water had steps; every other surface sounded as concrete.
- **Doors** all sounded alike: the legacy factory's motor starting (`door_start.wav`) and stopping (`door_stop.wav`), whether they rose, slid or swung on hinges. A locked door was silent when tried.
- **A zombie that started hunting** played one of two stingers (ADR-0068), at most one every 25 s. The hall's scene, the conservatory's window and the boss's waking each played one too.
- **The room sounds** were each normalized to a peak, so that their loudness ran from -21 LUFS (fire) to -12 LUFS (cryo). A level's volume for one said little about how loud it was heard.
- **A level's sounds** started as the level was built, a few seconds before the menu paused the scene: the manor's rain was heard over the main menu.
- **The flashlight** lay on the hall's east table (ADR-0188), dark in a dark hall.

Measured in the game (momentary loudness, 400 ms, the mix unnormalized): in the hall the rain and the fire were -28 LUFS, walking -25 to -28; in the wood gallery and the court the room was -33 to -34, walking -26 to -27. The steps were about 7 dB over a quiet room. Thunder reached -17.

## Decision

### Recordings, CC0

The steps and the doors are recordings from [Freesound](https://freesound.org), every one under CC0 1.0: nothing in them asks for credit or limits how the files go round, which a public repository needs. CC BY was allowed if credited; none was needed. `make_recorded_sounds.py` (the scripts repository) downloads each one's high-quality preview once (Ogg Vorbis, about 200 kbps, at the recording's rate; the originals need an account), and cuts it into 48 kHz mono files. `assets/Factory/Sounds/RECORDINGS.md` lists each source with its author and page, the factory's `LICENSE.md` points to it, and the credits thank Freesound's recordists by name.

- **Steps:** a walk in boots per surface, its loudest steps found by their level (the loudest moment within 0.3 s either side, 25 dB over the recording's quiet), each cut from just before its attack to before the next, 0.45 s at most. Wood (an old house's creaking floor), stone, concrete, gravel, cloth (carpet), metal and water, six of each but gravel's four.
- **A wooden door on hinges:** one studio set of a squeaky wooden door (CastIronCarousel), and two locks. Three openings, cut from the latch; four closings, cut so that the leaf meets the frame 1 s in, as the game's leaf does (`kDoorRise / kDoorSpeed`); four tries of a locked handle; two keys turning; a slam.

### Sounds as loud by kind

`loudness.py` (the scripts repository) measures loudness as ITU-R BS.1770-4 and EBU R128 do: K-weighted, in 400 ms blocks. Every script that writes a game's sounds brings them to one level by kind:

- **a loop** (rain, fire, wind, a hum, steam, water, drips, the music box) to an integrated -23 LUFS;
- **a sound played once** (a step, a door) to -30 LUFS over its loudest 400 ms. A step lands in a few tens of milliseconds: at -23 its peak would clip.
- **thunder** to -23 LUFS over its loudest 400 ms, a loop's level.

The sounds kept from the legacy factory (the shots, the cries, the pickups) were left at their own levels: ADR-0190 brings them to the references, gives each kind its volume and lifts the mix.

Only the gain changed: the synthesized loops come out of their scripts as before, scaled (rain 6 dB down, steam 8, cryo 11, fire 2). A level's volume for a room sound now says how loud it is heard: rain at 0.8 is rain at 0.8, whatever the file.

In the manor, levelled so, the fires stood out of the rooms: every fireplace is at 0.35 (the hall's was 0.5, the drawing room's 0.7, the east rooms' 0.4), the bedroom's small grate at 0.25 and the cellar's boiler at 0.7, as before. The rain over the front court is heard whole within 12 m of its middle, at 1.0 (6 m, 0.8), and the garden's within 10 m (7 m).

### Footsteps

- A step plays the recorded step of the surface underfoot, never the same one twice in a row, at `kStepVolume` (0.5) times the pace's (`Player::stepVolume`). The legacy footstep under it is gone.
- Tile, ceramic, plaster, brick and glass sound as stone (`StepSurface`); what has no steps of its own (plastic, rubber) as concrete, as before.
- `make_surface_sounds.py` writes the impacts only. It still draws the old steps' dice, so that the impacts stay the same files.

### Doors

The shared rules hear a door by what it is: a leaf on hinges (`swing`) as wood, a door that rises or slides by its motor, as before. Only the manor has leaves on hinges; the factory's doors are unchanged.

- **Opening** plays a recorded opening; **closing** a recorded closing, whose leaf meets the frame as it does. Neither plays the motor's stop.
- **Tried while locked or held shut**, by hand, its handle rattles (`caption.door_locked`).
- **Opened by its key**, the key turns first (`caption.door_unlock`): the leaf waits `kKeyTurnSeconds` (1 s, `Door::wait`) and opens with its sound then.
- Opening and closing at `kHingedDoorVolume` (2.0): a creak and a thud spread over a second or two, as loud as the motor's sounds were. The handle and the key at `kDoorHandleVolume` (0.7): short and sharp, they stand out at far less.

The scenes use the same recordings (`manor_story.py`, `make_manor_greybox.py`): the front door's latch and hinges (1.6), its slam (2.5) and its bolt (1.2); the chapel's lock giving, its slam and bolt, and its bolt sliding back when the master dies. The slam is the scene's loudest moment, the bolt from the other side clearly under it.

### No stinger when a zombie hunts

A zombie that starts hunting plays nothing more: it is heard by its own sounds, and the score's layers rise with the danger (ADR-0068). A sequence's `stinger` event still plays one. The manor's scenes no longer ask for one: the hall's, the conservatory's window and the boss's waking. The factory's scripted scares keep theirs.

### No level heard behind the menu

- **The engine:** `SoundWorld::Play` while paused keeps a loop paused, to start when the pause ends, and drops a sound played once, as it did.
- **The shell:** a level is paused from the moment its scene is made, before it is built (`Shell`, `OnLevelLoaded`). The menu, or the game going on, lets it go. A level built again (a new game on another difficulty, a save gone on with, a restart) is given to `Application::SetScene` during a frame and is the current scene only from the next one: the shell lets it go once `Application::ScenePending` is false, or it would let the old scene go and leave the new one paused, its opening frozen. `manor.smoke.new-game` now plays a short input script, whose clock runs only while the game does, to its end.

### A flashlight left on

A flashlight lying in a level shines (shared rules): a spot light from its lens, the player's own beam (its candela, cone, profile and lens), a child of the pickup's entity, gone with it when it is taken. It moves as far as the radiance cache is concerned (ADR-0137), so that it goes out at once. A flashlight put away in furniture (ADR-0182) does not shine. The lens is the vintage flashlight's, which both games lay (`kLyingFlashlightLens`).

The hall's lay with its lens to the east wall, half a metre off, which took its light. It is turned on its table to face the front door and a little into the hall (`make_manor_greybox.py`): from the hall its lens glows in the haze, and its beam lights the curtain by the window and a pool of the floor.

## Consequences

- Every door, step and room sound of the manor changed its level. Measured as before, the same walks:

| | Before | After |
|---|---|---|
| Hall, standing | -28.3 LUFS | -31.3 |
| Front court, standing | -34.4 | -34.9 |
| Steps, their loudest 50 ms over the room's | +10 to +13 dB | +5 to +6, as high as the room's own peaks (the hall's fire, the rain); clear in the court, where the rain is even |
| Thunder, at its loudest | -17 | -23 |
| A wooden door, in the hall | the motor | its latch 10 dB over the room, its thud 14 |
| The hall's slam | (a heavy blow) | -19.5 at its loudest, -11 over 20 ms |

- The rooms are within 4 dB of each other, where they were 6 apart.
- 14 door files and 40 step files are recordings, 3.5 MB as WAV. The tile steps are gone.
- The stingers are heard only where a scene asks; the factory's scripted ones remain.
- A level built behind a loading screen is silent until it is shown; the factory's too.
- The hall's flashlight is seen from the door: its beam lies across the table and on the wall.

## Alternatives considered

- **Synthesizing better steps and doors:** the owner asked for recordings.
- **Original files rather than previews:** they need a Freesound account, and the previews at 200 kbps are clean enough for sounds this short and this quiet.
- **Lowering the levels' volumes one by one,** rather than making the files as loud: every later level would have the same guesswork.
- **Unlocking a door without opening it,** a second press to open: a change to how doors play, which the owner did not ask for.
- **A light in the flashlight's model,** as an emissive lens: it would glow, and light nothing round it.
