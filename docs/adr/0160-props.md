# ADR-0160: Props

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 28.2 (`docs/proposals/manor.md`):
- Poly Haven furniture imported and tuned;
- scripted props: books on shelves, frames with public-domain paintings, candles, papers;
- wear and dirt decals.

Step 27.3 (ADR-0157) left the house's blended surfaces to this step: lace, cobwebs, grime on windows.

## Decision

**Furniture:** fourteen Poly Haven models, CC0, fetched and converted by `fetch_props.py` in the scripts repo into `assets/Manor/Props/<name>/`:
- **The pieces:** armchair, console, nightstand, Gothic bed, cabinet and commode, rocking chair, sofa, ornate mirror, vintage cabinet, worn bookshelf, Gothic chair, Gothic coffee table, an iron bed frame.
- **Kept:** Poly Haven's geometry, in metres, and their front towards +Z.
- **Converted:** their 1K JPG textures to KTX2, as colour, normals or data by their use.
- **Tuned:** each material says what it is made of (its sound and what shots throw up), and every piece collides.
- **Credits:** in `LICENSE.md`.
- **Downloads:** the archives go to `build/downloads`, outside the repository, and a file a download names outside its own folder is refused.

**Scripted props**, written as glTF by `make_props.py`, with the textures it draws (PNG from noise and lines, then KTX2):
- **Books:** three rows of clothbound books, 0.9 m long, each book its own size and colour, with the kit's fabric for their cloth. They stand on shelves with their spines out.
- **A candlestick:** brass holder and wax candle, for the candle effect's flame at 0.265 m.
- **A written sheet,** for desks and floors.
- **Frames:** four gilt frames, each sized to its painting's proportions, around public-domain works. `fetch_paintings.py` searches Wikimedia Commons and takes the first file marked public domain, refusing others (a CC BY photograph of *The Nightmare* was refused, and Thomas Burke's 1783 engraving of it taken instead). The four are *The Nightmare*, Böcklin's *Isle of the Dead*, Rembrandt's late self-portrait, and Friedrich's *Abbey among Oak Trees*. Credits, with each file's page, are in `PAINTINGS.md`.
- **Blended sheets** (ADR-0157):
  - a lace curtain 1.3 by 2.4 m in soft folds (a net, flowers, a scalloped hem);
  - a corner cobweb (threads and a spiral, frayed);
  - grime for a window's pane (heavier towards the bottom).

**Wear and dirt:** the factory's decals (grime, mould, blood, scorch) serve; level decals already place them. The test room shows grime low on a wall and mould where the ceiling meets the wall.

**The test room is dressed:**
- the kit room (ADR-0159) now has the bookshelf with its books, the armchair, the sofa, the console with books and a candle;
- the four paintings on the walls;
- the lace and grime at the window, a cobweb in a corner;
- the letter and the candle on the side table.

## Consequences

- **Tested:** `BlocksTest.TheManorsLevelsFindEveryFile`. The manor's three levels parse, every model they place loads, and every texture those models, the textured blocks and the decals name is there.
- **Seen:** captures of the dressed room: the paintings under the cornice, the lace over the window, the cobweb, the mould on the ceiling, the candlelit letter, the brick pillar's relief.
- **Measured:** the frame takes 5.8 to 6.6 ms on High at 1080p in the room, with its 95 draws.
- **Size:** 46 MB of furniture, and a few MB of scripted props and paintings.
- **Not yet:**
  - the house's rooms get their furniture in the slice (28.3);
  - blended hair stays cut-out cards (ADR-0155).
