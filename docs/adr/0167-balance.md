# ADR-0167: Balance

- **Status:** Accepted
- **Date:** 2026-12-03

## Context

Manor step 30.2 (`docs/proposals/manor.md`): "Ammunition and healing counts per room, and two difficulties. Playthroughs scripted to check that the house can be finished with what it holds. The owner's own playthroughs for the feel."

The house was built room by room (ADR-0161 to ADR-0165), and each step put down what seemed right for its rooms: 11 boxes of handgun rounds, 4 of rifle rounds and 7 first aid in all, for 30 creatures. Nobody had counted whether that is enough. The hard difficulty was a setting (`manor.difficulty hard`, ADR-0152) that changed one thing, the ink ribbon a save takes, and no menu offered it.

## Decision

**Two difficulties, normal and hard** (`apps/sandbox/src/Balance.hpp`). Hard is normal with less in it and more to lose:

- **the house holds less**: a pickup the level tags `"difficulty": "normal"` is not there on hard (the tag was only read for `"hard"`, the ink ribbons);
- **every blow takes half as much again**, rounded up (`BlowTaken`): one of the dead takes 18 instead of 12, a hound 15 instead of 10, the master 45 and then 53 instead of 30 and 35;
- **a save takes an ink ribbon**, as before (ADR-0152).

The creatures are the same, as many and as strong: a hard game is learnt on a normal one.

**The difficulty is asked when a new game starts**, on a screen of the shell (`Screen::Difficulty`, `game::DrawDifficultyMenu`) with a line that says what each one is. A game without difficulties starts as before (`Rules::Difficulties`). The level waiting behind the menu is built for normal: choosing hard builds it again. **A save keeps its difficulty** (`save.difficulty`), and a level built for a save takes the save's, whatever was asked: it is the game's from there on, so starting over after a death stays on it.

**What each room holds** is one table, `manor_balance.py` in the scripts repository: boxes of handgun rounds, boxes of rifle rounds and first aid, on normal then on hard. `make_manor_greybox.py` tags from it and `audit_manor.py` checks the level against it.

| Room | Normal | Hard |
|---|---|---|
| Front court | 1, 0, 0 | none |
| Entrance hall | 1, 0, 0 | 1, 0, 0 |
| Dining room | 1, 0, 1 | 1, 0, 0 |
| Kitchen | 1, 0, 0 | none |
| Pantry | 1, 0, 0 | 1, 0, 0 |
| Groundskeeper's office | 0, 0, 1 | 0, 0, 1 |
| Drawing room | 1, 0, 0 | 1, 0, 0 |
| Library (and the rifle) | 1, 0, 1 | 0, 0, 1 |
| Study | 1, 0, 0 | 1, 0, 0 |
| Conservatory | 1, 0, 1 | 1, 0, 0 |
| Garden | 1, 0, 0 | 1, 0, 0 |
| Kennels | 0, 1, 0 | 0, 1, 0 |
| Portrait gallery | 0, 1, 0 | 0, 1, 0 |
| Master bedroom | 1, 0, 0 | 1, 0, 0 |
| Bathroom | 1, 0, 0 | none |
| Nursery | 1, 0, 0 | 1, 0, 0 |
| Linen room | 0, 0, 1 | 0, 0, 1 |
| Cellar corridor | 1, 0, 0 | 1, 0, 0 |
| Wine cellar | 1, 0, 0 | 1, 0, 0 |
| Boiler room | 1, 0, 0 | none |
| Cellar workshop | 0, 1, 1 | 0, 1, 1 |
| Chapel | 1, 1, 1 | 1, 1, 1 |
| **The house** | **17, 4, 7** | **12, 4, 5** |

Since ADR-0239 the hidden room behind the library adds 0, 1, 1 on normal and 0, 1, 0 on hard. No one has to find it, so the counts below were made without it.

A box of handgun rounds is 12, a box of rifle rounds 10, first aid gives back 50 of 100. Normal gained six boxes over what the house held: at the gate beside the flashlight, on the dining table, on the kitchen's table, by the library's fire, on the study's mantel and on the conservatory's staging. The rooms where a save is made keep their first aid on both difficulties, and so does the room before the master.

