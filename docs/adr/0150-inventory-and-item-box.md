# ADR-0150: The inventory and the item box

- **Status:** Accepted
- **Date:** 2026-11-30

## Context

Step 26.2 of the manor (`docs/proposals/manor.md`):
- a grid of six slots, plus two per hip pouch found;
- items inspected in 3D, and turned to find a hidden part;
- keys thrown away when they have no more use;
- an item box shared between save rooms;
- everything saved with the game.

(The plan's 26.1, the grey box, was done as 24.2.)

The factory's pickups are used as they are taken. Health heals, rounds go to a weapon's reserve, and a key goes into a list. The shared shell (ADR-0140) has its own screens (menus, options, photo mode) but no way for a game to show one of its own.

## Decision

- **A game's own screen** (`game::Rules`): `WantsScreen` is asked on each frame of play. The shell then stops the game as for its pause menu, frees the mouse, and calls `UpdateScreen` and `DrawScreen` until the screen closes. The menu and back keys close it too, through `CloseScreen`.
- **The inventory** (`apps/sandbox/src/Inventory.hpp`, pure, tested): a list of slots.
  - Items of a kind fill the slots that hold them, up to their stack, before taking empty ones.
  - `Take` empties the least full slots first.
  - Items are a table: id, text key, stack, use, model to inspect, size, and an optional hidden side.
  - A key is `key.<name>`, its text `item.key.<name>`.
- **In the factory's rules, only with `FactoryOptions::inventory`** (the manor sets it; the factory plays as before):
  - **Pickups:** first aid, rounds, the rifle, keys and any `item` go into the inventory. With no room, the pickup stays and says so. A `pouch` adds two slots, up to 12.
  - **The inventory is the truth:**
    - A weapon is owned while it is carried, so the handgun takes a slot from the start.
    - A weapon's reserve is the rounds carried, in stacks of 60 for the handgun and 20 for the rifle. What a reload takes from the reserve leaves the inventory, checked each frame (`SyncInventory`), so the weapons' code did not change.
    - The keys are those carried.
  - **Using items:** first aid heals 50, and only someone hurt. A weapon is equipped.
  - **Discarding:** an item that is neither a key nor a weapon can be thrown away.
  - **Keys:** a key that opens the last locked door naming it is thrown away, with a message.
  - **The item box:** any `item_box` entity opens it, on the interact key within 1.8 m. It holds 48 slots, one store for every box. Using a slot moves the item across; the weapon in hand stays.
  - **Saves:** the inventory's and the box's slots and sizes, as `id*count`.
- **The screen** (`InventoryScreen`): a column of slots, since the widgets' focus moves up and down.
  - **The inventory:** using a slot shows what can be done: use or equip, inspect, discard, back.
  - **At a box:** the box's items are beside the slots.
  - **Inspecting:** the item's model in front of the camera, before a dark wall, lit by a lamp at the eye. Dragging the mouse, the arrows or the right stick turn it.
  - **Hidden sides:** an item with a hidden side turned towards the eye becomes what it hid. The test room's old tin box hides a brass crest under it; the puzzles' items come in 26.5.
- **The manor:**
  - **Controls:** the inventory on Tab and the gamepad's Back.
  - **The house:** an item box beside each of the three typewriters, and two pouches, in the pantry and the nursery.
  - **The test room:** a box, a pouch and the tin box.
  - **Test settings:** `manor.give` puts items in at the start, and `manor.open_screen` opens `inventory`, `box` or `inspect:<slot>` at the start, for captures that send no input.

## Consequences

- **Checked by screenshot:** the inventory, the box and the inspection of two items. A full inventory refused the rifle, as it should.
- **Tested:** the inventory itself, and the player's side against the game's library: rounds, reloads, weapons, keys, healing.
- **Never tried by hand:** moving items, turning an item to its hidden side, and saving and loading the inventory. All of these are in code paths the tests or captures reach only in part.
- **A column, not a grid:** RE's square grid with items two slots wide needs widgets that move in two directions. The column keeps to the shell's widgets.
- **Combining is not done:** gunpowder, herbs and the like belong with the puzzles' items (26.5) if the slice wants them.
- **Stand-in models:** the factory's props are the items' models until the art pass (28.2), the armour vest for the pouch.
- **The sandbox tests link the game's library:** they test the player's items against `Factory.cpp`.
