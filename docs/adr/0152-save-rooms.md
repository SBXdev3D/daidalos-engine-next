# ADR-0152: The save rooms

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 26.4 of the manor (`docs/proposals/manor.md`):
- a typewriter that saves, with unlimited saves on the normal difficulty;
- the calm theme, and no monster entering;
- the manor's save file, built on `SaveGame`.

The grey box has three save rooms, each with a typewriter's table and, since ADR-0150, an item box. Saves (ADR-0072) are written by the factory's `SaveGame`. The shell's main menu continues from `checkpoint.save`, and its quick load reads `quick.save` or the checkpoint.

## Decision

- **Safe rooms:** a room of the map (ADR-0151) tagged `safe` is a save room, and its `music` tag names its theme. The grey box tags the groundskeeper's office, the linen room and the cellar workshop.
- **Nothing hunts in one:**
  - a player inside is not seen by the zombies;
  - their noises from inside are not heard;
  - a zombie whose way leads into one stops at the door.
- **The music:** inside, the tension score falls to silence and the room's theme fades in over two seconds, and back out on leaving. `make_safe_room_music.py` synthesizes the theme: eight soft chords and a few high notes over a 32-second loop, its tails wrapped round so that it loops without a click. It is ours, as the factory's score is.
- **Typewriters:** an entity tagged `typewriter` opens the save screen on the interact key, within 1.8 m.
  - **Slots:** six, each showing the room and time of its save.
  - **Saving:** choosing a slot saves there through `SaveGame` and copies the save to the checkpoint, so the main menu's Continue and the quick load pick up the newest save.
- **Summaries:** every save now says where and when it was made (`save.room`, `save.when`), read back by `ReadSaveSummary`.
- **The difficulty:** `<game>.difficulty`, which the factory's rules register for a game with an inventory.
  - **Normal:** saving is free.
  - **Hard:** each save takes an ink ribbon from the inventory, and the typewriter says when there is none.
  - **Where ribbons are:** pickups tagged `"difficulty": "hard"` are only placed on hard. The grey box puts two ribbons by each typewriter.
- **Testing:** `manor.open_screen typewriter` opens the screen for captures.

## Consequences

- **Checked by screenshot:** the typewriter on normal and on hard, and the player standing in a save room. A run started there loaded its theme without a warning.
- **Tested:** whether a point is in a save room, and that a missing save has no summary.
- **Never tried by hand:** writing a save from the screen, a zombie stopping at a save room's door, and the music's fade. All need input.
- **No loading of other slots yet:** the main menu continues from the newest save. A load screen listing the slots belongs in the shell's menus, and comes with the slice's front end (28.3).
- **The difficulty has no menu entry:** it is a setting only, until the front end.
- **No typewriter model:** the table stands in until the art pass (28.2).
