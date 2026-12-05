# ADR-0191: The fifth playtest: the main menu over a picture, every sound recorded, candles that light no fog, the weapon held until the first of the dead

- **Status:** Accepted
- **Date:** 2026-12-05
- **Amends:** ADR-0051 (the lights the fog takes), ADR-0067, ADR-0122, ADR-0125, ADR-0126, ADR-0131, ADR-0158 and ADR-0163 (the synthesized sounds), ADR-0068 (the lamps' hum), ADR-0167 and ADR-0189 (the level behind the menu), ADR-0187 (the candle), ADR-0188 (the weapon put away)

## Context

The project's owner, after the fourth playtest (ADR-0189, ADR-0190), on 5 December 2026:

- "Don't load the level on the main menu, use a beautifull fixed image"
- "Replace the remaning synthesized sound with real ones."
- "Candle : i don't want them to generate fog, haze or smoke"
- "Prevent the player from getting the gun out at the entrance of the manor, only after the first enemy shown"

And, standing since the first playtest: "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What there was:

- **The main menu** stood over the first level, built behind it and paused (ADR-0167, ADR-0189). In the manor, the menu showed some 30 s after the game started, once the level was built, with 2.9 GB of video memory taken.
- **Sounds:** the steps and the wooden doors were recordings (ADR-0189). The other 104 files the games play, besides the music and the legacy factory's own, were synthesized by five scripts: the rooms' loops (rain, fire, wind, a hum, steam, a cold vent, water, flies; in the manor a dripping tap and a music box that ran down), the cues (three thunders, an explosion, a zap), where shots land (18), what loose things play as they hit, roll, scrape and snap (70); and the fluorescent tubes' buzz, made with the score (`Music/hum.wav`).
- **Candles:** each flame is a light of a candela (ADR-0187) and, as every light, lit the volumetric fog (ADR-0051). In the manor's haze each candle stood in a glowing ball of air, and a room of them looked full of smoke.
- **The weapon** was put away at the start (ADR-0188) and came up when the first zombie hunted, but the player could draw it at any time before: by aiming, the trigger, a weapon's key or the inventory.

## Decision

### The main menu over a picture

A game names a picture (`GameIdentity::menuPicture`): `Manor/UI/menu.jpg`, `Factory/UI/menu.jpg`. When the game starts on its menu (`Shell::Start`), with no sequence of its own to play and nothing the rules play before it (`Rules::PlaysBeforeMenu`, the factory's tour), no level is built: the brightness and the main menu stand over the picture, drawn over the whole screen as a print fills a frame (`game::CoverSource`, `DrawPicture`), its sides or its top and bottom cut to the screen's shape. Nothing is heard behind it, as before.

A new game, Continue or a save loaded builds the level from there, behind the loading screen (`BeginRestart`, a fresh scene), and opens it as before. Back in the menu during a game, the menu stands over the paused game, as it did. `<prefix>.new_game` begins from the picture too; `manor.smoke.menu` starts the manor on its menu and begins a hard game from it, with validation on.

The pictures are frames of the games themselves, filmed by `make_menu_pictures.py` (the scripts repository): a camera held still for 9 s on Ultra at 2560x1440, so that the histories settle, a late frame written as a JPEG (about 650 KB each). The manor's is the front court from its left, low: the fountain, a statue, the lit porch under its pediment, the rain. The factory's is the big room under its open roof. `--try` films every candidate view with a contact sheet to choose from. A start screen is filmed when `record.directory` says where, so that it can be looked at without a screen capture.

### Every sound recorded

`make_recorded_sounds.py` (the scripts repository, ADR-0189) cuts all 104 from recordings on [Freesound](https://freesound.org), each under CC0 1.0: 81 sounds played once and 23 loops, from 57 more sources (77 in all). `assets/Factory/Sounds/RECORDINGS.md` lists each with its author and page; `assets/Factory/LICENSE.md` says which files they are.

| Sounds | From |
|---|---|
| The rooms' loops | rain on roof tiles, a fireplace, wind heard indoors, a boiler room, two takes of a gas leak (steam, the cold vent), water lapping on a lake's shore, flies, drops into a bucket |
| The lamps' buzz | a fluorescent tube's hum, now `Ambience/lamp.wav` (`make_music.py` no longer makes it; the score's files are unchanged) |
| The nursery's music box | a music box that slows down and stops; 2.5 s of silence, then it plays again, as the synthesized one ran down (ADR-0163) |
| Thunder, the explosion, the zap | three strikes from their crack, a cluster of distant explosions from its first blast, electric sparks |
| Where shots land | a rock smashed on stone, a bullet's foley on metal, tiles smashed, a bottle and two bulbs breaking, an axe and a hammer into wood, a bullet's foley in flesh |
| Loose things that hit, light and heavy | a wrench and a pipe on concrete, a hard thing on wood and planks dropped, glass knocked and dropped, a bottle and a bucket, a backpack and a duffel bag, a ball's bounces, small stones and a brick and a rock smashed, ceramics knocked, a body falling |
| Rolling and scraping | a bottle, a barrel, a cart's wheels, a tire, rocks tumbling; a cinder block, a pipe, a plank, a plastic chair, a thing on carpet, a body dragged |
| A joint that breaks | a branch, a can's tab, a plastic clip, a rag torn |

Each replaces the synthesized file of the same name, as loud as it was (`LEVELS`: loops integrated, sounds played once over their loudest 400 ms), so that the mix ADR-0190 tuned stays as it was. A loop's last half second is faded into its first at equal power, its length moved by up to 20 ms to where what follows it is most like its start, so that a hum's tones meet in phase. Recorded hits are sharper than synthesized ones: as loud over 400 ms, their first milliseconds went 6 to 14 dB over full scale. Their peaks are brought under -1 dBFS (the gain comes down 2 ms ahead of a peak and goes back over 20 ms), by 12 dB at most for a sound played once and 15 dB for a loop's rare pops. Where the loudness is all in the attack that leaves a few under their level: a ball's heavy bounces (3.6 to 4.7 dB), the zap (3.7 dB, heard only in the effects tour), the rocks tumbling (5.9 dB), three others by 1 to 2 dB. A rock thrown at wood, chosen first for wood, was a click too short to be as loud as the rest, and an axe and a hammer replaced it.

The four synthesis scripts are deleted from the scripts repository, so that none can write over a recording; their history stays in it. The music is still synthesized: the factory's score and stingers, the manor's safe room.

### Candles that light no fog

A light can leave the fog out: `renderer::Light::fog`, true by default, from an effect file's light (`"fog": false`, `scene::EmitterLight::fog`, the editor's effect panel "Lights the fog"). The candle's effect says so; it still lights the room and casts its shadows. A light that leaves the fog out has a weight of nothing in the fog's light table (`FogSourceWeight`'s, ADR-0051), so the fog never takes it as a candidate and its candidates go to the lights that light it; its flag in the light map (`kLightOutOfFog`, which was `kLightFlash`, a shot's flash being the other light the fog leaves out) gives it no light in the fog when no light lights the fog and the table draws every light alike. A shot's flash, which the flag alone left out, no longer takes the fog's candidates either.

### The weapon held until the first of the dead

`Player::weaponHeld`: the weapon put away is held there. A new game starts held where it starts put away (`FactoryOptions::startHolstered`: the manor). Every way of drawing goes through `DrawWeapon`: aiming, the trigger, a weapon's key, the inventory; while held it stays put away, and the player says why for 2.5 s: "Not here. Not until I need it." (`message.weapon_held`, in French too). `FreeWeapon` lets it go and draws it: the first zombie that hunts the player, or a sequence's `draw` event (the hall's scene, as the first of the dead gets up, ADR-0188). A save keeps it held (`player.weapon_held`); a save made before this holds a weapon put away.

## Measured

- **The menu:** the manor's main menu shows 1.6 s after the game starts, where it showed with the level, some 30 s after. The level is built in about 30 s when a game begins, behind the loading screen.
- **The mix:** the manor's opening, a new game from the menu, filmed twice with the mix unnormalized (`+record.normalize false`), once with the room sounds of the fourth playtest and once with the recordings, the player then standing in the front court in the rain while lightning strikes. Momentary loudness (400 ms):

| | Synthesized | Recorded |
|---|---|---|
| The rain, median over 10 s | -30 to -33 LUFS | -30 to -32 |
| Thunder, at its loudest | -18 | -18 |
| Integrated, after the arrival / loudness range | -26.8 / 12.2 LU | -25.9 / 11.5 LU |

  The recorded thunder rolls longer, which lifts the median of the seconds it is in; the rest is within a decibel.
- **Checks:** the Release and shipping builds; every unit test (the audio tests' parallel flakes passing alone); the 19 smoke tests one by one, `manor.smoke.first` (the hall's scene draws the weapon) and `manor.smoke.menu` among them; clang-tidy with the Linux warnings and the include check on the changed files.

## Consequences

- The game shows its menu at once; the level is built only for a game.
- Everything the games play is a recording, but the music and the legacy factory's own sounds. The files sound different, and as loud as before; the levels' volumes stand.
- A light can light the room and not the air; a room of candles has a clean fog.
- The player cannot draw before the game allows it; it says so.
- Tests: a picture's crop for 16:9, 16:10 and ultrawide screens; the fog flag parsed and passed to the renderer's light; a weapon held stays put away until freed, then comes up; `manor.smoke.menu`.

## Alternatives

- **A level playing behind the menu, or a film:** what the owner asked to be gone is the level's time and memory before anything is played; a film would also have to be made for each game.
- **Lower limits on the hits' peaks (6 dB):** the wooden impacts and several hits were 3 to 8 dB under their level. 12 dB with a fast release is how game hits are mixed. Where that is not enough, another source was found (wood) or the shortfall was kept (a ball's bounce is short).
- **The candles' halos made smaller rather than gone:** the owner asked for none; a factor on a light's share of the fog would leave a halo in thick fog.
- **Holding the weapon by blocking keys in the manor's code:** the factory's rules are the game logic both games share; holding it there keeps it for any game that starts with the weapon put away.
