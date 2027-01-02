# Making a game with Daidalos Engine Next

This guide walks through how a game is put together on the engine, from the smallest program that shows a level to the parts the factory demo uses. It points to the code and to the decision records (ADRs) that say why each part is the way it is. [ARCHITECTURE.md](ARCHITECTURE.md) describes the engine's inside; this describes how to use it.

The two programs to read along are:

- `samples/level-viewer`: about 140 lines. It opens a level and flies a camera through it.
- `apps/sandbox`: the factory demo. It is a whole game: a player, weapons, zombies, menus, saves.

## 1. A program

A game is an executable that runs an `app::Application` with a handler of its own:

```cpp
class Viewer final : public app::IApplicationHandler {
    core::Result<void> OnStart(app::Application& app) override;               // once, after the window and renderer
    void OnUpdate(app::Application& app, const core::FrameTime& time) override; // every frame
    void OnFixedUpdate(app::Application& app, core::Seconds step) override;     // 60 times a second: physics, gameplay
    void OnStop(app::Application& app) override;
};

int main(int argc, char** argv) {
    app::ApplicationConfig config;
    config.log.filePath = "my-game.log";          // the last run's log stays as my-game.previous.log
    config.crashDumpDirectory = "crashdumps";      // dumps, and readable reports at the next start (ADR-0080)
    config.configFiles = {"daidalos.cfg", "my-game.cfg"};
    config.arguments.assign(argv + 1, argv + argc); // +name value on the command line overrides settings
    config.rendering = true;
    app::Application application(config);
    MyGame game;
    return application.Run(game) ? 0 : 1;
}
```

The application owns the window, the input, the renderer, the audio engine, a pool of worker threads and the settings. In development builds it also owns the debug overlay: the grave key opens it, with GPU times per pass and a console.

In CMake, `dai_add_app(NAME my-game SOURCES ... DEPS daidalos::app daidalos::scene CONFIG my-game.cfg)` builds it, copies the settings files beside it, and installs it for the release archive its `PRODUCT` names, once `cmake/DaidalosPackaging.cmake` lists that product's assets (ADR-0203).

**Settings** are named values with a default and a description, registered where they are used:

```cpp
const std::string level = app.CVars().Register<std::string>("viewer.level", "Factory/Factory.level.json", "Level file").Get();
```

