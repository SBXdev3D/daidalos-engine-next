# Proposal: the manor, a third-person survival horror demo

*2026-11-29. Accepted, and started on 2026-11-30. A second demo beside the factory, after the look and feel of the Resident Evil 2 and 3 remakes: an over-the-shoulder camera, heavy and fluid movement, scarce ammunition, gunfights where you hit matters, and detailed interiors. The owner's answers so far:*

- *The setting is an old manor.*
- *No stalker.*
- *Systems: a grid inventory with an item box, save rooms, and a map with door states.*
- *A playthrough lasts 30 to 45 minutes.*
- *The story is told in notes and short in-engine scenes with captions, no voices.*
- *Limbs and heads come off.*
- *Zombies, zombie dogs and one boss.*
- *Free tools and CC0 and CC-BY assets are fine, with credits.*
- *The player is a woman, a private investigator. The locals have heard rumours of strange experiments and unnatural sounds from the house, and the police are too scared to go.*
- *The storm has lightning.*
- *The GPU performance work comes first, as its own Phase 23 (`gpu-performance.md`), changed from step 26.4 on 2026-11-29. The manor's phases are 24 to 30.*
- *The demo is called The Manor. It isn't meant for a store, so a commercial name waits until it is.*

*Revised 2026-11-30, when the manor started. The owner's answers:*

- *Step 23.3 lands now. Steps 23.4 to 23.7 run as step 27.0, just before the manor's renderer work.*
- *The grey-box manor moves up to step 24.2, walked with the factory's first-person controls before any third-person code exists.*
- *The owner's only review is the vertical slice (28.3).*
- *The steps run in a row as stacked pull requests, which the owner merges.*

*Reading the code corrected two claims of the first draft. Rigid draws are already culled by the frustum and the portal cells, and Steam Audio already muffles sound behind walls and finds the way around them (see below). Steps 26.4 and 27.2 are smaller for it.*

*Sizes are guesses from reading the code.*

**Everything about the game is original:**
- its own house, story, names, keys and puzzles;
- nothing taken from Capcom's games: no Spencer mansion, no police station, no spade or crest keys copied from them.

What it shares with them is the genre and the way it plays.

## What the engine already has

These carry over, and most of the factory's game code can be shared:

- **Rendering:**
  - Ray-traced lighting from many lights (ReSTIR DI) and indirect light from a cache.
  - Reflections, glass with refraction, volumetric fog and fog boxes.
  - Upscaling (TAAU, or FSR 3.1).
  - Particles: fire, smoke, rain, dust, sparks, blood, mesh debris.
  - Decals and weather zones.
- **Physics:** Jolt physics, the character controller, blasts, joints, ragdolls (Phase 22).
- **Zombies:** a navigation mesh, plus hearing, sight and a utility AI.
- **Game systems:**
  - Menus, settings and key rebinding.
  - Gamepad and rumble.
  - Saves and checkpoints.
  - Text in English and French.
  - Sequences with cues, and the camera flight of the factory tour.
- **Tools:**
  - The level editor, with Simulate.
  - Photo mode, and video recording (`record.directory`).
  - The import pipeline.
- **Content:**
  - The hazmat zombie with its Quaternius clips, and the Blender retargeting.
  - The scripts repository.

## What it lacks for this game

- **The player as a character:**
  - The sandbox is first person: no third-person camera, no player model, no aiming or locomotion animation.
