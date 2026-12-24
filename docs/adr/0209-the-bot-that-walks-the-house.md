# ADR-0209: The bot that walks the house

- **Status:** Accepted
- **Date:** 2026-12-24
- Step C2 of the roadmap: the second half of 36.9 of `docs/proposals/engine-systems.md`. Extends ADR-0069 and ADR-0205.

## Context

C1's test reads the level file and proves that the chain can be followed on paper. Nothing proved that a body can follow it: that no chair closes a corridor, that a key is in reach of a hand, that a door opens from where one stands. And what a playtest showed was lost when it ended.

## Decision

**A walker** (`game::Walker`, in `apps/game`) plays a level as someone who explores it. It goes along the navigation mesh to the nearest thing that can be used, stands where it can be reached and seen, looks at it, and presses the action button. Things come first, then doors, then rooms with nothing in them, then the scenes that play where she walks: the escape, the last of the house, is among them. What it carries opens what takes it; a puzzle is solved once its hints were read. When nothing is left to do it lists what it could not: rooms, scenes, things, dials and doors, with the reason.

**The sandbox's bot** (`<game>.bot true`) turns that into keys and mouse moves, so it goes through the controls, the collisions and the action button as a player does. It is not a player in three ways:

- it cannot be hurt, and the dead within 6 m of it fall: it tests the house, not the fight, which the balance's playthroughs test (ADR-0167);
- it opens an item's hidden side directly, without turning it on its screen;
- it throws away what nothing asks for, so its hands never fill.

**It is fast.** `Application::SetUnwatched` gives each frame a fixed time and draws one in 600 (`bot.drawn_every`; 1 to watch it play). The manor's 11 minutes take about 90 seconds on a CPU alone.

**`manor.smoke.bot`** plays the whole manor in CI, on every pull request, with a fixed seed (`<game>.seed`).

**A playtest's record** (`playtest.record true`) is a file for each run in `playtests/<game>/`, beside the saves: a line a second (place, room, health, rounds, the house's menace and her fear), and one for each shot, wound and death. It is off by default, and nothing leaves the machine. `scripts/view_playtests.py` makes one page from several runs, which opens without a network: the map of each floor shaded by the time spent, the ways walked, where she was hurt, died and shot, the menace over each run, and a table of the rooms.

## What the bot found

**No door of the manor could be walked through on the navigation mesh.** Its cells were 0.2 m wide and the walker's width is rounded up to whole cells: nothing was left of a doorway of 1.1 m. What walks by the mesh, the dead and the house's guest, found no way from one room to the next. A chair in the upper corridor did the same. The cells are now 0.08 m and the walker is 0.3 m in radius, a little under its body of 0.35 m, which slides along what it grazes. The mesh takes 0.33 s to build in place of 0.1 s, once, as the level loads. A test keeps a way of 0.92 m open wherever it falls on the cells.

**Open leaves are not on the mesh.** The bot walks round their ends, and closes one when there is no room: the leaf from the dining room leaves 0.72 m of the servants' corridor, for a body of 0.7 m. The dead do not know how to do either.

**A pair of doors with one leaf shut counts as open** for the mesh, all of it. The bot opens the other leaf when it is held by it; the dead push against it. Both belong with the things in the way of the dead (step D12).

## Consequences

- The dead can now follow her from room to room through open doors. This changes the fights: it has to be played.
- A change to a level that closes a way fails CI, and the log says what cannot be reached.
- Two runs of one seed are nearly the same, not exactly: a run that must be the same is recorded (ADR-0205).
- The bot does not climb ladders or wait for doors that open by themselves: it walks the manor, not the factory.

## Alternatives considered

- **A recorded run played again as the check:** breaks with each change to the level, and says nothing of why.
- **Teleporting from thing to thing:** fast, but proves nothing of the ways between them.
- **Narrower cells and the body's full 0.35 m:** the upper corridor's chair closes the way again.
- **Sending playtests to a server:** the owner chose files on the machine only.
