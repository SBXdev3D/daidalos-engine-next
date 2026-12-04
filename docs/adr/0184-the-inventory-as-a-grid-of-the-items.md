# ADR-0184: The inventory as a grid of the items themselves

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0150 (the inventory's screen and its sizes), ADR-0029 and ADR-0076 (the widgets' focus moves in four directions), ADR-0177 (an input script that plays on through a pause)

## Context

The project's owner, after playing the manor (4 December 2026): "The inventory menu is too simple: I want something close to RE2 Remake, 9 slots by default, 3d models visible", and "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What there was (ADR-0150):

- **A column of names.** Each slot was a button with its item's name and count. An item's model was only seen when it was inspected.
- **A focus that moves up and down.** The menus' widgets take the focus in the order of their calls (ADR-0029): there was no way to lay them in rows.
- **Six slots**, two more for each hip pouch, twelve at most.

## Decision

### Nine slots, in rows of three

An inventory starts with nine slots, a pouch adds a row of three, and it grows to fifteen: the manor has two pouches. A game saved with six, eight, ten or twelve slots is read with nine or twelve (`SavedSlots`): the slots a game starts with at least, and whole rows.

### The screen

It is the shared rules' (`InventoryScreen`, in `apps/sandbox/src`), for any game that sets `FactoryOptions::inventory`.

- **The slots** are a grid, three to a row, on the left (`LayOutSlots`, pure, tested). A cell is 208 units wide while the rows fit in 760 units of the canvas's 1080; with twelve slots it is 181, with fifteen 142. A cell shows its item, how many when that is worth saying, and a mark on the weapon in hand. The one looked at has a red edge.
- **The panel** beside them says what the item looked at is: its name, its count, and a line or two about it, the text `item.<id>.about`, which an item may not have. Over it, the player's health as a bar: green, amber under 60 %, red under 30 %.
- **A slot used** shows in the panel what can be done with its item, as before: use or equip, inspect, discard, back. While they are chosen the slots are only drawn.
- **At an item box**, the panel lists what the box holds. A slot used goes into the box, a row of the box used comes out.
- **Inspecting** is as it was: the item alone, turned by dragging or with the right stick.

The look is this game's own: plain cells, the menus' red, the game's typeface.

### The items are their models, in the scene

A slot does not show a picture of its item. It shows the item: the model the levels lay (`ItemDef::model`), in the scene, hung from the camera.

- **Where.** 0.2 m in front of the eye, at the place where its cell is drawn: `math::PointInView` gives the point of the camera's space that shows at a place of the picture, from the field of view the renderer draws with (`Renderer::FieldOfView`, `renderer::VerticalFieldOfView`).
- **How large.** The diagonal of its bounds is 92 % of its cell: a rifle and a key both fill their cell, whatever their size in the world.
- **How turned.** Toward the eye, tipped to show its top (`ItemDef::tilt`, 55 degrees; 12 for a weapon, which is modelled along its barrel and seen from its side) and turned a little about its own up (`ItemDef::turned`). The one looked at turns, a round in nine seconds (`SlotTurn`, pure, tested).
- **Lit** by one lamp, over the grid and behind the eye. The models cast no shadows.
- **Before a dark wall**, 0.29 m from the eye, which hides the room. The player's body keeps the room's walls further than that, so nothing of the room comes in front of it. The weapon in hand is put away as for a cutscene.
- **Through a long lens.** The game's view is wide, and a wide view stretches what is at its sides: a model in a corner cell was a sixth longer than one in the middle. While the screen is open the camera's zoom is 3, and it is given back as the screen closes.

### In the engine

- **`ui::Context::Area`**: a rectangle that takes the focus, is hovered and is used as a button is, and draws nothing. The game draws what it means.
- **A focus that moves four ways.** From an area, up, down, left and right go to the nearest widget that way on the screen (`Context::Toward`): more that way than to its side, and a wide widget counts as beside everything along its width. From a button, left and right do the same, and up and down are still the order of the calls. A slider or a choice keeps left and right for its value.
- **`math::PointInView` and `math::HeightInView`** (core), **`renderer::VerticalFieldOfView`** and **`Renderer::FieldOfView`**: what a game needs to put a thing in the scene where a place of its canvas is.
- **`input.script_in_pauses`**: an input script (ADR-0177) stopped while its scene was paused, so no screen of a game could be filmed in use. With the setting, the script plays on.

`manor.give` takes `pouch`, for captures of the larger inventories.

## Consequences

- An item looks in its slot as it does where it lies and when it is inspected: one model, lit by the same renderer. A new item needs no picture.
- The models are made as the screen opens and destroyed as it closes: nine to fifteen small models in the scene for that time. The denoiser and the anti-aliasing see them as anything else, and they are sharp within a few frames.
- The canvas is blended as light, not as paint: a fill of 2 % of the menus' red over the dark wall is already a red that is seen. More would hide the model under it.
- In a column of buttons, left and right find nothing beside and do nothing, as before. Menus laid in rows are now possible.
- The cells are smaller once a pouch is found. The grid keeps its height, and its width shrinks.
- There is nothing to combine: the game has no items made of two. The screen has no such action.
- The factory plays without an inventory, as before.

## Checked

By films of the manor, played by input scripts: nine slots with two and with eight items, the focus moved through the grid and to the panel, the actions of the rifle, its inspection and back, the screen closed and the view as it was before; fifteen slots; the item box, with two items moved into it.

## Alternatives considered

- **Pictures of the items**, made once by a script or drawn to a texture at load. A second likeness of each item to keep in step with its model, and its own lighting to write. The model was already there.
- **A second view** for the screen, with its own camera. The renderer draws one view, and a second is a renderer's feature of its own, with its own lights, rays and history. A lens, a wall and a lamp give the same picture.
- **Models that only look along the camera**, not toward the eye. Off the middle of the view they are seen from their side.
- **Cells of one size** whatever the number of slots. Five rows of 208 do not fit, and nine cells of 142 leave the models small for most of the game.
- **Items of several cells**, a rifle taking two. Not asked, and it is another game: where things fit becomes the play.