**Playthroughs are counted, not played** (`sandbox::PlayThrough`). A playthrough is a list of rooms in the order they are walked, each with what it holds and who is in it, and a way of playing:

| Player | Shots that land | Of those, to the head | To a weak point | Blows taken per fight |
|---|---|---|---|---|
| steady | 0.7 | 0.2 | 0.6 | 0.4 |
| marksman | 0.9 | 0.5 | 0.9 | 0.15 |
| poor | 0.55 | none | 0.4 | 0.6 |

- In each room its creatures are fought, then what it holds is taken. The chapel's is taken first: its fight starts once she is well inside.
- A player who avoids walks round half of the dead, and takes half a fight's blows from each one passed. Hounds outrun her and the master is the way out: they are always fought.
- A hound is harder to hit (the aim times 0.8) and strikes half as often again. The master's fight gives four times a fight's blows, spread over it.
- The handgun is used while it has rounds, the rifle on the master and when the handgun is empty. First aid is used at 40 or under, or before a blow that would kill.
- Nothing is thrown: shots and blows are their averages, so the same player gives the same playthrough.

The weapons, the breeds, the head's factor and the player's start are read from the game's own code and tables, so the count follows them when they change.

**The manor's playthroughs** (`ManorBalanceTest`) read `Manor.level.json`: rooms from the map's cells, doors and their keys, puzzles and what they open, pickups by difficulty, creatures by room. Two scripts are written in the test, every room (29) and the short way (16), and each is first checked against the doors: a room is only entered through a door whose key is held.

| Difficulty, way, player | Ends | Left: health, handgun, rifle, first aid |
|---|---|---|
| normal, every room, steady | finished | 77, 42, 28, 3 |
| normal, every room, marksman | finished | 56, 117, 35, 6 |
| normal, every room, poor and avoiding | finished | 65, 54, 19, 2 |
| normal, short way, steady | finished | 89, 36, 18, 1 |
| normal, short way, marksman | finished | 78, 72, 25, 3 |
| normal, short way, poor and avoiding | finished | 87, 40, 9, 0 |
| normal, every room, poor, fights everything | out of rounds in the kitchen | |
| hard, every room, marksman | finished | 69, 57, 35, 3 |
| hard, every room, steady and avoiding | finished | 61, 48, 28, 0 |
| hard, short way, marksman | finished | 52, 36, 25, 2 |
| hard, short way, steady and avoiding | finished | 33, 30, 18, 0 |
| hard, every room, steady, fights everything | out of rounds in the pantry | |
| hard, every room, poor and avoiding | out of rounds in the pantry | |

What the test holds the house to:

- on normal, a steady player who fights everything finishes, never with fewer than 6 rounds in hand, and not with more than six boxes left;
- on normal, a poor shot finishes by walking round what can be walked round, and does not by shooting everything;
- on hard, a marksman finishes, and so does a steady player who avoids; a steady player who shoots everything does not.

**With the 30.1 house the steady player ran out of rounds in the kitchen.** From the gate to the kitchen there are six of the dead, at about six shots each for that player, and there were 24 rounds: the 12 she starts with and the hall's box. That is what the six boxes answer, four of them on that way.

**Going on with a game.** Three things were missing or wrong, and the difficulty made them matter:

- **The main menu has "Continue"** when there is a last save (`checkpoint.save`, which a typewriter and a checkpoint both write). It builds the level on the save's difficulty.
- **Death offers "Continue" from the last save**, with its room and its time, and "Start over". It used to offer only "Try again", which started the game over even after a save.
- **The quick-save key does nothing in a game that saves at places of its own** (`Rules::QuickSaves`): it went round the typewriters and their ribbons. Quick load loads the last save.

