# ADR-0151: The map and its doors

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 26.3 of the manor (`docs/proposals/manor.md`):
- each floor's rooms drawn from the level's room volumes;
- a room red while it holds items, and blue once cleared;
- locked doors with their key's symbol, and the player marked;
- the map a pickup per floor, as in the genre.

The grey box already has a box per room: its visibility cell, inside the walls (ADR-0141). The doors are the factory's `Door`s, each with its key (ADR-0141).

## Decision

- **Rooms are tagged:** the level marks a room with an entity tagged `map_room`, `room` (its id) and `floors` (the floors it is drawn on, as `"0 1"`). The room is the entity's box, a unit cube placed and scaled.
  - `make_manor_greybox.py` tags each room's cell.
  - **Floors:** the cellars are -1, the ground floor 0, the upper floor 1 and the attic 2. The hall (with its landing) and the two stairwells are on two floors.
  - **Names:** the room's text is `room.<id>`, in English and French.
- **The map's rules** (`apps/sandbox/src/Map.hpp`, pure, tested):
  - **Shades:** a room shows not at all, grey once its floor's map is found, red once entered while a pickup is still inside, and blue once entered and empty.
  - **The player's room** is the smallest box that holds them, as a hall holds its landing.
  - **Their floor** is that room's. For a room on two floors, it is the floor whose own rooms start nearest below the player.
  - **The plan** fits the screen, north (-Z) up, the floor's whole plan always, so that it stays put as rooms fill in.
- **The player keeps:**
  - the rooms they have been in, marked each frame;
  - the floors whose map they found, from a `map` pickup with a `floor` tag;
  - both saved with the game.
- **The screen** (`MapScreen`), a game screen as the inventory's (ADR-0150):
  - **Rooms:** filled and outlined, with their names where they fit.
  - **Doors:** each door of a room shown is a mark, a locked one red with its key's initial above it.
  - **The player:** a mark, with a smaller one the way they face.
  - **Around the plan:** a key to the colours, and buttons for the floor up, the floor down and close.
  - **Opening it:** the manor's M key, or the inventory's Map button (the gamepad's buttons are all taken).
- **The house:** three maps on stands, in the entrance hall, the portrait gallery and the cellar corridor. The attic's is not needed: a room seen once is on the map.
- **Testing:** `manor.give` also takes `map.<floor>` and `room.<id>`, and `manor.open_screen map`, for captures that send no input.

## Consequences

- **Checked:**
  - A screenshot of the ground floor, with its map and five rooms entered: they were red with their pickups, the rest grey, the locked doors red with M, R and S, and the player in the front court.
  - Unit tests for the shades, the player's room and floor, and the plan's fit.
- **"Cleared" means no pickup left:** a puzzle's piece that is not a pickup (26.5) will need to count as one.
- **Marks, not symbols:** the key's symbol is its initial in the player's language, and a door is a square, until the interface's art (28.2).
- **No zoom or scrolling:** the whole floor always fits.
- **The level's sound paths were baked again:** the stands changed the geometry. The bake was also stale after the item boxes of ADR-0150.
