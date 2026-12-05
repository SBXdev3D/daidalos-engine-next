# ADR-0190: The mix's loudness: every sound at its reference, each kind by a volume, the mix's gain and a limiter

- **Status:** Accepted
- **Date:** 2026-12-05
- **Amends:** ADR-0019 (the mixer), ADR-0068 (the score's layers), ADR-0189 (sounds as loud by kind)

## Context

The project's owner, playing the fourth playtest's build (ADR-0189), on 5 December 2026: "check the sounds. I think it's too low, I can't here it when I play".

ADR-0189 brought the loops (rain, fire, wind, hums) and its recordings (steps, doors) to two references measured by `loudness.py`: a loop at -23 LUFS integrated, a sound played once at -30 LUFS over its loudest 400 ms. The sounds kept from the legacy factory were left at the levels they came with. Measured in their files, over their loudest 400 ms:

| Sound | LUFS | Peak |
|---|---|---|
| Steps, doors (ADR-0189) | -30 | under -1.4 dBFS |
| Pickups, a jump | -24 to -32 | |
| The bodies' hits, the bullet impacts | -17 to -27 | -1.9 dBFS |
| A zombie's groans and moan, hurt, death | -16 to -25 | |
| The handgun's shot | -12 | 0 dBFS |
| The rifle's shot (the legacy shotgun's) | -4 | 0 dBFS |
| The handgun's reload | -5 | 0 dBFS |

A reload was 25 dB louder than a step. In the game (unnormalized recordings, momentary loudness over 400 ms, the loudest in each second), exploring the manor and the factory sat at -25 to -37 LUFS and a fight at -10 to -14, with samples at 0 dBFS. A volume that made a fight bearable left the rooms, the steps and the doors near silent. Sony's guidance for console games is about -24 LUFS integrated over play (ASWG-R001, -24 LKFS ±2): the rooms were 5 to 10 dB under it.

## Decision

### Every sound at its reference

`level_sounds.py` (the scripts repository) brings the legacy sounds to the references, in place, keeping their format: the shots, the reloads, the weapon change, hurt and death, the zombies' groans and moan, the clicks, the jump and the landing, the ladder, the factory door's motor and the pickups to -30 LUFS at their loudest; the fan and the alarm, loops, to -23 integrated. Running it again changes nothing. `loudness.py` measures a file of several channels as the standard does, adding up its channels.

Left at their own levels: the bodies' hits and the bullet impacts, whose heavy and light variants differ on purpose; the music; the sounds of the filmed tours.

### Each kind by a volume

With the files at one level, the volume the code gives a kind says how loud it is heard. Over the reference, and as heard with the mix's gain (below) near the listener:

| Kind | Volume | dB | Heard at about (LUFS) |
|---|---|---|---|
| The rifle's shot | 2.8 | +9 | -15 |
| The handgun's shot | 2.24 | +7 | -17 |
| Death | 2.5 | +8 | -16 |
| Hurt, a zombie's voice within a few meters | 2.0 | +6 | -18 |
| A wooden door, a motor door (at the door) | 2.0 | +6 | -18 |
| A pickup | 1.0 | 0 | -24 |
| A reload, the weapon changed | 0.8 | -2 | -26 |
| A step, a ladder's rung | 0.7 | -3 | -27 |
| A door's handle or key | 0.7 | -3 | -27 |
| A jump, a landing, a click | 0.5 | -6 | -30 |

The weapons carry their shot's volume (`WeaponSpec::fireVolume`); the others are constants by the code that plays them (`Combat.cpp`, `Factory.cpp`). Steps go from 0.5 to 0.7: at 0.5 they stood as high over a room as its own peaks and were lost in it; the old steps, 10 to 13 dB over it, were too loud.

What stays at its own level takes back 3 dB of the mix's 6, so that it rises less than the rooms it is heard in: the bodies' hits, snaps, rolling and scraping (`kFeedbackVolume`, 0.7, in `Bodies.cpp`), the bullet impacts (0.57, was 0.8) and thunder (0.7 times its distance's volume: -20 LUFS at its nearest). The factory's stingers go from 0.6 to 0.3 (-18 LUFS).

The score's four layers (ADR-0068) at full tension are as loud as a loop at -16 LUFS: at 0.56, with the mix's gain, a fight's score drowned its shots. They play at 0.2 (`kTensionVolume`), about -19 LUFS at full tension. The manor's scenes slam a door at 1.6 (was 2.5).

### The mix's gain

`audio.gain`, in decibels, +6 by default, lifts the whole mix: the application multiplies the engine's volume by it, after the player's volume and in recordings too (`AudioConfig::gain`, `AudioEngine::SetGain`). It is not in the options: the player's volumes lower it. It lets the sounds keep their room to spare in their files, and the mix be as loud as a game is played.

### A limiter

The engine's last stage, in miniaudio's process callback (`ma_engine_config::onProcess`), after the mix and on the device's samples as on a recording's: no sample goes over -2 dBFS (`kLimiterCeiling`), the gain coming down at once and going back over about a tenth of a second. It does not look ahead, so a peak far over the ceiling is shaped a little; the levels are set so that it seldom works. At -2 dBFS, the peaks between samples, which a shot's sharp start makes, stay at about -1 dBTP.

## Measured

The same runs before and after, the mix unnormalized (`+record.normalize false`): in the manor, the front door, the hall's scene, shots and a zombie's attack; in the factory, a walk and five shots; in the front court, the rain and thunder after the opening.

| | Before | After |
|---|---|---|
| Manor, exploring (the door, the hall) | -25 to -34 LUFS | -17 to -28 |
| Manor, the fight | -10 to -14 | -12 to -16 |
| Manor, integrated / loudness range / true peak | -16.4 / 17.1 LU / +0.4 dBTP | -18.5 / 12.3 LU / -1.0 dBTP |
| Factory, walking | -29 to -37 | -21 to -31 |
| Factory, the handgun's shots | -12 | -17 |
| Factory, integrated / range / true peak | -16.4 / 21.7 LU / +0.6 dBTP | -22.6 / 11.4 LU / -2.2 dBTP |
| Court, the rain | -31 to -35 | -25 to -29 |
| Court, thunder | -21 | -18 |

## Consequences

- At the same volume, everything heard while exploring is about 6 dB louder, and a fight about as loud as it was: 10 dB lie between them where 18 did.
- A new sound is made at its reference and given a volume by its kind. A sound made at its own level is heard 6 dB louder than it was.
- `audio.gain` tunes the whole game at once, from the command line or a game's file, without touching a sound.
- A recording, normalized or not, is mixed with the gain and the limiter, as the game sounds.
- Tests: the gain lifts the whole mix; the limiter holds a mix four times too loud under its ceiling, and lets go within half a second.
