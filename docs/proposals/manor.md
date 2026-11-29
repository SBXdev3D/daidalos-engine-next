# Proposal: the manor, a third-person survival horror demo

*2026-11-29. Proposed. A second demo beside the factory, after the look and feel of the Resident Evil 2 and 3 remakes: an over-the-shoulder camera, heavy and fluid movement, scarce ammunition, gunfights where you hit matters, and detailed interiors. The owner's answers so far:*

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
- *The GPU performance proposal comes in as step 26.4.*
- *The demo is called The Manor. It isn't meant for a store, so a commercial name waits until it is.*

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
  - Nothing culls: every `DrawItem` is drawn. Portal visibility exists (ADR-0089) but doesn't skip drawing.
  - Creating a model's GPU objects happens on the main thread.
  - A detailed manor will be several times the factory's draw count.
- **Blended transparency:** none, so no dirty windows, lace curtains, cobwebs or smoke sheets. It's the assessment's largest content gap.
- **Sound:** sound passes through walls and doors, so there is no occlusion and no room reverb. In a horror house, hearing a zombie behind a door is half the fear.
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

**The premise:** the player is a private investigator, a woman, hired to look into the house. The locals talk of strange experiments and of unnatural sounds at night, and the police are too scared to go. The notes she finds tell what the family did there. The player model in 23.4 is a woman: an MPFB2 body with practical clothes (a coat, boots), a holster and a hip bag that grows with the pouches.

## Plan: Phases 23 to 29

### Phase 23: The player in third person

- **23.1 The shared game library** (ADR-0133).
  - The factory's game code moves to `apps/game`, and the factory app keeps only what is its own.
  - `apps/manor` starts at its own menu into a grey test room.
  - All tests pass, and the factory plays as before.
- **23.2 Animation layers** (ADR-0134).
  - 1D and 2D blend spaces, and layers with bone masks plus additive layers.
  - Root motion, and clip events.
  - Two-bone IK: feet on stairs and slopes, the off hand on the gun. A look-at for the head and spine.
  - Tests on sampled poses.
- **23.3 Skin, hair and eyes** (ADR-0135).
  - **Skin:** a subsurface approximation, with light wrapped and blurred by a profile, kept within the ray-traced lighting.
  - **Hair:** alpha-tested cards with anisotropic highlights, dithered and smoothed by TAA.
  - **Eyes:** refraction and a wet highlight.
  - A test head beside the path tracer's.
- **23.4 The player character** (ADR-0136).
  - The MPFB2 body, clothes and hair, on the shared skeleton, made by a script.
  - The retargeting pipeline for Quaternius and CMU clips.
  - The clip list for the player (about 60 clips): idle, walk, run, starts and stops, turns, the 180° turn, stairs, aiming with each weapon, shooting, reloading, hurt, death, picking up, opening doors, pushing.
- **23.5 Camera and movement** (ADR-0137).
  - The spring-arm camera with collision, aiming, and swapping shoulders.
  - Movement relative to the camera, root motion on starts, stops and turns, and IK feet on stairs.
  - The interaction prompts.
  - Checked on recordings in the test room.

### Phase 24: Gunfights and monsters

- **24.1 Third-person weapons** (ADR-0138).
  - The handgun, shotgun and knife, held and aimed by IK.
  - The reticle that tightens, and recoil that kicks the camera and the arms.
  - Muzzle flashes that light the room, and shell casings.
  - Sounds: the factory's weapons sound design, redone for these guns.
- **24.2 Where shots land** (ADR-0139).
  - Hit zones on bones: head, chest, arms, legs.
  - Staggers, knockdowns and getting up again.
  - Wound masks on the skin, and blood on walls behind.
- **24.3 Cutting bodies** (ADR-0140).
  - The cutting script, with the caps.
  - Severed pieces as small ragdolls.
  - Crawling zombies, and heads that burst.
- **24.4 Civilian zombies** (ADR-0141).
  - **Bodies:** four to six variants from MPFB2, with clothes torn and stained by a script.
  - **Behaviour:** they shamble, lunge, play dead, crawl, open unlocked doors, and hear through doors (25.5).
  - **The grab:** a paired animation, with breaking free, or a knife counter if the player has one.
- **24.5 Dogs** (ADR-0142).
  - A CC-BY dog, retargeted to its own quadruped clips: run, leap, bite, die.
  - Packs on the navigation mesh, faster than the player.

### Phase 25: The house in grey boxes, and the survival systems