- **Animation:**
  - The `Animator` cross-fades two clips. There are no blend spaces (walking at any speed and angle), no upper-body layers (aiming while walking), no root motion, no clip events (footsteps, a reload's sound) and no IK (feet on stairs, hands on the gun, the head looking at things).
- **Character rendering:** human skin, hair and eyes. A face lit like plaster is what makes a third-person game look cheap.
- **Detail at this density:**
  - Rigid draws outside the view, or in rooms the camera can't see through doorways (ADR-0089), are already left out of the G-buffer. But skinned draws are always drawn and skinned, and the ray-tracing scene holds every object in the level.
  - Creating a model's GPU objects happens on the main thread.
  - A detailed manor will be several times the factory's draw count.
- **Blended transparency:** none, so no dirty windows, lace curtains, cobwebs or smoke sheets. It's the assessment's largest content gap.
- **Sound:** Steam Audio already muffles sound behind walls and closed doors, and finds the way around them through open doors (ADR-0065, ADR-0066). Two things are missing. Every sound reverberates as if it were in the listener's room. And the paths are baked again at every load, which a house of 25 rooms will feel. (The bake is kept since 24.2, ADR-0141, and the grey box's blocks got their materials in 26.4, ADR-0153.)
- **Gore:** nothing cuts a body. Wounds are particles and decals on the world, not on the body hit.
- **Survival systems:** the factory has pickups and keyed doors. It has no inventory grid, item box, 3D item inspection, map, save rooms or puzzles.
- **Monsters:** no civilian zombies, no quadruped and no boss, and no player-and-zombie paired animations (a zombie's grab).

## Choices

1. **A new app, `apps/manor`, and a shared game library, `apps/game`.**
   - The factory's menus, settings, controls, saves, HUD helpers, photo mode, the combat core and the zombie AI move into the shared library. The factory keeps working on it, and its tests must pass unchanged.
   - Gameplay stays out of `engine/`, as now.
   - The engine gains only what is general: animation layers and IK, culling, transparency, sound occlusion, cutting meshes.
2. **The house is built from a modular kit made by Blender scripts, not modelled by hand.**
   - **Parts:** walls with wainscoting and wallpaper, crown and chair-rail mouldings, skirting, door frames and panelled doors, sash windows, fireplaces, a grand staircase with turned balusters, parquet, kitchen tiles, cellar stone.
   - **How:** profiles extruded along paths and trim sheets, in `../daidalos-engine-next-scripts` like the factory's other content scripts.
   - **Furniture:** Poly Haven's CC0 models and ambientCG's CC0 materials.
   - **Paintings:** public-domain paintings from museums' open-access collections (the Rijksmuseum, the Met).
   - **Layout:** the level editor places the kit and dresses the rooms.
3. **A measurable detail target, so "much higher than the factory" can be checked:**
   - Every room has real geometry on its walls: mouldings, panelling, frames, not flat boxes.
   - Every room has at least three light sources that tell a story: lamps, candles, a fireplace, moonlight.
   - Every room has a stain, damage or story decal layer, and a dressing pass: books, papers, dust, broken things.
   - Texel density is 1,024 px per metre for what is near the eye. The factory is around 256.
   - Every room is reviewed with screenshots before it counts as done.
4. **Characters from MPFB2 (MakeHuman in Blender, CC0 output), not from Sketchfab, where possible.**
   - The player and four to six civilian zombies are MPFB2 bodies, with its CC0 clothes and hair. Blender scripts tear, stain and wound the zombies.
   - The dogs and the boss come from CC-BY models on Sketchfab, with credits, because MPFB2 makes only humans.
   - Every human uses one skeleton, so every clip works on everyone.
5. **Animation from free motion capture, retargeted in Blender:**
   - **Sources:** the Quaternius Universal Animation Library (CC0) for locomotion and actions, and the CMU motion-capture database (free to use) for whatever it lacks.
   - **Hand-keyed in Blender scripts:** only for poses: aim offsets and the reload hands.
   - **The biggest risk of the whole plan:** see Risks.
6. **Dismemberment by meshes cut in advance, not cut at runtime.**
   - A Blender script cuts each zombie at fixed places: the neck, the upper arms, the forearms, the thighs and the shins. It also adds caps for the stumps and the pieces.
   - **At runtime,** a limb shot enough hides its part, shows the stump, and throws the piece as a small ragdoll with blood effects.
   - **Without its legs,** the zombie switches to crawling. A head that goes kills it.
   - **Wounds** are painted into a per-zombie mask that the skin material reads.
7. **The camera and controls follow the remakes:**
   - **The camera:** over the right shoulder, on a spring arm that collides with walls. Aiming brings it closer.
   - **Movement:** relative to the camera, a walk and a run, a quick 180° turn, and turning on the spot with feet that step.
   - **Aiming:** the reticle tightens while the aim is held still. Aiming slows movement.
   - **No cover system, no dodge.**
   - **Controls:** gamepad first, with the mouse and keyboard as good.
8. **Grey box first, then a vertical slice, then the rest.**
   - The whole layout is playable in grey boxes before any room is dressed, so the route, the keys and the fights are tested while they're cheap to change.
   - Then the entrance hall and one wing are made to final quality: this is the vertical slice, and the owner's review gate. Only then is the art done for the rest.

## The house

A Victorian country house in the rain at night, its grounds walled in. The player arrives through the front gate. The goal is to leave by the boathouse on the lake behind the house.

```mermaid
flowchart TB
    C["Front court<br/>(start, gate locked)"] --> H["Entrance hall<br/>two floors, grand staircase"]
    H --> W["West wing<br/>dining room, kitchen, pantry,<br/>servants' corridor"]
    H --> E["East wing<br/>drawing room, library on two levels,<br/>study, conservatory"]
    W -->|"Raven key"| U["Upper floor<br/>gallery landing, master bedroom,<br/>nursery, bathroom, attic"]
    E -->|"Moth key"| G["Garden and kennels<br/>(dogs)"]
    U -->|"Serpent key"| B["Cellars<br/>wine cellar, boiler room, old chapel"]
    G --> B
    B -->|"boss in the chapel"| X["Tunnel to the boathouse<br/>(escape)"]
    S1["Save room: groundskeeper's office"] -.-> W
    S2["Save room: linen room"] -.-> U
    S3["Save room: cellar workshop"] -.-> B
```

- **About 25 rooms and corridors** and three save rooms.
- **Four keys:** the Raven, Moth and Serpent keys, and the boathouse key.
- **Three puzzles:**
  - the order of the portraits in the gallery;
  - the study's clock;
  - the boiler's pressure valves.
- **Enemies:**
  - about 20 to 25 zombies, some playing dead and some crawling;
  - 4 to 6 dogs, in the garden, plus one through a window;
  - the boss in the chapel.
- **Weapons:** a handgun, a shotgun, a knife that wears out, and a late heavy weapon for the boss.
- **Healing:** herbs and first-aid sprays, used directly, with no combining.

The names and the puzzles are placeholders until the story is written.

**The premise:** the player is a private investigator, a woman, hired to look into the house. The locals talk of strange experiments and of unnatural sounds at night, and the police are too scared to go. The notes she finds tell what the family did there. The player model in 24.4 is a woman: an MPFB2 body with practical clothes (a coat, boots), a holster and a hip bag that grows with the pouches.

## Plan: Phases 24 to 30

Each step is one branch and one pull request with its ADR, unit tests, screenshots or a recording, the full test run and the shipping build. The pull requests are stacked and the owner merges them. The steps don't stop for a review until the vertical slice (28.3), but every step that changes how the game moves or looks comes with a recording in its pull request.

### Phase 24: The player and the shape of the house

- **24.1 The shared game library** (ADR-0140).
  - `sandbox_game` is already a library, which the sandbox and the editor's Play mode both run (ADR-0110). What isn't the factory's own moves out of it into `apps/game`: menus, settings, controls, saves, the HUD helpers, photo mode, the combat core and the zombie AI.
  - `apps/manor` starts at its own menu into a grey test room. The editor can play a level with either game.
  - All tests pass, and the factory plays as before.
- **24.2 The grey-box manor** (ADR-0141), moved up from 26.1.
  - The whole layout below is built from the editor's blocks, which are already game collision (ADR-0115). It has doors, stairs, the four keys, and visibility cells for every room.
  - Pickups are markers, and hazmat zombies stand in for the monsters.
  - It is walked with the factory's first-person controls, from the gate to the boathouse, so the scale, the route and the keys are checked before any third-person code exists.
  - **Sound:** Steam Audio's paths are baked once and saved with the level, not again at every load (the factory's 0.3 s grows with the house). Measured: the load time, and a zombie heard through a door.
