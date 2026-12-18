# Proposal: the manor's feel, the house as the villain

*2026-12-06. Accepted on 2026-12-06, not started (the owner will say when). The owner finds the manor's feel "average" and asked for proposals on four points:*

- *Feeling that you are her, not only playing her.*
- *Being immersed in the manor.*
- *The manor as its own entity, the story's villain.*
- *A dark, unsettling, scary colour and mood.*

*The owner's answers to the first proposal:*

- *The order below is the one I recommended.*
- *There is no way to record a voice now, so her voice is generated (ElevenLabs or similar), by the owner.*
- *Doors stay RE style, on the action button, but her body can push an unlatched door open.*
- *The HUD goes completely.*
- *No safe room is ever betrayed: safe rooms stay safe.*
- *The plan is approved as written, the aim reticle kept while aiming. The steps stop for the owner's review after 31.4 and after 31.6.*

*Sizes are guesses from reading the code.*

## Why it feels average

1. **Parts of the factory game still show.**
   - The HUD shows health %, armour % and a battery bar.
   - Her lines are subtitles only.
   - The factory's tension score plays, and its old demo track may play under it (to check).
   - Searching furniture is a knock and a line of text.
   - In mirrors the pistol floats in the air with no body.
2. **The house does nothing.** Apart from five one-shot triggers the manor never acts. The sequence system's `circuit`, `light`, `music` and `stinger` cues are never used in it.
3. **The mood was never set.** The post-process runs on the engine's defaults, with no colour grading. Gold damask, red velvet and warm candles read as faded luxury, not as something wrong.

## What the research says

Sources are listed at the end.

- **Resident Evil Requiem.** Previews single out Grace's ragged breathing, muttering, gasps and sobs. The director keeps her trips and stumbles to third person, because in first person they cause motion sickness: fear in first person is shown through sound, hands and light, not through the camera. Its zombies repeat their old routines, "almost human". It varies the tempo of fear so that players never grow numb.
- **Resident Evil 7 and Village.** RE7's house is small but deep. In both games each area or family member owns one kind of dread.
- **Frictional (Amnesia, SOMA).** Horror lives in gaps of knowledge: keep the numbers vague. SOMA worked better once its hero reacted. Scares are seasoning, and less is more.
- **Alien: Isolation.** A director that knows where you are, a menace value that forces rest periods, and a threat that is never predictable.
- **Left 4 Dead.** A director that cycles build-up, peak and relax.
- **P.T. and Layers of Fear.** The same space is different on each pass, and it changes while you look away. Critics warn that changing the floor plan erases the sense of place.
- **Dead Space.** Information belongs in the world; there is no HUD.

## The rules this plan keeps

