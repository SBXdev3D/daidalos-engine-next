# ADR-0192: The sixth playtest: a run that toggles, rain heard from above, the groundskeeper's office furnished, a camera that opens only the doors it goes through, her voice, recorded reloads, no burst at the start, a small aim assist, no jump in the manor

- **Status:** Accepted
- **Date:** 2026-12-05
- **Amends:** ADR-0150 and ADR-0152 (the safe rooms), ADR-0177 (the run, the manor's jump), ADR-0188 (the doors a sequence's camera opens), ADR-0189 (the rain's sound), ADR-0190 (the player's cries and the handgun's reload)

## Context

The project's owner, after the fifth playtest (ADR-0191), on 5 December 2026:

- "I want to be able to have a run on/off option, not only pushing the buton to run"
- "There is a big sound in the garden, check this"
- "The safe room near the kitchen is missing the typewriter model event though i can save here"
- "At the begining, the cinematic that show the first enemy triggers the door next to it, it should not do that"
- "Add feminine voice sound to my character (heavy breathing while running, grunt while beeing hurt, scream when killed etc)."
- "At the very start of the game during the cinematic, I can hear a big sound, that's not normal"
- "See if you can find a better sound for the handgun reloading"
- "Add a small aim assist while using a controller"

And on the same day, playing the branch of this decision:

- "Disable the jump mecanic for the manor"
- "Increase the distance the player must make before triggering the sound heavy breath after a run to 4s"

And, standing since the first playtest: "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What there was:

- **The run** was a button held (ADR-0177): the player ran while it was down.
- **The rain** was heard from two sounds of the level at 1.5 m (ADR-0189): the court's stood in the fountain's basin, whose stone muffled it by some 14 dB through Steam Audio's occlusion, and the mix was set with it so; the garden's stood in the open, at the same volume, and was as much louder: -16 LUFS momentary, against -30 in the court.
- **The groundskeeper's office**, the safe room off the kitchen, was still the grey box's (ADR-0150): a bare block for the typewriter's table, which saves, and one for the item box, with no typewriter on it and no furniture. The linen room above it and the cellar workshop were furnished (ADR-0163, ADR-0164).
- **A sequence's camera** opened every hinged door within 6 m of it (ADR-0188), so that it never looked through a closed one. In the hall's scene the camera comes down beside the dining room's double door to look at the first of the dead, and opened it.
- **The player's voice** was the legacy factory's: one `hurt.wav`, one `die.wav`, a man's, and no breath.
- **The handgun's reload** was the legacy demo's sound, levelled (ADR-0190); the pistol's reload from empty (ADR-0177) played it too.
- **At the start**, a sound in the world played before the level's camera placed the listener was heard from the world's origin. The manor's origin is at its front door: for the frames before the first scene placed the listener, the level's loops (fires, steam, water, the rain) were heard from there, all at once.
- **Aiming** with a gamepad's stick had no help.
- **The jump:** the manor's player jumped as the factory's (ADR-0177, 3.1 m/s up), with the factory's jump and landing sounds, though nothing in the house asks for it.

## Decision

### A run held, toggled or always

`input.run` (`hold`, `toggle`, `always`; the Controls page's "Run", in French too) says how the run button runs (`sandbox::RunMode`, `Runs`):

- **hold**, as before, the default.
- **toggle**: a press runs until the player stops (the move asked for under 0.2 of the stick, `kStillWish`), crouches, or presses it again. The manor's run is on the left stick's click, where a pad's run is usually a toggle.
- **always**: the player runs, and the button held walks.

A run is also only a run while the feet go faster than a walk (`kRunOverWalk`, 1.2 times): pushing at a wall, or sideways where running goes forward, is no run for the breath, the steps' loudness or the view's sway. The manor's first-person view (`FirstPerson.cpp`) reads `Player::running` with that.

### The rain heard from above

Both rain sounds stand 5 m up, over what is in the courts (`RAIN_HEIGHT`, `light_manor.py`), at the volume that keeps the court as loud as it was (`RAIN_VOLUME`, 0.11). The court and the garden are now heard alike.

### The groundskeeper's office furnished

`dress_upper.py` (`groundskeepers_office`) furnishes it as the linen room above it, whose walls are the same: a writing table on the east wall with the typewriter on it, a lit oil lamp, papers and a chair; the item box as a chest on the west wall (`SAVE_CHESTS`, never searched); a runner, a side table by the door with the health on it, key hooks, a tool board, a bucket, a shovel, a small trunk, a coil of rope, shelves, cobwebs and grime. The grey box's blocks are what the game finds, and are no longer drawn. The kennel book lies on the writing table.

### A camera that opens only the doors it goes through

`Scene::CinematicPosition(ahead)` says where a sequence will have the camera `ahead` seconds on, along the same keys. Each frame the rules sample the next 2 s of the camera's way every 0.05 s (`kCameraDoorAhead`, `kCameraDoorStep`), and a hinged door opens only when that way goes through its doorway (`GoesThrough`, `Use.cpp`: the camera is in it, or crosses its line within its width and 0.4 m more). Sliding doors (the factory's) still open within 6 m of the camera. In the hall's scene the dining room's door stays shut; a camera that walks through a door still finds it open.

### Her voice

A game names a folder for the player's voice (`FactoryOptions::voice`; the manor's `Manor/Sounds/Voice`):