- **24.3 Animation layers** (ADR-0142).
  - 1D and 2D blend spaces, and layers with bone masks, plus additive layers.
  - Root motion, and clip events.
  - Two-bone IK, for feet on stairs and slopes and the off hand on the gun. A look-at for the head and spine.
  - Tests on sampled poses.
- **24.4 The player character** (ADR-0143).
  - The MPFB2 body, clothes and hair, on the shared skeleton, made by a script.
  - The retargeting pipeline for Quaternius and CMU clips.
  - The clip list for the player (about 60 clips): idle, walk, run, starts and stops, turns, the 180° turn, stairs, aiming with each weapon, shooting, reloading, hurt, death, picking up, opening doors, pushing.
  - **The animation check:** a recording of her walking, turning and aiming goes in the pull request. This is where the plan's biggest risk shows first. If the free clips aren't good enough, the next step waits for the owner's choice (see Risks).
- **24.5 Camera and movement** (ADR-0144).
  - The spring-arm camera with collision, aiming, and swapping shoulders.
  - Movement relative to the camera, root motion on starts, stops and turns, and IK feet on stairs.
  - The interaction prompts.
  - Tuned in the grey box's real corridors, doorways and staircase, where a third-person camera has the most trouble, and checked on recordings.

### Phase 25: Gunfights and monsters