- **The house never changes the floor plan, the locks or the keys.** The map and the RE key loop must stay true. The house moves small things.
- **No more jump scares.** The house works through small changes and sounds, with rest periods.
- **No camera stumbles, trips or shakes for fear.** Fear is heard, and seen in her hands and her light.
- **Safe rooms stay safe** (the owner's answer).
- **Improvements go into the shared game library where they can.** The house director and the grading are engine or `apps/game` code; the factory may use them later.

## Plan: Phase 31

Each step is one branch and one pull request with its ADR, unit tests, screenshots or a recording, the full test run and the shipping build. The ADR numbers are given in order, from ADR-0193.

### 31.1 Nothing on screen but the house (ADR-0193)

- **The HUD goes in the manor:** health, armour, ammo, the battery bar and the hit edges. The factory keeps its HUD (a game option).
- **Armour leaves the manor**: no pickups and no icon.
- **Her state is heard and seen:**
  - breathing, the limp and her grunts, as now, made clearer by step;
  - the inventory shows her as Fine, Caution or Danger, as RE1 did, with no number;
  - the hit flash stays as a short darkening and muffle, without the blood edges.
- **Ammo** shows only in the inventory. She says when she loads her last magazine (31.7).
- **The flashlight's battery** is heard and seen in the beam: it dims, buzzes and stutters, as now.
- **The prompts** become a small glyph at the thing (a hand, an eye, a key), not "[E] Take: …" text.
- **I'm assuming the aim reticle stays, only while aiming.** It is the one thing the game needs on screen. If the owner wants it gone too, aiming relies on the sights.
- **The factory's music leaves the manor** if it plays there (to check).

**Size:** small. About 600 lines.

### 31.2 The house's mind (ADR-0194)

The house director, in `apps/game`, modelled on Alien: Isolation's.

- **Her fear** is one value from 0 to 1. It rises with:
  - nearby enemies, seen or heard;
  - darkness;
  - wounds;
  - sudden sounds.

  It falls slowly in light and in safe rooms. 31.7 drives her body from it.
- **The house's mood:** dormant, watching, awake, hostile. Story progress, time since the last event, her noise and her fear move it.
- **A menace budget** with rest periods. After a peak the house goes quiet for a while, so its events never become background noise.
- **Unseen checks.** An event fires only when its place is out of view: outside the view cone and behind walls (a ray check). Some events, such as footsteps above or bells, are heard and need no check.
- **Each event fires at most once a visit**, never twice in a row in the same room, and every event has its own cooldown.
- **For checking:** a debug overlay shows the mood, the budget and each event's last firing, and every firing is logged.
- **Tests** on the mood machine, the budget, the rest periods and the unseen check.

**Size:** medium. About 1,500 lines.

### 31.3 What the house does (ADR-0195)

The event library, placed in the level as `house` entities from the editor, with the room, the mood each needs and its weight. The list is given in Appendix A.

- **The house breathes.**
  - Each room has its own room tone.
  - A slow, low swell runs through the whole house's ambience.
  - Drafts in time with it move the curtains and make the flames dip.
  - It exhales when a door slams.
- **The house settles:** wood ticks, pipes knock, a floorboard creaks above. These are recorded CC0 sounds, placed in 3D.
- **Silence is used.** The tension score is lowered and pauses. In the quiet parts only the house is heard.
- **Wiring the existing cues:** circuits that die and flicker back, using the `circuit` cue and ADR-0183's circuits.

**Size:** medium–large. About 1,500 lines of code plus the sounds and the placing in 30 rooms.

### 31.4 Revisits, and the house's servants (ADR-0196)

- **The hall is never the same twice.** It is staged by progress, about six stages. Examples:
  - a chair turned toward the stairs;
  - a portrait turned to the wall;
  - wet footprints from the front door to the stairs;
  - the table set for one;
  - the clock stopped at nine;
  - the front door's bolt drawn and back.

  Two or three other rooms on the main route get two stages each.
- **The house sends the dead.**
  - When the house is awake, the director moves a zombie that is out of sight toward the room she is heading to, through rooms she can't see.
  - Dogs howl in the kennels when it wakes.
- **The front door slam becomes the house's first act**: its breath is heard just before it, and the lights dip after.

**Size:** medium. About 1,000 lines plus the staging.

**Review: the owner plays the house** after 31.4, before the colour work.

### 31.5 Colour grading (ADR-0197)

- **A 3D colour table (LUT)** in the post-process after the tonemap, for SDR and HDR10.
- **One grade per zone**, blended by where the camera is, over about a metre at doorways.
- **The house's mood shifts the grade:** less colour and a colder tint when it is awake.
- **A compare tool.** Screenshots from fixed viewpoints, before and after, side by side. The `--compare` mode of the texture tool shows how.
- **The grain, vignette and black level are tuned for the manor**, not left on the engine's defaults.
- **Tests** on the table, the blend and the HDR path.

**Size:** medium. About 1,200 lines.

### 31.6 The manor's palette (ADR-0198)

A content pass, wing by wing.

- **The house is cold; only flames are warm.**
  - The base is a desaturated grey-green: damp, mould, old varnish.
  - Shadows lean to a cold green-black, not neutral.
  - Warm light becomes the one thing she wants to reach, and also a lure.
- **Faded materials:** gold turns to dull brass, red velvet to oxblood brown, whites to a nicotine yellow, and wallpaper gets water stains.
- **The house's own colour:** a deep, bruised red, used rarely: a door, a stain, the light at the end of a corridor. When it shows, the house is near.
- **One kind of dread per wing:**

  | Wing | Dread | Light and colour |
  |---|---|---|
  | Hall and front | grandeur gone wrong | oxblood and black, candle pools |
  | Servants' wing (kitchen, pantry, corridor, office) | grime | sick yellow bulbs, grease |
  | Upper floor (gallery, bedroom, bath, nursery, linen) | illness | pale and washed out, cold light |
  | Cellars (wine, boiler, workshop) | rot | green and wet |
  | Chapel, tunnel, boathouse | the house's heart | cold blue-black and the bruised red |

**Review: the owner looks on the HDR display** before it is merged.

**Size:** large in content: materials and lights in 30 rooms through the content scripts.

### 31.7 Her

- **Her breathing follows her fear**, in layers: calm, uneasy, afraid, panicked.
  - She holds her breath when crouched near an enemy, and lets it out after.
  - She gasps at a sudden sound.
- **A heartbeat in her body** when afraid. It replaces the score's synthesized heartbeat layer.
- **The flashlight beam trembles a little** with fear. The camera doesn't.
- **Sound from her body:** clothes rustling with speed, the flashlight rattling at a run, the keys she carries jingling.
- **Her voice reacts to events.** The line list is in Appendix B, about 60 lines in several takes.
  - **Who makes it:** the owner generates the lines; I give the script, the voice prompt and the file names.
  - **What is triggered by what:** a door slams, she hears something, she finds a body, her last magazine, she is hurt, a key, a house event, a long silence.
  - Each line has a cooldown, and she never speaks over danger.
- **Breaths, gasps and sobs:** generated with her voice if they come out well, otherwise recorded CC0 ones.
- **Scene lines are voiced too**, not only subtitled.

**Size:** medium. About 1,200 lines plus the voice.

### 31.8 Her hands, and her body against doors

- **Her left hand holds the flashlight in view**, as Requiem's lighter is held. It lowers to support the pistol when aiming, as now.
- **Her hand reaches** for items she takes, and for door handles.
- **Searching opens things.** Drawers slide, doors of cupboards and wardrobes swing, and her hand goes in.
- **Pushing doors with her body.**
  - Walking into an unlatched door pushes it open, with weight: slowly when she walks, a bang at a run.
  - A bang is a noise the dead hear.
  - Latched and locked doors still need the button and the key.
- **The animation** is built the way the pistol's arms are (ADR-0178): posed in Blender by script. This extends that trial, as the owner wanted.

**Size:** medium–large. About 1,500 lines, the clips and the furniture parts.

*Merged with 36.6 (`engine-systems.md`) in `docs/ROADMAP.md`: things held while the action button is held (drawers pulled, doors pushed ajar, levers), through a joint to the held body; heavy things pushed slowly; a level entity's `moves` (`drawer`, `hinge`, `push`). About 800 lines more.*

### 31.9 The servants' routines and the house in the notes

- **The dead keep doing their jobs**, as in Requiem.
  - The maid lays the dining table.
  - The butler waits at a door.
  - The cook stands at the stove.
  - The groundskeeper digs in the garden.
  - The nurse rocks the empty cot in the nursery.

  Each is a looping clip with a prop, made from the existing library and retargeting. They turn when they hear her.
- **The notes speak of the house as alive.** The family and the servants served it, and the dead still do. This is a rewrite of some of the 11 files plus 3 or 4 new ones, so that later house events land: "It doesn't like the east doors left open."

**Size:** medium.

### 31.10 Her body

- **Mirrors first.** Her whole body is shown in reflections only, through a ray mask, on the shared player body from Phase 24 (still in the code for third person). This ends the floating pistol.
- **Her shadow** comes from the same body, on the floor and on the walls in the flashlight and the candles.
- **Her legs** show when she looks down. This is the last item, and the hardest: the legs must match the steps, and the camera must not clip into them.

*Merged with 35.1 (`engine-features.md`) in `docs/ROADMAP.md`: the body is drawn with a `RayVisibility` (ADR-0059) that keeps it from the camera and in shadow and reflection rays, refit like other skinned draws (ADR-0156); her shadow is not cast by the flashlight she holds; the factory gets it too. It waits on 33.2, which keeps a still body's cost down.*

**Size:** large. About 1,500 lines. The cost of the ray-traced body is measured, and the legs can be dropped if it's too high.

## Order and reviews

*The order across all proposals is now in `docs/ROADMAP.md`; what follows is this proposal's own reasoning, kept for reference.*

31.1 → 31.4 (the house), owner review, 31.5 → 31.6 (colour), owner review on HDR, then 31.7 → 31.10 (her).

- The pull requests are stacked.
- The owner merges into main, as now.

## Sizes

10 steps.

- **Code:** about 10,000 lines of C++.
- **Content:** sounds, staging in the level, the palette, the clips, the notes.
- **The owner:** the voice lines.

## Risks

- **House events that are missed or that look silly.** An event no one sees is wasted, and one seen happening breaks the illusion. The unseen check, a few big changes on the main route rather than many small ones, and the owner's playthrough after 31.4 are the guard.
- **Too much.** Frictional's and Capcom's lesson: what is repeated stops working. The budget and rest periods exist for that, and the numbers will be tuned by playing.
- **Colour without eyes.** I judge from screenshots. The compare tool and the owner's HDR review are the check.
- **The generated voice.** It may sound flat in the emotional lines (sobs, panic). Breathing can fall back to recorded CC0 sounds; the lines can be retaken.
- **The body in reflections.** The ray-traced body costs GPU time in every mirror and puddle. It is measured in 31.10.

## Appendix A: the house's events

Each event lists the mood it needs (W = watching, A = awake, H = hostile).

| Event | Needs | Seen or heard |
|---|---|---|
| A door she left open is shut, or a shut, unlatched door is ajar | W | seen, unseen check |
| A candle snuffed out, with a thin smoke | W | seen, unseen check |
| A circuit dies for a few seconds, or for good until switched | A | seen |
| A chair turned to face her | W | seen, unseen check |
| A portrait turned to the wall, or its eyes painted over | A | seen, unseen check |
| Wet footprints that aren't hers | A | seen, unseen check |
| The servants' bells ring in the corridor | W | heard |
| One note on the piano | W | heard |
| The music box starts again | W | heard |
| Footsteps on the floor above, stopping above her | A | heard |
| Knocking inside a wall, moving along it | A | heard |
| A whisper behind her, in 3D, very rarely | H | heard |
| A door slams somewhere out of sight | A | heard |
| The house exhales: drafts, flames dip, curtains lift | W | seen and heard |

## Appendix B: her voice

**Lines by event.** About 60 lines in all. The full script comes with 31.7.

| Event | Lines |
|---|---|
| A door slams | 4 |
| She hears something | 6 |
| She finds a body | 4 |
| Her last magazine | 3 |
| Hurt (low health) | 4 |
| A key and a door | 4 |
| A house event | 8 |
| A long silence | 4 |
| Scene lines | about 20 |

**Making the lines with ElevenLabs:**

- **Design her voice from a description.** Don't clone a real person. For example: "woman, early thirties, low and slightly husky, tired, controlled, British or neutral accent, close microphone, no reverb".
  - Save it as one voice and use it for every line, so she stays the same.
- **Use the newest expressive model, with audio tags** such as `[whispers]`, `[sighs]`, `[nervous]`, `[breathing heavily]`, `[crying]`. Write the lines as she would say them: short, broken, with "…" and dashes.
  - "[whispers] Okay… okay. Keep moving."
  - "[shaky] Who's… there?"
- **Lower stability gives more feeling**, with more variation between takes. Generate 3 to 5 takes of each line and keep the best two. Two takes of a line keep her from repeating herself exactly.
- **Whispered versions** of the "she hears something" lines are for when an enemy is near.
- **Dry and clean.** Export the best WAV your plan offers, with no reverb and no music. The engine adds the room's reverb and levels the loudness (ADR-0190).
- **Name the files** `assets/Manor/Sounds/Voice/<event>_<n>.wav`, the way `hurt_1..4.wav` are now. I'll give the exact list.
- **Licence:** check that your plan allows commercial use and needs no credit. The free plan, I believe, needs attribution. The Patreon posts may count as commercial use.
- **Breaths, gasps and sobs:** try them with tags. If they sound fake, I'll take recorded CC0 breaths instead. Generated non-verbal sounds are often the weakest part.

## Sources

- Resident Evil Requiem previews and interviews:
  - [PSU preview](https://www.psu.com/news/resident-evil-requiem-hands-on-preview-ps5-grace-under-pressure/)
  - [Xbox Wire preview](https://news.xbox.com/en-us/2025/06/11/resident-evil-requiem-hands-on-preview-first-third-person/)
  - [The Star, "addictive fear"](https://www.thestar.com.my/tech/tech-news/2026/03/15/resident-evil-requiem039s-addictive-fear-is-keenly-calibrated)
  - [GamingBolt, zombies' routines](https://gamingbolt.com/resident-evil-requiems-zombies-repeat-human-actions-because-its-creepier-says-director)
  - [Automaton, third-person animations](https://automaton-media.com/en/?p=51470) (seen in summaries only)
- [Capcom's RE7 GDC 2017 talk](https://gamedeveloper.com/design/video-reliving-the-horror-taking-i-resident-evil-7-i-forward-by-looking-back)
- [Frictional, "9 Years, 9 Lessons on Horror"](https://frictionalgames.blogspot.com/2019/10/9-years-9-lessons-on-horror.html)
- [The AI of Alien: Isolation](https://www.gamedeveloper.com/design/the-perfect-organism-the-ai-of-alien-isolation)
- [Valve, the AI systems of Left 4 Dead](https://cdn.fastly.steamstatic.com/apps/valve/2009/ai_systems_of_l4d_mike_booth.pdf)
- [Layers of Fear's unstable level design](https://gamedeveloper.com/audio/terrifying-players-with-unstable-level-design-in-i-layers-of-fear-i-)
- [Dead Space's interface](https://gamedeveloper.com/design/video-designing-i-dead-space-i-s-immersive-user-interface)
- [Hellblade 2's audio](https://news.xbox.com/en-us/2024/05/17/hellblade-2-audio-design-is-like-nothing-youve-ever-heard/)

No technical breakdown of Requiem's first-person camera, animation or lighting has been published, so nothing here rests on one.