- `hurt_1.wav` to `hurt_8.wav`, as many as there are: a wound plays one at random, never the one before.
- `die.wav`: a scream at death.
- `breath_run.wav`: a loop of heavy breathing, only after a run of 4 s (`kBreathAfter`, the owner's second ask): the seconds run count up to it (`Player::runTime`), and from then she is winded, fully 1.5 s later (`Player::winded`, `Wind`). At rest both come back over 6 s, so that a short stop does not start the count over, and the breath fades as she gets it back. The loop's volume follows a smoothstep of `winded` (`Breathe`); it stops at death.

The factory names none and keeps its own `hurt.wav` and `die.wav`, and no breath. The recordings are CC0 from Freesound (`make_recorded_sounds.py`'s `VOICE` and its loops): four grunts and a scream cut from Volonda's "Female Battle Cries v1" and "Girl_Screams_Raw_File", and the breath from MelvinJaepel's "woman run and breath", 5 s looped. Grunts and the scream are at -30 LUFS over their loudest 400 ms, the breath -34 integrated (`LEVELS`).

### No jump in the manor

`FactoryOptions::jumps` (true by default) says whether the player can jump (`Player::mayJump`); the manor's cannot, in first person as in third. Its jump button (Space, the pad's south button) still skips a scene, as the action button does; the Controls page no longer lists it, as it does not list the quick saves. The factory jumps as before.

### Recorded reloads

Both handgun reloads come from serøutōnin//deprivəd's "Browning Hi-Power handgun being reloaded while empty. Full sequence" (CC0): `handgun_reload.wav`, the magazine out and the new one in (1.5 s), and `handgun_reload_empty.wav`, the same with the slide let go at the end (1.86 s), which the pistol plays with its `reload_empty` clip, from its action held open (`WeaponSpec::reloadEmptySound`). Both have the same gain, set so that the louder is at -33 LUFS over its loudest 400 ms, the reloads' level (ADR-0190). The rifle keeps the legacy reload.

### Sounds in the world wait for the listener

A sound with a position played before `SoundWorld::SetListener` was first called waits (`Voice::waits`): the first `SetListener` simulates the waiting sounds from where the listener is, through what stands between, and starts them from their first sample. Sounds everywhere (music, the interface) play at once, as before. Pausing and resuming keep a waiting sound waiting.

`audio.log true` logs each sound as it starts: its file, volume, whether it loops, and where it is and how far from the listener. With `input.script`, it is how the checks below heard what a scene plays.

### A small aim assist

`input.aim_assist`, from 0 to 1 (the Controls page's "Aim assist (gamepad)", 50% by default), helps a pad's aim onto the dead (`HelpAim`, `AimAssist.cpp`; `AimTargets`, `Combat.cpp`):

- **Targets:** every zombie and dog awake and not dying, within 25 m, seen from the eye (a ray reaches its body), at 62% of its breed's height, its chest.
- **Reach:** the target's radius and 0.35 m more, as seen at its distance, between 1.5 and 8 degrees.
- **Friction:** over a target, the sticks turn the view slower, by up to 60% at full strength over its middle (30% at the default).
- **Pull:** while the sticks are pushed, the view is drawn toward the target nearest the middle of the view, up to 0.35 rad/s at full strength and the sticks pushed all the way (10 degrees a second at the default), never past it. The view never moves on its own.
- Only with the weapon out, alive, and only for the sticks: the mouse is never helped.

## Measured

Each in the manor's Release build, by `input.script` with `audio.log true`, filmed where it says so:

- **The hall's scene:** only its own cues are heard at the front door (it opens, slams, is locked); no door of the hall opens.
- **The start:** the level's loops start once the listener is placed, each at its distance from the player (steam 28 m away, water 79 m), none from the origin.
- **The rain**, momentary loudness standing after the opening, median over 10 s: the court -30 LUFS, as it was; the garden -30, where it was -16.
- **The run, toggled**, across the court for 20 m, before the owner's 4 s: 23 steps, all but the first at a run's loudness, and the breath from the second. Between the steps the floor rose from -36 dBFS (the rain) to -22 to -25 once she was winded, 8 to 10 dB under the steps' peaks (-14 to -17). A toggled run pushed against the fountain's rim plays no breath (it did before `kRunOverWalk`).
- **The reloads:** 15 shots, then a pull on the empty pistol plays `handgun_reload_empty.wav`; one more shot and R plays `handgun_reload.wav`.
- **Her voice:** the hall's zombie, left to it, drew six grunts in turn, never one twice in a row, then the scream, in two runs.
- **The breath after 4 s:** the same run with `kBreathAfter`: the run at full speed from 06.2 s on the log's clock, its first step at 05.9 s, the breath's loop from 09.8 s, 3.9 s after it began.
- **No jump:** Space pressed twice while running in the court plays no jump; the build before it jumped at each press. Space pressed through the opening still skips it: the first step 0.4 s after its first thunder, 14.2 s without.
- **Checks:** the Release build; every unit test (the audio tests' parallel flakes passing alone); the GPU scene tests; the 19 smoke tests one by one; clang-tidy with the Linux warnings and the include check on the changed files.

## Consequences

- The run can be toggled or always on; a wall ends a run.
- The rain is heard alike in the court and the garden.
- Every safe room has its typewriter on a table.
- A sequence's camera opens a door only to go through it.
- The manor's player cannot jump; its jump button only skips scenes.
- The manor's heroine breathes when she has run for 4 s, grunts when hurt and screams when she dies; any game can name such a voice.
- The handgun's reloads are recordings, the one from empty with the slide let go.
- Nothing is heard from the world's origin before a level shows.
- A pad's aim is helped a little, the mouse's not at all.
- Tests: the run modes; the breath after 4 s of running and back with rest; the camera's way through a doorway or past it; where a sequence will have the camera; a sound in the world waiting for the listener; the aim's friction, pull and range.

## Alternatives

- **A toggled run that stays on until pressed again, even standing:** a player who stops for a door and walks on would run on without asking; stopping ends it, as in most games that toggle.
- **The garden's sound turned down alone:** the court's was quiet only because the fountain muffled it, so a sound moved over the fountain, or a fountain moved, would have broken it again. From above, both are heard in the open.
- **The camera opening no door at all:** a scene that walks the camera through a doorway would then look through the shut door. Opening only on the way keeps both.
- **Bullet magnetism (shots bent onto a target) or snapping the view on aiming:** both move the shot or the view without the player, which a small help should not; friction and a pull while turning keep the crosshair the player's.
- **A woman's voice synthesized or taken from the factory's:** the owner prefers recordings, and the factory's is a man's.
- **The jump's speed set to nothing in the manor's movement:** the jump and landing sounds would still play, and the third-person view, which keeps the factory's movement, would still jump. A flag on the player stops both.
- **The breath after 4 s of a single run, the count starting over at each stop:** stopping at a door for a second would start it over, and a long run in short pieces would never wind her.
- **The listener placed before the level's sounds start, by each game:** a sound can be played from anywhere before a camera is set; waiting in the sound world fixes it once, for every game.
