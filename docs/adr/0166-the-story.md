# ADR-0166: The story

- **Status:** Accepted
- **Date:** 2026-12-03

## Context

Manor step 30.1 (`docs/proposals/manor.md`): "Notes and files in English and French. Four short scenes: the arrival, the first zombie, the boss appearing, the escape. They are sequences with camera flights and captions. The credits screen with every CC-BY author."

The house was finished as a place (ADR-0162 to ADR-0165) and said nothing about itself. Its notes were hints for its puzzles, each a line shown for a few seconds (`examine`, ADR-0153). Its dead all stood waiting, and its boss woke without a word. The game ended on a single subtitle. No screen named the two authors whose licence asks for credit (the dog's, ADR-0149, and the factory zombie's, ADR-0119).

Everything in the story is the project's own.

## Decision

**What happened at Valcourt.** The doctor's wife was dying. The masons who mended the chapel's vault opened the founder's tomb and found him whole after two hundred years, lying in something thick and gold. The doctor tried it on his hounds, then gave it to his wife. She was well for ten days, then hungry. The butler served the doctor's sealed bottles at the midsummer dinner. The nurse sent the two children away to her sister, who hired the investigator, and went back down for her mistress. The doctor laid his wife in the chapel, took what was left, and had the door held by the boiler's valves.

The story fits what the house already held: the photograph of a mother, a father, a daughter and a son, the clock the father wound, seven hounds, a nailed coffin, the valve handle in the kennels' last cage.

**It is told by eleven files**, each a page or two, in English and French:

| File | Where | What it gives |
|---|---|---|
| Letter from J. Morel | carried from the start | why she is here |
| The cook's orders | kitchen, the work table | the dinner, the sealed bottles |
| Kennel book | groundskeeper's office | the hounds, and where the valve handle is |
| An unfinished letter | drawing room, the card table | the dinner seen by a guest |
| The doctor's journal | study, the desk | the tomb, the hounds, his wife |
| Hélène's letter | master bedroom, her night table | what she became, and what she asked |
| A child's page | nursery, the low table | the children |
| Agnès's letter | linen room | the children sent away, the nurse gone down |
| Cellar book | wine cellar, the table | the butler's bottles |
| The doctor's last page | boiler room, by the valves | what waits in the chapel |
| The founder's stone | chapel, the open tomb | where it came from |

- **A file is read on a screen of its own and kept** (`apps/sandbox/src/Files.cpp`, `FilesScreen.cpp`). An `examine` entity with a `file` tag opens the screen at that file: a list of what was read, in the order found, and a sheet with the file's title and its body, broken to the sheet's width, fourteen lines a page. The inventory has a "Files" button once there is one.
- A file's texts are the keys `file.<name>.title` and `file.<name>.body`; a line feed ends a paragraph.
- The player's `files` tag names what she carries from the start. Saves keep the files read.
- **A file not yet read glints** in the flashlight's beam, as items do (ADR-0150): a sheet among a table's things is found by it.
- The font's default characters gained Œ and œ, which Latin-1 lacks. French puts no-break spaces before its double punctuation.
- The puzzles' notes stay lines: they are hints, not reading.

**Some of the dead lie on the floor** (`lies`, `rises_within`). One so tagged is seen where it lies, in the first pose of its get-up clip, and does nothing. It gets up when the player comes within its distance on its floor, when it is shot, or when a sequence says `wake` and its `wakes` name; then it comes for the player once the clip has played. Three of the house's dead lie: in the hall, in the servants' corridor and in the cellar corridor.