- **25.1 Third-person weapons** (ADR-0145).
  - The handgun, shotgun and knife, held and aimed by IK.
  - The reticle that tightens, and recoil that kicks the camera and the arms.
  - Muzzle flashes that light the room, and shell casings.
  - Sounds: the factory's weapons sound design, redone for these guns.
- **25.2 Where shots land** (ADR-0146).
  - Hit zones on bones: head, chest, arms, legs.
  - Staggers, knockdowns and getting up again.
  - Wound masks on the skin, and blood on the walls behind.
- **25.3 Cutting bodies** (ADR-0147).
  - The cutting script, with the caps.
  - Severed pieces as small ragdolls.
  - Crawling zombies, and heads that burst.
- **25.4 Civilian zombies** (ADR-0148).
  - **Bodies:** four to six variants from MPFB2, with clothes torn and stained by a script.
  - **Behaviour:** they shamble, lunge, play dead, crawl, open unlocked doors, and hear through doors.
  - **The grab:** a paired animation, with breaking free, or a knife counter if the player has one.
- **25.5 Dogs** (ADR-0149).
  - A CC-BY dog, retargeted to its own quadruped clips: run, leap, bite, die.
  - Packs on the navigation mesh, faster than the player.

The grey box's stand-ins are replaced by the real monsters as they arrive.

### Phase 26: The survival systems

- **26.1 Inventory and item box** (ADR-0150).
  - **The grid:** six slots, plus two per hip pouch found.
  - **Items:** inspected in 3D and turned to find a hidden part. Keys are thrown away when they have no more use.
  - **The item box:** shared between save rooms.
  - Saved with the game.
- **26.2 Map and doors** (ADR-0151).
  - **The map:** each floor's rooms drawn from the level's room volumes. A room is red while it holds items, and blue once cleared.
  - **Doors:** locked doors show their key's symbol, and the player and the map are marked.
  - The map is a pickup per floor, as in the genre.
- **26.3 Save rooms** (ADR-0152).
  - A typewriter that saves, with unlimited saves on the normal difficulty.
  - The calm theme, and no monster entering.
  - The manor's save file, built on `SaveGame`.
- **26.4 Puzzles and the sound of rooms** (ADR-0153).
  - **Puzzles:** the three puzzles as level components with sequence cues.
  - **Materials:** the house's blocks get their surfaces, stone, plaster, wood and gravel, so that walls muffle and rooms ring as they are made (done in 26.4, ADR-0153).
- **26.5 Reverb per room** (ADR-0154), split from 26.4: Steam Audio already muffles sound behind walls and closed doors and finds the way around them (ADR-0065, ADR-0066). But its reverb is the listener's room for every sound, so a zombie in the hall heard from a cupboard sounds like the cupboard. Each room gets its own reverb, and a sound takes the reverb of the room it is in.

### Phase 27: The renderer for dense interiors

- **27.0 The rest of Phase 23** (ADR-0136 to ADR-0139): lighter hits and the denoiser, long rays that stop at the cache, last frame's light for hits on screen, and the presets rebalanced with the time saved, as in `gpu-performance.md`. They are still measured in the factory, against its baseline.
- **27.1 Skin, hair and eyes** (ADR-0155), moved from 24.3: they change how the characters look, not how they play.
  - *Done: skin blurs its denoised light by a skin's profile (0.10 ms), hair has two highlights across its strands and dithered cards, eyes a wet coat over a refracted iris; the characters are tagged by the scripts.*
  - **Skin:** a subsurface approximation, with light wrapped and blurred by a profile, kept within the ray-traced lighting.
  - **Hair:** alpha-tested cards with anisotropic highlights, dithered and smoothed by TAA.
  - **Eyes:** refraction and a wet highlight.
  - A test head beside the path tracer's.