**The same level built again shares what was loaded.** A restart builds the new scene while the old one is still shown, and each scene had its own `AssetLibrary`: every model and texture was read and made a second time. For the house that is 25 seconds, 1.9 GB of video memory twice, and about 3000 of the 4096 slots shaders reach storage buffers through, twice: the second scene's buffers found none left, the frame failed and the game quit. So "Try again" has not worked in the manor since the house grew past half the slots, and nothing tested it.

- A scene can be made with another's library (`Scene::SharedAssets`), which lives until the last scene holding it is gone. `Shell::Restart` does so: the level is found, not loaded.
- A restart of the house takes 5 seconds instead of about 27, and holds nothing twice.
- The loading screen is shown for a frame before the build, which now happens in one frame.
- The slots are 8192, and `rhi::MemoryStats` counts them (`bufferSlotsUsed`, `textureSlotsUsed`): the shell logs them when a level is built, and the developer tools show them.

**Settings for tests and films**, since nothing may press a key: `game.save_directory` puts the saves elsewhere than beside the executable; `<prefix>.screen` shows the main menu or the difficulty screen at the start; `<prefix>.new_game <difficulty>` starts a new game as the menu does; `sandbox.checkpoint_after <seconds>` saves the checkpoint by the clock.

## Consequences

- **Seen**, from recordings with no key pressed (`stage_scene.py`), saves in a directory of their own:
  - the six new boxes, each in its place on normal; on hard the gate's stand and the kitchen's table without theirs, and the ink ribbons by the typewriters;
  - the main menu with "Continue" first; the difficulty screen in English and French;
  - a death in the dining room on hard, with a save made before: "Last save: Front court", its time, Continue, Start over, Quit.
- **Tested:**
  - `BalanceTest`: what a tag keeps on a difficulty; a blow on hard; a playthrough starts as the game starts the player and counts its shots; it stops where the rounds ran out; first aid is used before the blow that kills; the dead can be walked round, not what runs faster or has a hide;
  - `ManorBalanceTest`: the house holds what the table says on each difficulty, and nothing is only there on hard but ink ribbons; the two scripts respect the doors and their keys; the thirteen playthroughs above; each difficulty has its name and its line in every language;
  - `audit_manor.py` checks every pickup against the table by room and difficulty;
  - `manor.smoke.save` saves on hard and `manor.smoke.continue`, asked for normal, must go on from it on hard; `manor.smoke.new-game` starts a new game on hard and fails unless the level is built again without an error;
  - `ApplicationScene.ASceneThatTakesAnothersPlaceSharesWhatItLoaded`: the second scene finds the first one's model, takes no slot, and draws it after the first is gone.
- **Not tested:**
  - **Nothing was played.** The players of the model are guesses: how often a shot lands, how often one of the dead reaches her. The counts say that the house can be finished with what it holds if those guesses are near; they say nothing of how it feels. That is the owner's playthroughs, the third line of the step, which are still to come. The table is one file and the test names the room where a player runs dry: a count is changed, the level built, the test run.
  - The model has no time in it: no reload under pressure, no door that will not open fast enough, no two of the dead at once. A room with three of them is three fights in a row.
  - The buttons were seen, not pressed. Starting a new game on hard and going on from a save were run through settings, which take the same path after the button.
  - The master's numbers (ADR-0165) are still their first values. The model gives him four fights' worth of blows; nobody has fought him.
- **Left as it is:**
  - Only the last save can be gone on from. A typewriter's three slots are written, and nothing lists them to load one.
  - "Quick save" is still in the manor's list of controls, where it does nothing.
- **Found on the way:**
  - **A restart of the house failed**, as told above. When it did, the game logged its shutdown and the process stayed until it was killed. With the cause gone this was not seen again, and why a failed frame left the process hanging was not found.
  - The factory's props have their foot 0.35 over their origin, as its floating pickups wanted. On the manor's furniture the flashlight at the gate, the two pouches and the ink ribbons floated that much: they are set down.
  - The doctor's journal lay exactly under the study's desk lamp (ADR-0166 took its place from the furniture's bounds, and the lamp had the same). It lies before the chair.
  - The line "You are dead." of the HUD showed under the death screen's title, which says it.