They come from `daidalos.cfg` (the engine's: renderer, audio, window), from the game's own files, from the player's settings file, and last from the command line. `Application::ChangeSetting` and `SaveSettings` are what an options menu uses. The quality presets (`renderer.preset low|medium|high|ultra`, ADR-0052) set many renderer settings at once.

## 2. A scene and a level

A `scene::Scene` holds an ECS world of entities and components, the assets they use (`AssetLibrary`), the physics world and the sound world. The application draws whichever scene `SetScene` gave it, from its active camera.

A level is a `.level.json` file (ADR-0054). It holds:

- the environment: sky, fog, wind, exposure;
- entities with ids, parents and transforms;
- typed components: a glTF model, a light, fog, decals, wet areas, particles, a trigger, a loose physics object, a prefab (ADR-0078);
- `game` tags, which only the game reads.

```cpp
DAI_TRY_ASSIGN(scene::Level level, scene::LoadLevelFile(assets / "Factory/Factory.level.json"));
m_level = std::make_unique<scene::LevelInstance>(*scene, "Factory/Factory.level.json");
m_level->Build(level);
```

`LevelInstance` makes the entities and keeps them in step with the file's data: the editor uses its `Sync` for every edit. Paths in a level are relative to the level's file, and every asset path is relative to `assets/`. A loading screen loads `scene::LevelModels(level, path)` on the workers first (`AssetLibrary::LoadModelAsync`), as the sandbox does.

## 3. Building levels in the editor

`apps/editor` (development builds) edits level files with the game's own renderer as its viewport (ADR-0055). Its shortcuts are listed in the README and under F1. For a game, the parts that matter are:

- **Models** come from Blender as glTF. Drop them on the editor's window to import them, and drag them from the asset browser into the view.
- **Lights** are in physical units: candela and lumens, kelvin, EV for exposure (ADR-0043). Create > Light presets has candles, buzzing tubes, failing lamps and more. Profiles (IES), cookies and power circuits are in ADR-0057.
- **Dressing:** decals, wet areas with puddles, fog volumes, particles and weather. The paint tool (B) stamps decals and wet patches along a stroke (ADR-0078).
- **Prefabs:** Edit > Make prefab saves a group of entities as a `.prefab.json` that levels place, such as the factory's alarm beams.
- **Materials:** click a surface, and the Materials tab edits its material live. Saving writes it back into the model's glTF file (ADR-0079).
- **Lifts and platforms:** "Add a component > Mover" gives an object stops (ADR-0218). Outlines show it at each stop, and *Try the ride* takes it along while held. What hangs from it in the hierarchy goes with it; put loose objects on it, not under it in the hierarchy. *Goes by itself* makes it go back and forth. Its tags make it a lift (ADR-0219): `lift` on the mover, `lift_button` and `lift_door` on its buttons and doors, which name the lift and their stop; `Factory/LiftGallery.level.json` is one to copy from.
- **Ladders:** "Add a component > Ladder" gives an object rungs to climb (ADR-0220): its first rung, their spacing, its lean, and the floor at its top. Outlines show the rungs over the model, and a box where one stands at each end, red where there is no room. `Manor/LadderGallery.level.json` has two, climbed for ever by mannequins (`"ladder"` in their tags). The player gets on with the action button (ADR-0240) and the dead climb them too. Tick "Flat treads" for steps too deep to close a hand on, as a library ladder's: the hands then hold the rails.
- **Ways off the floor (ADR-0224):** "Add a component > Link" is a way the dead take where the floor stops: a window climbed through, a drop, or a vent crawled through. Put the object on the floor where the way starts, and set where it leads; the green line shows it. A ladder with a floor at its top is one by itself. "Walkers go round it" on a loose object has them go round it where it lies. "Navigation" in the status line says how many of the ways are joined: one with an end off the mesh is taken by nobody. `Manor/WaysGallery.level.json` has one of each.
- **Things in the way (ADR-0225):** a loose object without "Walkers go round it" is one the dead walk through and push aside, silently: keep that for what weighs about 15 kg at most. `Manor/PushGallery.level.json` has a row of chairs, a crate and an open door in the way.
- **Scares:** a trigger box plays a `.sequence.json` when the player walks in. Its "Edit its sequence" button opens the sequence as a timeline of cues: sound, light, power, particles, camera moves, shakes, mix, subtitles, rides, events (ADR-0071, ADR-0079). Play previews it in the view.
- **Characters in a sequence:** eight cues tell somebody what to do, by name: `her` for the player, or an entity's name for anybody whose model has an `actor.json` in its folder (ADR-0246). `walk` goes to a point and `turn` faces something; `look` moves the eyes and the head; `act` plays a clip, or only from the waist up; `say` plays a line with its lips, its expression and its subtitle; `face` changes the expression; `take` and `put` are for a thing named in the level. They can overlap: a walk, a look and a line at once.
- **Blocking out:** Create > Block out places boxes, walls, floors, stairs, ramps and pillars the game walks on, to try a room before modelling it (ADR-0115).
- **Prefab copies** can each move, relight, swap or leave out a part of their prefab in the inspector; Apply to the prefab writes it for every copy (ADR-0113).
- **Sound:** drop a `.wav` or `.ogg` in the view for an ambient sound; Show > Hear the level plays it (ADR-0116). One that is all around, as rain or wind, needs an area in the inspector: it is even in both ears inside it, where a sound without one comes from its point (ADR-0234).
- **Effects:** right-click an effect in Assets > Edit, and change it while every emitter shows it (ADR-0114).
- **Seeing and placing:** Alt+1 to Alt+4 light the view (lit, unlit, lighting only, a lamp at the camera); Shift+1 to Shift+5 give the top, front and side views cut through the ceiling, and four panes; View > Snap to surfaces, End drops to the floor (ADR-0105, ADR-0108).
- **Checking:** Ctrl+Shift+C lists missing files, broken links and misplaced entities; the Statistics panel shows the frame and the level against their budgets (ADR-0111).
- **Alt+P** plays the level in the editor's window, Alt+S simulates it with the camera as the player; **F5** plays it in the sandbox as it is, saved or not (ADR-0110).
- **Ctrl+P** finds any command, entity, asset or setting; F1 lists every key and changes any (ADR-0112).

## 4. Gameplay

The engine runs what every level needs: physics, particles, lights and their animation, triggers and sequences, sound, AI perception. The game adds the rest in its own systems, which read and write components.

- **Game tags.** A level entity's `game` object (`{"kind": "door", "id": "3"}`) becomes `scene::Tags` on the entity. A model's node named `door;id=3` in Blender gives the same. The sandbox's `Factory.cpp` reads them once the level is made, and adds its own components: `Door`, `Pickup`, `Alarm`, zombies. A block tagged `door` is a door, a `key` tag locks it until the pickup of that key is taken, and `slide` makes it slide into the wall instead of rising (ADR-0141); `daidalos-engine-next-scripts/make_manor_greybox.py` builds the manor's grey box that way. A zombie's `creature` tag names its breed (`dog`) and `pack` the others it calls (ADR-0149). In a game with an inventory, as the manor, `pouch` gives two more slots, `item` with an `item` tag is any item by its id, and `item_box` is an item box, opened with the interact key (ADR-0150). A box tagged `map_room` with `room` and `floors` is a room of the map, and `map` with a `floor` tag that floor's map (ADR-0151). A `map_room` with `safe` set to 1 is a save room, playing the file its `music` tag names; `typewriter` saves; a pickup tagged `"difficulty": "hard"` is only there on hard (ADR-0152). A `puzzle_dial` (`puzzle`, `index`, `positions`, `position`, `axis`, `names`, `needs`) turns on the interact key; a `puzzle` (`id`, `solution`, `gives`, `unlocks`, `sequence`, `message`) is solved when its dials show its solution; `examine` says its `text`. A block's `surface` is what it sounds like (ADR-0153). A box tagged `creak` on a floor is loose boards, which creak under who does not go slowly; a `house` event `sound` whose `target` names them creaks them with no one there (ADR-0213). A `switch` cuts its `circuit` (ADR-0183), and a `fuse_box` feeds some: `wings` (`"west upper"`) in the order they are lit, a tag of each wing's name with its circuits, and the `item` it takes; `fuse_in_box` with its `way` is a fuse seen in it once there. Each wing needs its words, `message.fuse.<wing>` (ADR-0216).
- **A heavy thing** (ADR-0239): an object tagged `heavy`, with `slide` the metres it goes along its own +X (the other way when negative). She pushes it from behind its other end with the action button kept down. It needs a body, room to stand there (0.6 m), and a floor clear along its way; a decal of scrapes on that side tells of it. `secret` `true` on a `map_room` keeps the room off the map until she has been in it.
- **Doors that do not latch** (ADR-0239). In the manor, a door on hinges that was opened once no longer latches: pulled shut, it opens to her body, slowly at a walk and with a bang the dead hear at a run. `latched` `false` makes one so from the start. With the action button kept down, she holds the knob: the leaf goes with her as she walks, slowly and more quietly, and stays ajar where she lets it go; near its frame it shuts. Firing or aiming lets it go. A press opens the rest of the way one that is ajar, her body pushes it on the way it opens, and the dead throw it open. Her hand goes to the leaf's knob: what stands out most by its free edge, between 0.9 and 1.05 m up.
- **Locks, bolts and needs** (ADR-0208). A door's `key` lists what opens it, separated by spaces: keys by name (`raven`), items (`crest`), or a name some puzzle `unlocks`. `bolted_from` (`"10,-4.5,-26"`) is a point on the side its bolt is drawn from. A `puzzle_dial`'s `needs` lists items (`key.valve`) and files to have read (`file:gauge_sheet`). Each needs its words: `message.locked.<lock>`, `message.key_discarded.<lock>`, `message.needs.<need>`, with a dot for the colon.
- **Characters lent to scenes.** Give an entity a `scene::Role` (ADR-0246) and stop moving it between `taken` and `given`. `Scene::OnStage` says whether a scene has it, `Scene::InCinematic` whether the player plays. A `model` in the role stands in for the character while a scene shows it.
- **Events.** A sequence's `event` cue ends up in `Scene::TakeEvents()`, which the game reads each frame: `checkpoint`, `stinger`, anything the game defines.
- **Bodies that react and get up (ADR-0221).** A model with a ragdoll file beside it takes `scene.StrikeBody` where a blow lands and `scene.LetLimbHang` for a limb that no longer obeys; its clips go on under both. One that fell gets up with `scene::FindWayUp` and `scene::RaiseRagdoll`, given clips that begin lying down. In a level, one of the dead takes `rests`: the seconds before it gets up again, 0 to stay down.
- **The fight with the dead (ADR-0222).** A character with the clips `leap` and `grab` lunges and takes hold; one with `crawl_wait`, `crawl`, `crawl_attack` and `fall_front` crawls on once a leg is gone; `scripts/make_dead_clips.py` makes them for the manor's. A door on hinges is banged on when shut in their face and gives after `game::kDoorHolds` blows; one that is locked or sealed never does. `knife` and `flash_grenade` are items a level lays as any other (`"kind": "item"`).
- **More of the house's acts (ADR-0223).** `bleed` starts a decal that flows, `sway` swings what hangs, `flicker` makes a circuit or a flame falter. A decal flows when it names a `flow` image; `scripts/make_house_acts.py` makes both images. What hangs is a loose object with a `point` joint that has `limits`, its body kept clear of the ceiling. `+manor.scene Manor/HouseGallery.level.json +house.restless true` shows all three in twenty seconds.
- **Physics.** Jolt (ADR-0018). `scene.Physics()` casts rays and moves the player's character. A character goes with the kinematic body it stands on (ADR-0217): a lift, a platform or a sliding wall is a level entity with a `mover` (ADR-0218), sent to its stops with `scene::SendMover` or a `ride` cue, and `Scene::TakeMoverEvents()` says where it left, arrived or was blocked; move other floors and doors in `Scene::CarrierSystems()`, which run before the fixed systems that move who is on them. `CharacterVelocity` is its own speed and `CharacterCarry` the floor's; tell its `Animator` how far it was carried with `SetCarried`. Loose objects in a level are dynamic bodies (ADR-0073): a box, sphere, cylinder, capsule or hull of their model, of a surface that sets how they rub, bounce and sound when they hit, roll and scrape (ADR-0125), and their joints hold them to each other or to the world: ball joints, hinges, ropes, glue and sliders, with limits, motors and a force that breaks them (ADR-0126). `Scene::Blast` throws them; sequences can blast, push, release held bodies, break joints and drive motors; a static box can be a conveyor (ADR-0127). Bodies of the same `group` never touch: a chain and what hangs from it. The physics gallery (`daidalos-engine-next-scripts/make_physics_gallery.py`, ADR-0128) shows all of it, a room per theme.
- **Navigation and AI.** A navmesh built from the level (ADR-0069). Perception hears noises along it and through walls and doors, by what they are made of (ADR-0211), and sees by the light that falls on the player, against what its game calls plain light (`litLux`, ADR-0216), and a utility chooser picks behaviors (ADR-0070). `scene::Hunter` puts them together for a body that patrols, searches, stalks and chases; the game moves the body and strikes its blows (ADR-0202). `scene::WalkAmongOthers` keeps them out of each other's way (ADR-0210) and has them walk in curves (ADR-0212): call it for each on every step, then `Scene::Walkers()->Step` once. `Animator::SetFootwork` has a body's feet stay where they stand, its stride follow its speed, and its turns on the spot be stepped (ADR-0214): the game only moves the body and plays its walk or its stand. Its feet are also set on the ground of the level, on the treads of stairs and as slopes lie (ADR-0215); without a walk in its options, they are only that, for a body with blended clips. `SetGrounded(false)` leaves them to the clips. `SetClimber` measures a person's body for climbing ladders (ADR-0220): `scene::LadderInReach` finds an end to get on at, `scene::StartClimbing` begins, and the game sets the `Climber`'s `wanted` speed, plays its contacts' sounds and removes it once done. A walker with `ways` in its `HunterBody` also takes the level's links (ADR-0224): when its stride `crosses`, the game puts it on, a `Climber` for a ladder and a `scene::Crossing` for the rest, one at a time (`scene::IsTaken`).
- **Sound.** `scene.Sounds()` plays clips at entities, through Steam Audio's occlusion, reflections and pathing (ADR-0065, ADR-0066), on buses with snapshots (ADR-0067). The score is layered by tension (ADR-0068).
- **Input** goes through actions, so that players can rebind keys and pads (ADR-0076). The sandbox's `Controls.cpp` declares its actions and their default bindings.
- **Saves** are `key = value` text (ADR-0072). The engine saves what it owns: level entities by id, and others by a `SaveKey` given when the level is made. The game adds its own keys. Call `scene::RememberAsMade` once the level is built: a save then keeps only what play changed.
- **A level that changes after a release** must still take the saves made before (ADR-0204). What untouched things look like or where they stand can change freely. When something a save knows by name is renamed, removed or added (a door, a pickup, a lamp, a loose object, one of the dead), say it in a new entry of `<level>.saves.json` beside the level: `{"changes": [{"renamed": {"Cellar door#0": "Wine door#0", "42": "57"}, "moved": [], "removed": [], "added": ["Ruby#0"]}]}`. A thing goes by its name and its count, or by its id for a level entity without a role. An entry that was released is never edited. For the manor, `ManorSavesTest` fails until it is said, and writes the new list to keep.
- **Text** goes through text tables in `assets/Text/<language>.json` (ADR-0075), for menus, subtitles and captions. `scripts/check_text_keys.py` checks that every key the game uses exists.
- **The interface** is drawn with the engine's `ui::` widgets on a canvas, in a font baked into a distance field (ADR-0027). The sandbox's `Hud.cpp` and the shared `apps/game/src/Menus.cpp` are examples.
- **A new game** is a `game::Rules` run by the shared `game::Shell` (ADR-0140), which brings the menus, options, loading screen, saves' keys, photo mode and captions. It names its settings' prefix, title, first level, text and saves in a `GameIdentity`. `apps/manor` is the smallest example: an identity and a `main`. A game's own screen, such as the manor's inventory, comes through `WantsScreen` and `DrawScreen`: the shell stops the game for it as for its pause menu (ADR-0150).

## 5. Content pipeline

- **Models:** glTF 2.0, `.gltf` or `.glb`. Materials use `KHR_materials_*` (clear coat, sheen, transmission, volume, IOR, emissive strength). The engine's own values go in the material's extras: `surface`, `porosity`, `height`, `light`. A node's extras say what casts its shadow (ADR-0244): `{"shadow": "none"}` on a detailed mesh, `{"shadow": "only"}` on a plain, closed one a few millimetres inside it. Morph targets on a skinned mesh are read with their names, a mesh's `targetNames` (ADR-0245); a model's parts share their weights by name, in `scene::MorphWeights` on its root. Their animation channels are not read.
- **Textures:** `texture-tool` converts images to KTX2 (UASTC, transcoded to BC7 or BC5 at load), packs relief into the metallic-roughness alpha, and builds flipbooks (ADR-0046, ADR-0064). `texture-tool unpack <file.ktx2> <out.png>` writes one as a picture again (ADR-0226).
- **The dead's look (ADR-0226, ADR-0227):** `scripts/make_dead_look.py` makes the models and textures of the manor's dead: `butler` is the first look, `butler_b` the second; `--draft <folder>` writes PNG files quickly, to look at. Run `scripts/make_dead_clips.py` after it, then `make_dead_look.py --third` for the third looks (`butler_c`). `Manor/LookGallery.level.json` shows the butler moving, `Manor/DeadGallery.level.json` all eighteen.
- **The dead's movements (ADR-0228):** `scripts/make_dead_moves.py <folder of .bvh files>` puts recorded walks and stances on them, after `make_dead_look.py`; run `make_dead_look.py --third` after it. Its table `WHO` says who moves how: a style of the 100STYLE dataset for `walk`, for `hurry` and for `wait`, and how bowed. A model with a `hurry` clip wanders at the pace its `walk` was made at, and hurries when it hunts; one without walks as before. A walk may have any number of strides (`Footwork`).
- **What no clip has (ADR-0235):** `Animator::SetLiveliness` gives a body a breath, twitches, a head and arms that weigh, and an uneven pace in the clips it names; `SetLivelinessWeights` says how much of it shows as the game goes on. Name no clip there that the game times, such as a blow.
- **The dead on the floor (ADR-0229):** `scripts/make_dead_downs.py <folder of .bvh files>` puts generated movements on them for the crawl, lying in wait, the drop to the floor and getting up, after `make_dead_moves.py`; run `make_dead_look.py --third` after it. Its table `CLIPS` says who moves how: a movement of SprongMotion-100K, the seconds of it, how fast, left and right exchanged or not. It prints what it made of each.
- **Hair (ADR-0155, ADR-0230):** a material with `"extras": {"shading": "hair"}` has strands that run down its texture and soft edges, made from its alpha; it needs no tangents in the file. `"locks"` in the table `WHO` of `scripts/make_dead_look.py` grows one of the dead matted locks: how many, how long, the colour, the parting, which way it hangs, and the bare patches. After it, run the three scripts of the movements again, then `--third`.
- **Hair that swings (ADR-0231):** name a model's bones `hair_<lock>_<link>`, one under the other from the head, with the last at the tip, and skin the hair to them; the engine moves them, no clip needed. Nodes named `hair_ball_<n>`, under the head, the neck or the chest, are balls that the hair stays out of, as wide as their scale. `scripts/hair_bones.py` makes both. For the dead, `"chains"` in the table `WHO` of `scripts/make_dead_look.py` says how many. The heroine's model has its own.
- **Effects:** `.effect.json` and `.ribbon.json` files, read again when they change while the game runs (ADR-0053).
- **Not done yet**, and why:
  - Mesh optimization (meshoptimizer): the factory's 23,000 triangles cost under a tenth of a millisecond to rasterize, so there is nothing to gain yet.
  - BC6H for HDR textures: there are none.
  - Streaming: the factory fits in memory and loads in one go.

  Each will come with the content that needs it (ADR-0081).

## 6. Shipping

- `cmake --preset windows-msvc-shipping`, `cmake --build --preset windows-msvc-shipping`, then `cpack --preset windows-msvc-manor` or `windows-msvc-factory` builds a game's archive (ADR-0038, ADR-0203). It holds the game, its assets and those of `assets/Shared`, the settings files, the licences and the third-party notices, and leaves out the debug overlay, the editor, the tools and the tests. The `windows-msvc-engine` presets make the editor's, with the tools and a starter level.
- What a game names lies in its own folder of `assets/` or in the shared ones: `scripts/check_asset_case.py` fails on a path into another game's.
- A merge into `main` that raises the version runs the release workflow (ADR-0200). It builds and checks the Windows and Linux archives and publishes a GitHub release. It also keeps the Windows PDBs apart, for crash reports of that build (`crash-report --symbols`, ADR-0080).
- An archive is checked by unpacking it in a fresh folder and starting its program from there (`scripts/check_package.py`).
- How a game runs is measured by flying it through sequences: `python scripts/profile_flight.py --sequences Manor/Sequences/hall_tour.sequence.json --build build/windows-msvc-shipping --from-root` prints frames a second, the slowest hundredth, late frames, GPU time and render scale by room (ADR-0168), then the GPU's passes by room, and what the slowest frames spent more on (ADR-0206). A new piece of work gets a `DAI_PROFILE_SCOPE`, not each item of its loop.
- How a game plays is filmed without touching the keyboard: `manor +manor.menu false +input.script moves.input +record.directory film` plays the file's timed input (`1.0 down W`, `3.5 tap Space`, `4.0 look 600 -80 0.5`, by the controls' names in config files), records every frame of it and quits at its end (ADR-0177). The script's clock waits during cutscenes and pauses, and its events never leave the program.
- How a game went is played again: `manor +run.record runs/today.run` writes the run as it is played, and `manor +run.play runs/today.run` plays it again, from the same start, and hands the game over at its end (ADR-0205). A file that a crash cut short holds the frame that crashed. What is not as it was is logged as an error, by name, with the frame. Another build may play a run otherwise, and says so.
- Whether a level can be walked whole is asked of the bot: `manor +manor.menu false +manor.bot true` plays it, in a minute or two, and logs each room, thing, puzzle and door it could not come to, with why (ADR-0209). Add `+bot.drawn_every 1` to watch it. CI runs it as `manor.smoke.bot`: a change to the level that closes a way fails there.
- What playtests showed is looked at over the map: play with `+playtest.record true`, then `python scripts/view_playtests.py <saves>/playtests/manor` makes one page, `playtests.html`, of all the runs. The files stay on the machine.
- When a player's game crashes, a report appears beside the dump in `crashdumps/` at the next start, and the menu says so. The player decides whether to send it: the engine sends nothing.