- **27.2 Culling for rays and skinned meshes, and loading** (ADR-0156).
  - *Done as the numbers asked: skinned draws out of sight refit their structure in turns (0.6 ms off in the hall); the TLAS (0.25 ms), skinning (0.25 ms) and loading (3.2 s) left as they are.*
  - Measured first in the grey box with the slice's expected draw count, so the step only does what the numbers ask for.
  - **Skinned meshes:** monsters in rooms that can't be seen and are far from the player aren't skinned every frame.
  - **The ray-tracing scene:** objects far from every visible room leave the TLAS. They have to stay in when they can cast light or shadows into a room that is seen.
  - **Loading:** GPU objects created off the main thread, and the house loaded per wing behind a door's opening if one load is too long.
- **27.3 Blended transparency** (ADR-0157).
  - *Done: a forward pass after glass, farthest first, lit as thin sheets by sampled lights and the indirect light behind them (the reservoirs are the G-buffer's); the content comes with the props (28.2).*
  - A sorted forward pass for blended surfaces, lit by the same reservoirs.
  - **The house's uses:** dirty and rain-streaked windows, lace curtains, cobwebs, smoke sheets.
- **27.4 Interior light** (ADR-0158).
  - *Done: thunder heard, rain on glass, the house lit with candles, oil lamps, shaded lamps, a fire and a storm; small lights cost little. Windows, and the moon's shafts through them, come with the kit (28.1). Phase 27 is done.*
  - **Lights:** candles and oil lamps that flicker, shaded lamps with their light profiles, a fireplace, and moonlight through windows with shafts in the fog.
  - **Lightning:** flashes through the windows, as a directional light pulsed by a sequence cue, with thunder delayed by distance. The flash also lights the volumetric fog and the rain.
  - **Rain on the glass:** an animated normal map on window glass.
  - **Measurement:** of the light grid and ReSTIR with many small lights.

### Phase 28: The vertical slice

- **28.1 The kit** (ADR-0159).
  - *Done: nine CC0 sets that blocks take; wall, window, doorway and filler pieces in three colourways, written by Python (no Blender), mouldings modelled rather than trim sheets; KitRoom.level.json shows them.*
  - The Blender scripts for the kit, and the trim sheets.
  - Materials from ambientCG, upgraded to KTX2.
  - A test room showing every part.
- **28.2 Props** (ADR-0160).
  - *Done: fourteen Poly Haven pieces, scripted books, candlesticks, papers, frames with public-domain paintings, lace, cobwebs and window grime; the kit room dressed with them.*
  - Poly Haven furniture imported and tuned.
  - Scripted props: books on shelves, frames with public-domain paintings, candles, papers.
  - Wear and dirt decals.
- **28.3 The entrance hall, the west wing and the front court** to final quality (ADR-0161):
  - the light, dressing, sound, rain and fights;
  - about 10 minutes of play.
  - Recorded and sent to the owner for review. The rest waits for this.
- **28.4 Detail pass** (ADR-0169), asked by the owner after the slice's review: the slice's rooms brought to the density of the Resident Evil remake's mansion and Village's castle, even at a cost in frame rate.
  - Architecture: stairs with balusters, door frames and panelled doors, ceiling mouldings and beams, fireplaces, pedestals.
  - Fixtures: a visible lamp, chandelier or sconce at every light.
  - Small objects: dozens per room (tableware, bottles, jars, clocks, vases, rugs, curtains, books), grouped where people used them.
  - Story clutter: staged scenes that tell what happened.
  - Checked in close-ups room by room, measured, recorded again.
- **The architecture pass** (ADR-0170), asked by the owner after the detail pass: walls, ceilings, doors and stairs with real detail, better materials, a finish close to Village's castle, nothing badly placed, and a house that looks old, used and abandoned. The architecture is modelled by Blender scripts from one plan and drawn over the grey box's blocks, which stay for collision, hidden.
  - **28.5 Doors, stairs and the audit** (ADR-0171).
    - *Done: every door of the house is a panelled or plank leaf in a lined and cased frame, fits its doorway and swings on hinges; every flight has strings, nosed treads, balusters, a handrail and newels; `audit_manor.py` measures doors, stairs and props, and `build_manor.py` stops when it fails.*
  - **28.6 Kit 2** (ADR-0172): panelling systems, cornices and ceilings (coffered, beamed, vaulted), tall windows with reveals, columns and pilasters, fireplaces with overmantels; about 25 material sets chosen again (damask papers, oak, walnut, gilt, velvet, marble, parquet), an ornament sheet; the age layer (dust, stains, damp) and damaged variants; a test room showing every piece.
    - *Done: room shells from the plan (walls in bands, arched windows, coffered ceilings), six worn sets (Poly Haven's oak, marble tiles, plaster and iron; a damask and a stair carpet drawn by script), the age layer in the renderer, and the entrance hall's shell. Beamed and vaulted ceilings, columns, fireplaces, the other sets and damaged pieces come with the rooms that need them; no ornament sheet and no test room (ADR-0172 says why).*
  - **28.7 The entrance hall rebuilt** (ADR-0173) as the proof of quality: its shell, staircase, windows, ceiling, light and dressing. Then the owner's review, before the rest.
    - *Done, for the owner's review: the hall's shell with its landing on columns, chimneypiece and drapes; an outer face of stone; the moon put right (it had shone upwards since 24.2) and the flames' colour; a 57-second tour. Not yet: panelled stair sides, broken and fallen things, portraits, the house's front.*
  - **28.8 The house's front and the rest of the slice:** the front and the court (ADR-0174), then the dining room, corridor, kitchen, pantry and gallery (ADR-0175).
    - *Done: a stone front with a gabled hall bay, a pedimented portico, window surrounds, slate roofs and chimneys, symmetric where the plan is not; the court as wide as the front, with piers, a gate and a fountain on mossy cobbles; shells of their own for the five rooms; a plain shell by kind for seventeen other rooms, so that no grey box shows through a door. The library, nursery, attic and stairwells wait for Phase 29.*
  - **28.9 Finish** (ADR-0176): wear and grime, clutter staged again, performance at 1440p, a new tour.
    - *Done: cracks, torn paper, damp, salts and leaves as drawn decals placed from the plan; fallen plaster and frames; panelled stair sides; portraits in the hall's upper frames; candle stands by the stairs; dead trees, a dead creeper and weeds in the court, lanterns on its gate; the first kit retired; a 132-second tour of the slice. The clutter was not staged again: it stands as the detail pass left it.*

### Phase 29: The whole house

- **29.1 The east wing and the garden** (ADR-0162), with the dogs.
  - *Done: shells for the drawing room, the east corridor, the library (two storeys of books, a gallery), the study, the conservatory, the kennels and the two stairwells; the garden with its paths, basin, pergola and graves; thirty pieces of furniture made by script; every room dressed, lit and worn; pickups on the furniture; the clock puzzle as a wall clock; six dogs, one of which comes through the conservatory's window; a 135-second tour. Ultra does not hold 60 frames a second in three of the rooms.*
- **29.2 The upper floor** (ADR-0163).
  - *Done: shells for the upper corridor, the master bedroom, the bathroom, the nursery, the linen room and the attic (rafters, ties, an open well over the nursery's stairs); real windows onto the court where the front's blind ones were; 36 pieces of furniture made by script; every room dressed, lit and worn; pickups on the furniture; the linen room's typewriter and chest; a maid who comes out of the bedroom's wardrobe when the player reaches the bath; a music box in the nursery; a 132-second tour.*
- **29.3 The cellars and the chapel** (ADR-0164).
  - *Done: shells for the cellar corridor, the wine cellar, the boiler room, the workshop, the chapel (pointed vaults on six columns), the tunnel and the boathouse (an open roof, two basins, gates onto a lake); four texture sets; 37 pieces of furniture made by script; every room dressed and lit; pickups on what is there; the workshop's typewriter and chest; the valves as gauges on their pipes, with steam and the chapel's lock heard when they are set; a 168-second tour. The cellars were not played with keys.*
- **29.4 The boss** (ADR-0165): a CC-BY monster, or one made from MPFB2 and sculpted shapes. It has three phases in the chapel, weak points to shoot, and a ragdoll death.
  - *Done: the house's master, made by script from MPFB2 with a club arm, a hump and three glowing sacs; a breed that becomes another at two thirds and one third of his health (he walks, then charges, then strides and charges sooner); a hide, and sacs that take more, are found from the side they face and burst at each change; a 260 kg ragdoll; the chapel's door held shut while he lives, the boathouse's key on him, a sequence at his death; rounds and first aid in the chapel. The fight was staged from sequences, not played: step 30.2 balances its numbers.*

### Phase 30: Story, balance and release

- **30.1 The story** (ADR-0166).
  - Notes and files in English and French.
  - Four short scenes: the arrival, the first zombie, the boss appearing, the escape. They are sequences with camera flights and captions.
  - The credits screen with every CC-BY author.
  - *Done: eleven files in English and French, read on a screen of their own and kept, one carried from the start and ten on the furniture of ten rooms; three of the dead lie on the floor and get up; the arrival as the game's opening, the first of the dead getting up in the hall, the boss seen rising with her two lines, the escape out over the lake to a fade; a credits screen on the main menu and at the end, with a test that every CC BY author is named. The scenes were filmed with no key pressed, not played. The factory's free textures and sounds, whose origin is not recorded, are not in the credits.*
- **30.2 Balance** (ADR-0167).
  - Ammunition and healing counts per room, and two difficulties.
  - Playthroughs scripted to check that the house can be finished with what it holds.
  - The owner's own playthroughs for the feel.
  - *Done: normal and hard, asked at "New game" and kept by the save: on hard the house holds less (12 boxes of handgun rounds and 5 first aid for 17 and 7), a blow takes half as much again, a save takes an ink ribbon. What each room holds is one table for both, and normal gained six boxes: as built, a player who lands 7 shots in 10 ran out of rounds in the kitchen. Thirteen playthroughs are counted from the level file by a model of three kinds of player, as a test. The main menu and the death screen have "Continue" from the last save. Restarting the house failed (two copies of it on the GPU) and now shares what is loaded: 5 s instead of 27. **Not done: the owner's playthroughs.** The counts say the house can be finished; the feel is theirs to judge, and the table is one file to change.*
- **30.3 Release** (ADR-0168).
  - Performance at 1440p High on the RTX 3090, aiming for 60 fps with TAAU.
  - The release package with the factory, and a trailer recorded in the engine.
  - *Done: a frame log and a script that flies the tours and sums the frames up by room. They found one frame in ten late in the house, for two reasons on the CPU: Steam Audio tried each of the level's 1,000 static meshes for every ray, and every part of a body wrote its whole skeleton. The walls are now one mesh for sound, nothing is traced for a sound out of hearing, and a body's parts share its joints. The house runs at 79 frames a second at 1440p on High with dynamic resolution, 62 for the slowest hundredth, drawn at 0.77 of the size on average; 23 frames of 48,986 were late. The package holds both games and its check starts both. The trailer is a sequence of eighteen shots, filmed in the engine by `make_trailer.py --record` with a new steady camera path. Not done: no release is tagged, which is the owner's to do once the origin of the factory's free textures and sounds is recorded; bodies out of sight are still skinned; the house takes about 35 s to load.*

## Sizes

About 30 steps, more than Phases 20 to 22 together.

- **The engine's part** (animation, character rendering, culling, transparency, sound): about 9,000 lines of C++.
- **The game's part:** about 12,000.
- **The content scripts:** about 8,000 lines of Python.
- **The longest work is content, not code:** the kit, the dressing of 25 rooms, and the animations.

## Risks

- **Animation is the biggest one.** The remakes have hundreds of motion-captured clips polished by hand. The free libraries have good locomotion, but few of the specific actions: a zombie's grab, the struggle to get free, climbing over a fallen cabinet, the player's door opening.
  - What they lack, I'll take from the CMU database, or key by script, which looks stiffer.
  - If that isn't good enough, a free mocap tool, FreeMoCap with one or two webcams, could record missing moves by the owner. This is the only place where the owner's help may be needed.
- **Faces.** MPFB2 faces are believable at play distance, not in close-ups. The scenes keep the camera away from faces, and there is no facial animation beyond blinks.
- **I can't see as I model.**
  - Each kit part and room is checked through Blender renders and engine screenshots, as the factory was.
  - The owner's reviews at the slice and per wing are the real check.
- **Feel.** Tuning how movement and aiming feel needs someone playing. The scripted runs check that things work, not that they feel right.
- **Performance.** A dense, ray-traced house with many small lights may not hold 60 fps at 1440p without 27.2 and the rest of Phase 23 (`gpu-performance.md`, step 27.0). Both come before the slice for that reason.
