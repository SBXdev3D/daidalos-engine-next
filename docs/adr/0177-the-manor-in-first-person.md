# ADR-0177: The manor in first person

- **Status:** Accepted
- **Date:** 2026-12-03
- **Amends:** ADR-0144 and ADR-0145 (the view from behind and its aiming are behind `manor.third_person`), ADR-0051 (a flash is left out of the fog), ADR-0123 (a scripted play is filmed as a sequence is)

## Context

The manor was built seen from behind its investigator (ADR-0144, ADR-0145). Her animation was the weakest part of it, and the plan to raise it (a proposal of nine steps) was dropped by the project's owner on 3 December 2026, who asked instead for:

- a realistic first-person view for the manor, with no hands seen, as in the factory;
- realistic movement: jumping, crouching low, the head's bounce at a walk and at a run;
- whatever the view needs to be of high quality;
- a modern, realistic 9 mm handgun in place of the service pistol;
- the view from behind kept, behind a parameter that is not in the menu.

The factory is already played in first person: its player's entity is the eyes and the camera, its weapons are that entity's children. But its view is a camera on a pole: the eyes do not move with the steps, the body is at its speed at once and falls slowly, and the weapon is fixed to the screen.

## Decision

### The view is the manor's, on hooks of the shared game

As the view from behind did (ADR-0145), the first person sets fields of the factory's `Player`, which the factory's own game leaves at their defaults:

- `view` (`ViewMotion`): what is added to the eyes, as an offset in the space of the way the player faces and as yaw, pitch and roll. `LookAround` applies it, so shots follow it: they go where the eyes look.
- `hold` (`HoldMotion`): what is added to the weapon in hand, in the camera's space, and `aim`, from 0 at the hip to 1 with its sights on the centre of the view. `PlaceWeapons` applies it.
- `movement` (`Movement`): how the body moves, in place of the game's settings.
- `mayRun`, `lookScale`, `stepVolume`.
- `eyeSpring`: the eyes come to a stance's height as by a spring (`SettleEyes`), not at the factory's steady pace. `eyeLag`: what the eyes are still under a stair's step.
- `gait` and `stride`: the steps walked, as a number whose whole part counts the footsteps. The factory's footsteps now sound when it passes a whole number, so a view that reads the same number moves the head in time with the sound.

The motion itself is in `apps/manor/src/FirstPerson.cpp`, as functions of numbers with no scene (`HeadBob`, `StrideAt`, `StepView`), which the unit tests drive, and two systems that feed them: one on the fixed steps after the game's movement, one on the frames after its look and its weapons. What they write is used on the next frame.

### The body

`FirstPersonMovement`, against the factory's Doom pace:

| | The factory | The manor's first person |
|---|---|---|
| Walk | 3.5 m/s | 1.5 m/s |
| Run | 5.95 m/s, any way | 4.35 m/s, forward only: sideways and backwards it is a walk |
| Reaching a speed | at once | 11 m/s², and 14 m/s² to stop |
| In the air | full control | a quarter of it |
| Jump | 3.5 m/s under 7 m/s²: 0.87 m | 3.1 m/s under 9.81 m/s²: 0.49 m |
| Step | 2.45 m | 0.8 m at a walk (two a second), 1.48 m at a run (three a second), shorter crouched |

Crouching is the factory's: the eyes at 0.75 m, the body 0.9 m tall, at 60% of the walk. Steps are quieter crouched and louder at a run.

### The head

- **Steps:** the head is lowest as a foot lands and highest between two, 3 cm of travel at a walk and 6 cm at a run, where it comes down harder and floats longer. It sways over the foot that stands (0.9 to 1.5 cm), leans with the sway and nods after each foot. Crouched it bounces less and sways more. Under 35% of health, every other step drops deeper: a limp.
- **Stance:** a spring takes the eyes between standing and crouching in a third of a second: gently at first, a little past the stance, and back to it.
- **Stairs:** a step moves the feet at once. The eyes stay where they were and catch up at the pace the flight itself climbs under feet at that speed (`StairLag`), so stairs are a slope to the eye and not a row of jolts. Filmed at 60 frames a second, the picture moves by four pixels at most from one frame to the next up the hall's stairs, where it jumped by fourteen.
- **Landing:** a fall of more than 1.5 m/s bends the knees: 5 cm for a jump, up to 20 cm for a long fall, and the eyes dip with it. A jump pushes off.
- **Leaning:** into a step to the side (0.6°), forward as the pace picks up and into a run, back as it stops.
- **Breath:** slow at rest, short and deep after eight seconds of running or badly hurt.
- **Blows:** the head is knocked away from the side the blow came from. Dying, it goes over to that side.
- **`view.camera_shake`,** the option the menu already has, scales all of it but the stance and the stairs, which tell where the body is. At zero, half of a landing's dip stays for the same reason.

### The weapon

