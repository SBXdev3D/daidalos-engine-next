# ADR-0239: Her hands, and what they move

- **Status:** Accepted
- **Date:** 2026-12-31
- The roadmap's step B2: 31.8 and 36.6 of the proposals. It opens the furniture that ADR-0182 only searched, and moves the flashlight that ADR-0237 put on her chest for the rifle alone.

## Context

Everything in the manor moved by itself. A door swung when the button was pressed, a drawer was a sound and a line of text, and her hands were seen only on a weapon. The flashlight was held by no one: its light came from beside the weapon.

The owner chose the flashlight on her chest at all times, a hand that pinches what it opens, doors that her body opens, doors held by the knob, and one heavy thing in the whole game, to reveal a hidden door. Nothing is pushed against a door to keep the dead out (answer 10).

## Decision

- **The flashlight** is an angled one, clipped to her chest. Its light leaves from there whatever she holds.
- **Her left hand reaches** for what she uses: IK takes the arm there, her shoulder goes along with it and the view leans, so that the hand arrives rather than stretches. The fingers open, close on the knob and let go. A weapon held by both hands gives way.
- **Furniture opens.** `scripts/open_furniture.py` cuts the drawers, doors and lids out of the models. A search opens what it searches with one press, the hand on it, and it stays open.
- **Doors that were opened once no longer latch.** Her body opens them, slowly at a walk and with a bang at a run, which the dead hear. With the button kept down she holds the knob and the leaf goes with her. The dead throw open a door left ajar.
- **The library's bookcase** is pushed with both hands. It stands before a door, with marks worn into the floor on the side it goes to. From behind its end, with the button kept down, the weapon is put away, both palms go flat on it and it goes a step at a time, 0.38 m/s at most, scraping loudly enough for the dead to hear at 9 m. Let go, it stays where it is. It stops at a body in its way. The game knows it by the tag `heavy` (`HeavyThings.hpp`); from the front, she only says that it was moved before.
- **The hidden room** behind it holds first aid on normal, a box of rifle rounds, and a page that says who was hidden there. No one has to find it: no key is in it, and the master is reached without it. A floor's map does not tell of it (`secret`) until she has been in.
- **Dust does not lie on decals.** The house's age laid dust over blood and scrapes alike, which turned them grey on the floors. What was spilled or scraped is newer than the dust.

## Checked

- Unit tests: doors pushed, held and let go; the hand's height on a knob; the bookcase's speed, its palms, who can push it, and what stops it; the house walked with the hidden room and without; saves from before it.
- In the game, on a software renderer: filmed opening furniture and doors, holding a door, and pushing the bookcase with the handgun, lit and by the flashlight alone.
- Not played, nor run on a graphics card.

## Consequences

- `scripts/open_library.py` wrote the wall, the case, the room and the level's entities from the library as it was. A library made anew by the kit's scripts must be opened again by it.
- Whoever gives a level another heavy thing needs a closed end to push, room behind it to stand, and a floor along its way.
- The house holds 5 boxes of rifle rounds, and 8 first aid on normal: one more of each than ADR-0167 counted.

## Alternatives considered

- **A flashlight in her left hand:** the hand could not open anything, nor hold the rifle.
- **Drawers held and pulled by hand:** the same gesture forty times over is work, not dread. One press opens them.
- **The bookcase as a loose object of the physics:** it would turn, wedge and be pushed by a walk. It slides on a line.
- **A bookcase that swings open by a lever or a book:** it is a trick the player has seen; the weight is what was asked for.
