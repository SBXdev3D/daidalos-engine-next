# ADR-0182: Furniture that is searched

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0180 (one more thing the action button is used on), ADR-0181 (a thing in a piece of furniture is not laid), ADR-0162 and ADR-0163 (four of the manor's things are in its furniture)

## Context

The project's owner, after playing the manor (4 December 2026): "The action button should allow me to search in the furniture", and "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

Everything the manor gives lay in sight, on a table or a mantel. Its cabinets, commodes, trunks and night tables were only in the way.

## Decision

### A piece of furniture tagged `search`

A level entity whose game tag is `"kind": "search"` is searched with the action button (ADR-0180): looked at within 2.2 m, the prompt says "Search". The place the button is used on is the middle of the box around what the entity draws, and its size half that box's width, between 0.2 and 0.6 m.

### What is in it is what lies inside its box

When a level is built, a thing to take whose origin is inside a searched piece's box is in it (`InFurniture`, `FillFurniture`): it is no longer drawn, it does not glint, it is not laid (ADR-0181), and the action button does not take it. A thing within 3 cm of the box's top, or over it, lies on the piece and is none of this.

Nothing else says what a piece holds. In the editor, a carton of rounds moved into a cabinet is in the cabinet.

### Searching

A press searches the piece: a knock of wood, and each thing in it is taken as one lying there is, with its own sound and its own words ("Handgun rounds"). A piece that held nothing says "Nothing in there." Once searched, a piece has no prompt.

What there is no room for stays in the piece, with what the inventory says of it ("No room for it."), and the piece can be searched again.

A saved game holds which pieces were searched, and, as before, which things are still there. The things in furniture are still pickups: the map shows their room as holding something, the count of things found counts them, and the balance's count of rounds and first aid (ADR-0167) reads them where it read them.

### The manor's

`manor_furniture.py`, in the scripts' repository, tags the manor's furniture by its model, once the rooms are dressed: 33 pieces with a door, a drawer or a lid (cabinets, commodes, night tables, the dressing table, the desk, a chest, trunks, suitcases, consoles, the long clocks). The save rooms' chests are not tagged: they are their item boxes.

Four things go from the top of a piece into it:

| Thing | In |
|---|---|
| The dining room's first aid | the commode by the west wall |
| The master bedroom's rounds | the trunk at the bed's foot |
| The nursery's rounds | the nurse's night table |
| The nursery's pouch | the chest of drawers under the stairs |

The build stops if one of them is in no piece, or in two.

## Consequences

- Nothing opens (until ADR-0239, which cut the drawers and doors out of the models: a search opens them). The furniture's models are one mesh each: no drawer slides and no door swings, and what a search finds is not seen before it is taken. A search is a sound and a line of text.
- Twenty-nine of the manor's thirty-three pieces hold nothing. They say so once.
- The box is the one around the piece as it stands, its sides along the world's axes. A thing put on the floor beside a cabinet that stands askew may be inside that box: the manor's build checks its four, and a level made by hand should put what a piece holds well inside it.
- On the hard difficulty, a thing that is only there on the normal one is not in its piece: the piece is searched and holds nothing.
- The factory has no searched furniture. Its level can tag some.

## Alternatives considered

- **The piece's tag names what it holds** (`"holds": "handgun_ammo"`). Then a thing in furniture is not a pickup: the map, the count of things found, the balance and the saved game would each need to learn of it. As a pickup that is not drawn, it is already all of that.
- **Only the pieces that hold something are searched.** A prompt would then say where everything is. Searching is finding out.
- **Drawers that open.** It is what would show a search. It needs each model cut into its case and its drawers, each drawer's travel, and a thing drawn inside: work on thirty-three models that the first play did not ask for. A later record may open them.
- **A search that takes time**, a bar that fills. It makes the dead a danger while searching, and it makes thirty empty pieces a chore.