- Its capsule stands over where it lies, so a shot counts when it passes within 0.2 m of one of its bones, and nowhere else.
- The clip (Quaternius' `LayToIdle`) was in the civilians' models since ADR-0148 and was never played.

**The four scenes** are sequences written by `manor_story.py` (scripts repository), each a camera flight with the investigator's lines as subtitles:

| Scene | Played by | What it shows |
|---|---|---|
| The arrival, 11.5 s | the menu's "New game" (`GameIdentity::opening`, ADR-0086) | the house from over the gate, down to her in the court |
| The first of the dead, 5.8 s | a trigger inside the front door | who lies beside the staircase gets up and comes |
| The boss, 3.4 s | the chapel's trigger (ADR-0165) | him rising before the altar |
| The escape, 11 s | the boathouse's trigger | out by the boat arch and over the lake, a fade, the end |

The player waits during a scene, the house does not (ADR-0086). The menu key ends a flight, and the sequence's other cues still play: who was to get up gets up.

**The credits** (`apps/game/src/Credits.cpp`) are a screen of the shell, for every game: a button on the main menu and on the screen that ends a finished game. Their content is `assets/credits.txt`: parts under headings, which are text keys, and lines of names, works and licences, which read the same in every language. Taller than the screen, they stand a moment, roll, and come round again.

- The two CC BY authors are named with their works and the licence's address: "Zombie Dog" by LostBoyz2078 and "Zombie Hazmat" by LxNazarov.
- Those who ask for nothing are named too: MakeHuman and MPFB2, Quaternius, Poly Haven, ambientCG, the painters, the typeface, the libraries.
- The author signs SBX.

## Consequences

- **Seen**, from recordings on Ultra with no key pressed (`stage_scene.py`):
  - the arrival, filmed in place of the menu: the lit house in the rain, the three lines, her back in the court;
  - the hall, started inside its trigger: the body beside the staircase, "Sir? Are you hurt?", he gets up and walks at the camera, the game goes on;
  - the chapel, started inside its trigger: he rises before the altar, "Doctor Valcourt?", the game goes on as he comes;
  - the boathouse, started inside its trigger: the flight through the arch, the three lines, the fade, the end's screen with its Credits button;
  - the files' screen in English and French, one and two pages; the credits, rolling and coming round;
  - one that lies gets up when the player starts 1.9 m from it, and when a sequence's shot lands on its body.
- **Tested:**
  - `FilesTest`: a text breaks at its spaces to the width, line feeds end paragraphs, pages are whole, a file is kept once;
  - `ManorStoryTest`: every file the level gives has a title and a body in both languages, the French not the English; the four scenes have one camera and their lines in both languages, three of them a trigger, and the escape ends on `exit` under a fade; every name a trigger's sequence wakes is some creature's, and who lies has a get-up clip and something that gets it up;
  - `GameCreditsTest`: the credits' text is read into parts; they stand, roll and come again; every part has its heading in every language; **every author the assets' `LICENSE.md` files credit under CC BY is named with the work**;
  - `FontData`: the font has œ, Œ, the no-break space and «;
  - `manor.smoke.first` starts inside the hall's trigger and fails unless who lies there gets up;
  - `scripts/check_text_keys.py` knows the files' keys, the levels' `file` tags and the credits' headings.
- **Not tested:**
  - Nothing was played with keys. The arrival was filmed through `manor.sequence`; that the menu's "New game" plays it is the shell's code the factory's opening uses, and was not seen for the manor.
  - No file was picked up by walking to it: the screen was opened by a setting, with the files given. Whether each sheet is easy to see on its table, and reached, is not known. Their places were taken from the furniture's bounds.
  - The glint of a file not yet read was not seen: it needs the flashlight turned on it.
  - Nobody read the eleven files in the order the house gives them. The texts were not read by a French proofreader.
- **Not credited, because not recorded:** the factory's free textures and sounds (`assets/Factory/LICENSE.md` says their site and licences "are not recorded yet"). The credits cannot name what the repository does not know. This is to settle before the release (step 30.3).
- **Found on the way:**
  - **A filmed sequence that ended the game never stopped filming.** The end's screen stops the scene, and the sequence with it: the recording waited for an end that could not come, and wrote 25,000 frames before it was killed. A recording now ends three seconds after the end's screen comes up.
  - `TextTable::Languages` takes every JSON file of `assets/Text` for a language: the credits are a text file at the assets' root.
  - The arrival's second line said that no window was lit. The recording showed candles at every window: the line was written again from what is seen.
- The files' screen draws its sheet as a flat colour, in the interface's typeface. A paper texture and a handwriting face would make them letters; no step plans it.
