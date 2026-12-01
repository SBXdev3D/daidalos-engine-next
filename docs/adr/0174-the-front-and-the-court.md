# ADR-0174: The house's front and its court

- **Status:** Accepted
- **Date:** 2026-12-01

## Context

Manor step 28.8, first part (`docs/proposals/manor.md`). The owner reviewed the rebuilt hall (ADR-0173) and asked for far more work on the house's entrance and exterior. From the court, the house was the hall's bare stone between wings that were still grey boxes, behind the court's brick wall, with no roof.

## Decision

**The front is one model** (`kit2/exterior.py`, from `manor_plan.FRONT`): a skin of stone 22 cm before the house's own walls and before the court's north wall, which doubles them up to its height.

- **Bays:** the hall's stands 18 cm forward, with quoins up its corners, under a gable with a round window. The wings beside it end in a parapet.
- **Each bay is dressed as a room's wall is** (`kit2/walls.py`), seen from outside: a plinth with a weathered top, coursed stone, a string course at the upper floor, a cornice with dentils.
- **Windows** have stone surrounds: an architrave, a sill on brackets, a hood over a level head or a keystone over an arch, reveals back to the house's wall. The hall's two tall windows and the dining room's show the rooms behind. The others are blind: bars and dark glass of their own.
- **The entrance:** a portico of four columns under an entablature and a pediment, on a stone floor, with a panelled soffit; an architrave round the doorway, whose doors stand 40 cm back.
- **Roofs:** hipped slate over the wings, a ridge running back from the hall's gable, three chimney stacks with pots.

**The front is symmetric where the house is not.** The plan has an upper floor over the west wing only, and a bathroom that overhangs nothing. The east wing's upper storey and both end bays are shells with nothing inside, closed on every side.

**The court** (the same model): a coping along its walls, piers with ball finials against them, an iron gate in the south wall, shut, with the night behind its bars, and a dry fountain: a moulded basin, a pedestal and its bowl. Its floor is mossy cobbles and its walls the house's stone (Poly Haven, CC0).

**Collision:** static boxes for the portico's columns and the fountain (ADR-0083).

**Dressed stone is a plain weathered colour**, not the marble set: in the rain the marble read as polished black.

## Consequences

- **Seen:** captures from the gate, at the portico, from the door towards the gate and by the fountain.
- **Tested:** the level's audit and `BlocksTest`'s manor tests pass with the front.
- **Size:** the front is 38,000 triangles; the kit is 221 MB, 24 MB more (slates, cobbles, the model).
- **Known limits:**
  - the wings' windows are small for their walls. They follow the dining room's, cut by the first dressing; they grow when that room gets its shell;
  - the court's floor is level with the hall's: the portico has no steps;
  - nothing grows in the court (ivy, dead trees), and nothing is broken;
  - seen from the garden, the house's other sides are still grey boxes;
  - the front's blind windows are dark: no room behind them is lit.
