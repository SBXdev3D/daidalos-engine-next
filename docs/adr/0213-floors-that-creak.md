# ADR-0213: Floors that creak

- **Status:** Accepted
- **Date:** 2026-12-25
- Step D2 of the roadmap: 36.2 of `docs/proposals/engine-systems.md`. Uses ADR-0211's hearing and ADR-0195's events.

## Context

Every step was heard at 6 m, whatever the floor, and at 1.5 m crouching. Nothing in a room asked her to go slowly, or gave her away for running through it.

## Decision

- **Loose boards are a level entity tagged `creak`,** whose place, turn and scale are a box, as a `map_room`'s. They are patches about a meter wide, not whole floors: she can learn where they are, go round them or creep over them.
- **They give once each time they are walked over,** as her feet come on them, and again only after she has left them. Whoever comes on slowly and then speeds up makes them give then.
- **Slowly makes none:** crouching, or under three quarters of a walk's speed, which a stick barely pushed gives.
- **Walking and running, by the speed:**

| | Volume (ADR-0190) | Heard at |
|---|---|---|
| A step | 0.7 | 6 m |
| A creak, walking | 1.0 | 10 m |
| A creak, running | 1.8 | 16 m |

  Doors and walls take from it as from any noise (ADR-0211).
- **It is in `apps/game`** (`CreakingFloors.hpp`), so any game's level can have them. The factory has none.
- **The house makes them creak with no one there:** an event `sound` whose `target` names boards plays one of their recordings where they lie, with her at least 2.5 m away. Nearer, it would be her own step. The dead do not hear it.
- **The manor has 14:** three on the hall's landing, two in the portrait gallery, three in the upper corridor, three in the master bedroom and three in the nursery. The corridor's leave a way along one wall.
- **Five recordings** from Freesound, CC0, by the author of the house's own creak, at -30 LUFS as the others (ADR-0189). Never the same twice in a row.

## Checked

In the real manor, over two of the landing's boards: each creaked once walking over, once walking back and once running, and not at all crouching. The house, made to do little else, creaked boards in the bedroom, the nursery, the corridor and on the landing around her. All 14 can be reached.

## Consequences

- The upper floor is more dangerous to run through. How far a creak carries is to be judged by playing.
- Nothing shows where loose boards are: they are learned by ear.
- The dead walk over them in silence.
- Saves are not touched: boards keep nothing.

## Alternatives considered

- **A flag on a surface or a whole floor:** every step would creak, and there would be nothing to go round.
- **A creak at each step that lands on boards:** a run's strides are 1.5 m, and would often miss them.
- **By chance:** she could not learn it.
