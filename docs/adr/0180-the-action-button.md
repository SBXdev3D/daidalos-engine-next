# ADR-0180: The action button

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0073 (a loose object is lifted by the action button's choice), ADR-0150 and ADR-0152 (an item box and a typewriter are used when looked at), ADR-0153 (a dial, and something to examine), ADR-0170 (a leaf on hinges is closed by hand, and no longer by itself), ADR-0145 (the manor's gamepad)

## Context

The project's owner, after playing the manor (4 December 2026):

- "The map button on the controller doesn't seem to work (same for the inventory?)"
- "I want to be able to close the doors with the action button"
- "The action button should allow me to search in the furniture"
- "Make the consumable items realistic in sizes and in behavior (not floating on the air)"
- "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo"

What the code did:

- **The gamepad.** The map had no button. The inventory was on Back, which the shared rules also bind to the menu, and the shell asks for the menu first: Back opened the pause menu, never the inventory.
- **The action button** was read in three places, each with its own rule. The hands lifted the loose object under the crosshair. Then the doors' step looked for an item box within 2.5 m of the eyes, then for a dial or a note, then for a typewriter, then opened every door within 3.5 m, whichever way the player looked. Nothing on screen said what a press would do.
- **Doors** opened by hand closed by themselves, six seconds after and once the player was 3.5 m away, through anything that stood in them. A hand could not close one.
- **Things lying in the level** were taken by walking up to them, as the factory's pace wants.

This record is the action button. The furniture, the things themselves, the lights' switches and the inventory follow in their own.

## Decision

### One choice, shown, then done

On each step the shared rules find what the action button would be used on (`sandbox::FindUse`), and keep it with the player (`Player::use`). The HUD writes it under the crosshair after the button's name, the key's or the gamepad's, whichever the player last pressed something on: `[E]  Take: Handgun rounds`, `[X]  Close`. A press does that, and only that.

A thing that can be used has a place, a reach from the eyes, and a size (`Usable`, in `Use.hpp`). `InReach` keeps those within their reach whose edge is within 0.45 rad of the middle of the view, and puts first the one the view's middle is nearest to, with 0.05 rad a meter for the nearer of two. The first one in sight is chosen: a ray from the eyes must reach it, but for the thing's own size and 30 cm. A door is its own wall and is not asked.

| What | Where it is used | Reach | Size |
|---|---|---|---|
| A door opened by hand | its doorway's middle, 1.1 m up; open on hinges, at the leaf too | 2.6 m | 0.6 m |
| Something to take | where its glint shows | 2.1 m | 0.2 m |
| An item box, a typewriter | 0.7 m over its place | 2.2 m | 0.6 m |
| A dial, something to look at, a note | its place | 2.35 m | 0.25 m |
| A loose object under 40 kg | where the ray from the eyes meets it | 2.2 m | 0.1 m |

With something in the hands, the button puts it down, as before.

### A leaf on hinges is closed by hand

A leaf on hinges that a hand opened stays open, and the same button closes it. It does not close on someone: the player, or a zombie that is not dead, standing where the leaf passes (`InLeafsWay`: within the leaf's length of its hinge, on the side it stands open on, before the leaf) keeps it open, and the screen says so. Both leaves of a pair are asked.

An open door lets the zombies through (ADR-0069), so a door left open is a way in, and one closed in time is not. Doors that rise or slide, the factory's, still close by themselves: they are machines. A door opened for a cinematic camera still closes after it.

### Taken by hand, or in passing

`FactoryOptions::takeByHand`: what lies in the level is one of the things the action button is used on, and walking up to it takes nothing. The manor sets it. The factory does not: its things are taken at a run.

### The manor's gamepad

| Button | Before | Now |
|---|---|---|
| Y (North) | flashlight | inventory |
| Back | menu, and the inventory, which never opened | map |
| Start | menu | menu |
| D-pad up | next weapon | flashlight |

The cross's left and right still pick the handgun and the rifle, so stepping through them needed no button. `FactoryOptions::backOpensMenu` keeps Back for the menu in the factory. The button that opened the inventory or the map closes it (`ShellActions::closeScreen`), as B and the menu's do.

## Consequences

- The factory's doors with a card reader are opened by looking at them from 2.6 m, where any door within 3.5 m opened. Its prompt shows there too.
- An item box, a typewriter, a dial and a note are used when looked at. From beside one with the back turned, the button does nothing.
- The manor's zombies follow through the doors left open. Its balance (ADR-0167) counts rounds and blows, not doors, and its tests pass unchanged; how it plays is for the owner to say.
- The manor's things are still the factory's models where the grey box put them, some in mid-air: the button takes them there. Their models and places are the next record's.
- A saved game holds a door as open or shut, as before.
- The prompt names a thing by its item's text (`item.<id>`). A thing without one (the factory's armour, a floor's map) is offered as "Take".
- Scripted input cannot press a gamepad's button: the manor's gamepad is held by a unit test of its bindings (`ManorControlsTest`), and the action button's choice and a leaf's way by `UseTest`.

## Alternatives considered

- **The inventory on Back, and the menu on Start alone.** It fixes the report with one line, and leaves the map without a button: every button of the pad had a control.
- **Choosing the nearest thing, whichever way the player looks.** It is what the code did. Between a door, a drawer and a box of rounds a step apart, the player could not say which.
- **A ray from the crosshair alone.** A box of rounds on a table is a few centimeters across at two meters: the ray would have to be on it. A cone as wide as the thing is forgiving, and the ray is still what puts a wall in the way.
- **Doors that close by themselves and can be closed too.** A leaf that swings shut on its own behind the player is a machine's door. The manor's are wood on hinges.
- **Closing a leaf through what stands in it.** It was what the six seconds did, through zombies. A leaf that stops is a reason to shoot what is in the doorway.