- **At the hip** it is carried, not fixed to the screen: it trails a turn of the view by up to 3° and catches up, swings with the steps, floats up in a fall and comes down with the landing, breathes, and is twisted in the hand by each shot, never twice the same way.
- **At a run** it is carried low across the body, muzzle down. It cannot fire from there: holding fire stops the run, the weapon comes up, and it fires.
- **A wall** within 62 cm of the eyes pushes it back and up, so its barrel does not go through, and takes it off the eye. Only walls and doors do: not what is shot at, nor what a shot would push.
- **Aiming** (right mouse button, left shoulder or left trigger) raises it to the eye in a quarter of a second: its rear sight on the centre of the view, its barrel along it, so its own sights are the reticle. The view is drawn in 1.2 times (`scene::Camera::zoom`, new), the turn of the view slowed as much, the walk slowed to 60%, and no run.
- **A reload** is done where it is seen: the weapon comes up in front of the eyes, its muzzle up and its grip turned in, so the magazine is seen leaving and the next going in. The game's own reload takes the weapon down out of view.
- **Spread:** 1.5 times the weapon's at the hip, more moving and in the air. On the eye it tightens to 0.22 times over 0.7 s held still; a step, a turn of the view or a shot opens it again.
- **The reticle** is a dot and four ticks, apart by the spread, at the hip only.
- A weapon's `sight`, `eyeRelief`, `port` and `puffs` are in its `WeaponSpec`; the muzzle's flash and smoke and the cases now leave from where the weapon is this frame. The handgun is held 44 cm from the eye.
- **Smoke and flash:** the handgun's shot no longer leaves the white puff of the old pistol, which stood as a bright ball over the sights for two seconds: smokeless rounds give a thin wisp from the barrel (the barrel's smoke, as before) and no cloud. The rifle keeps its puffs.
- **The flash and the fog:** the shot's light is half a meter in front of the eyes, and the fog's history (ADR-0051) held its twentieth of a second as a third of a second of white haze over the sights. A light can now be a `flash` (`scene::Light::flash`, a flag in the renderer's light map), which the fog leaves out; the room is still lit by it. The first person sets it on the player's flash; the factory's is as it was.

### The handgun

A compact 9 mm pistol of the project's own design and of no make: a polymer frame with a rail, a steel slide with serrations and an ejection port, three-dot sights that glow faintly, a magazine of fifteen. `daidalos-engine-next-scripts/make_pistol.py` builds it in Blender from numbers (16,400 triangles), bakes its textures (2048 px) and writes its clips into the glTF:

- `fire`: the slide goes back 4 cm and returns, the barrel tilts, the trigger resets;
- `empty`: on the last round the slide stays back, held by its stop;
- `reload` and `reload_empty`: the magazine drops out of the grip and another goes in; from empty the slide is then let go.

Its slide, barrel, trigger, slide stop and magazine are nodes of their own, and the engine's animator plays the clips on them. It replaces the service pistol in both games: the factory's and the manor's weapon table is one. The magazine goes from 12 to 15 (`kHandgunMagazine`); a box of rounds is still 12.

### The view from behind

`manor.third_person true` (not in the menu, read at startup) plays the manor as before: ADR-0144's camera and ADR-0145's aiming, with the new pistol in her hand. The control that swaps the camera's shoulder shows in the options only then.

### Cutscenes

No body is drawn, so a cutscene's camera sees no investigator. The weapon is hidden while a cutscene has the camera. When one ends within 6 m of the eyes, the view comes back to them from its last picture over about a second, not by a cut: the arrival ends by gliding down into her eyes.

### Scripted input

Nothing above can be seen without input, and input must not be faked at the system's level on a machine in use. `input.script <file>` plays timed lines as the player's input while a scene plays:

    1.0 down W
    3.5 tap Space
    4.0 look 600 -80 0.5

The events are made inside the program and enter where the window's own do. The script's clock runs while a scene plays: not behind the loading screen, in a pause or in a cutscene. With `record.directory`, the game films the script's play and quits at its end, as it films a sequence (ADR-0123); `input.script_quit true` quits there without a film, which is how the smoke test `manor.smoke.moves` plays every move in the test room under the validation layers. `manor.smoke.third-person` keeps the view from behind running.

## Consequences

- **The manor is played in first person by default.** Saves, items, doors, monsters and balance are unchanged.
- **The factory** keeps its pace and its fixed view; it gets the new pistol, its magazine of fifteen, footsteps counted by the gait at the same 2.45 m, and the weapon's flash and cases from where the weapon is.
- **No body:** the player casts no shadow and shows in no mirror, as in the factory.
- **Crawling** is the crouch: there is no prone stance.
- **The rifle** is raised to the eye by its scope's place; its scope is not looked through.
- **Balance (ADR-0167)** counts with a magazine of fifteen.

## Alternatives considered

- **Better third-person animation:** the dropped proposal.
- **A handgun from a free library:** Poly Haven's 522 models hold two firearms, both of the last century. Building one keeps the licence the repository's and gives it the moving parts wanted.
- **Hands on the weapon:** asked not to be there; they would need the animation work that was dropped.
- **Shooting from the muzzle along the barrel:** the weapon's sway would then move the shots. They go from the eyes to the centre of the view, which the head's motion moves, as in the genre.
- **Injecting keys with the system's API to film the view:** not on a machine its owner may be using.