- **25.1 The grey-box manor** (ADR-0143).
  - The whole layout above in the editor's blocks, with doors, stairs and keys.
  - The zombies and dogs placed, and pickups as markers.
  - Playable from the gate to the boathouse.
- **25.2 Inventory and item box** (ADR-0144).
  - **The grid:** six slots, plus two per hip pouch found.
  - **Items:** inspected in 3D and turned to find a hidden part. Keys are thrown away when they have no more use.
  - **The item box:** shared between save rooms.
  - Saved with the game.
- **25.3 Map and doors** (ADR-0145).
  - **The map:** each floor's rooms drawn from the level's room volumes. A room is red while it holds items, and blue once cleared.
  - **Doors:** locked doors show their key's symbol, and the player and the map are marked.
  - The map is a pickup per floor, as in the genre.
- **25.4 Save rooms** (ADR-0146).
  - A typewriter that saves, with unlimited saves on the normal difficulty.
  - The calm theme, and no monster entering.
  - The manor's save file, built on `SaveGame`.
- **25.5 Puzzles and sound through walls** (ADR-0147).
  - **Puzzles:** the three puzzles as level components with sequence cues.
  - **Occlusion:** sound muffled by walls and closed doors along the level's room graph (the portal cells of ADR-0089).
  - **Reverb:** per room.

### Phase 26: The renderer for dense interiors

- **26.1 Culling and loading** (ADR-0148).
  - **Culling:** draw items culled by the frustum and by portal cells. Joint matrices only for skinned meshes in view.
  - **Loading:** GPU objects created off the main thread, and the house loaded per wing behind a door's opening, if one load is too long.
- **26.2 Blended transparency** (ADR-0149).
  - A sorted forward pass for blended surfaces, lit by the same reservoirs.
  - **The house's uses:** dirty and rain-streaked windows, lace curtains, cobwebs, smoke sheets.
- **26.3 Interior light** (ADR-0150).
  - **Lights:** candles and oil lamps that flicker, shaded lamps with their light profiles, a fireplace, and moonlight through windows with shafts in the fog.
  - **Lightning:** flashes through the windows, as a directional light pulsed by a sequence cue, with thunder delayed by distance. The flash also lights the volumetric fog and the rain.
  - **Rain on the glass:** an animated normal map on window glass.
  - **Measurement:** of the light grid and ReSTIR with many small lights.
- **26.4 The GPU performance proposal** (`gpu-performance.md`), approved as part of this plan. The manor needs the time it saves.

### Phase 27: The vertical slice

- **27.1 The kit** (ADR-0151).
  - The Blender scripts for the kit, and the trim sheets.
  - Materials from ambientCG, upgraded to KTX2.
  - A test room showing every part.
- **27.2 Props** (ADR-0152).
  - Poly Haven furniture imported and tuned.
  - Scripted props: books on shelves, frames with public-domain paintings, candles, papers.
  - Wear and dirt decals.
- **27.3 The entrance hall, the west wing and the front court** to final quality (ADR-0153):
  - the light, dressing, sound, rain and fights;
  - about 10 minutes of play.
  - Recorded and sent to the owner for review. The rest waits for this.

### Phase 28: The whole house

- **28.1 The east wing and the garden** (ADR-0154), with the dogs.
- **28.2 The upper floor** (ADR-0155).
- **28.3 The cellars and the chapel** (ADR-0156).
- **28.4 The boss** (ADR-0157): a CC-BY monster, or one made from MPFB2 and sculpted shapes. It has three phases in the chapel, weak points to shoot, and a ragdoll death.

### Phase 29: Story, balance and release

- **29.1 The story** (ADR-0158).
  - Notes and files in English and French.
  - Four short scenes: the arrival, the first zombie, the boss appearing, the escape. They are sequences with camera flights and captions.
  - The credits screen with every CC-BY author.
- **29.2 Balance** (ADR-0159).
  - Ammunition and healing counts per room, and two difficulties.
  - Playthroughs scripted to check that the house can be finished with what it holds.
  - The owner's own playthroughs for the feel.
- **29.3 Release** (ADR-0160).
  - Performance at 1440p High on the RTX 3090, aiming for 60 fps with TAAU.
  - The release package with the factory, and a trailer recorded in the engine.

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
- **Performance.** A dense, ray-traced house with many small lights may not hold 60 fps at 1440p without 26.1 and 26.4. They come before the slice for that reason.
