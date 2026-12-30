# ADR-0233: The dead that lie are limp

- **Status:** Accepted
- **Date:** 2026-12-30
- **Amends:** ADR-0166 (some of the dead lie on the floor), ADR-0229 (down on the floor and up again)

## Context

Five of the house's dead lie on the floor until she comes near. They held the first pose of `get_up`. Since ADR-0229 that clip is a movement of someone who sits up, taken from where it begins: the head 35 cm over the floor, the hands and the knees in the air. Held still, it is no corpse.

## Decision

- **A pose of its own.** Each of the twelve models has a clip that is one pose: `lie`, on its back, or `lie_front`, on its front. Eight lie on their backs and four on their fronts, no two alike. `make_dead_downs.py` makes them (`--lies` makes them alone), its table `LIES` naming the movement and the second where a body of the same dataset lies flattest.
- **Limp.** The trunk is set on the floor, then the head and each limb are let down until they rest on it, by the skin near their ends. The clothes that a body lies on give way by a few centimetres.
- **No wrung knees.** The movements turn a shin on its thigh, up to 170° as they lie on their fronts, which pinches the trousers. In these poses the turn goes to the hip, and what a hip cannot do is dropped.
- **Up from there.** It goes in 0.6 s from its pose into `get_up` or `get_up_front`. A model without the new clips lies as before.
- The maid of the servants' corridor lies 30 cm further from a chair that her hand touched.

## Alternatives

- **The end of `die`:** one pose for all, its feet in the floor.
- **A body dropped by the physics as the level loads:** a new pose each time, and some of them bad.

## Consequences

- `crawl` and `get_up_front` still have the turned shins. They move, and it shows less.
- A test reads every model: no joint in the air or in the floor, and the way up begins where it lies.
