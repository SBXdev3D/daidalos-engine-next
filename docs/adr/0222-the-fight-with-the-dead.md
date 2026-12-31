# ADR-0222: The fight with the dead: the lunge, the grab, crawling, and doors banged on

- **Status:** Accepted; how it is shaken off, and told, changed by ADR-0238
- **Date:** 2026-12-25
- The second half of the roadmap's step D6: 32.3 of `docs/proposals/manor-depth.md`. The first is ADR-0221.

## Context

The dead walked up and struck. Backing off always worked, a shut door ended any chase, and shooting a leg off one only made it limp. The owner settled how a grab is shaken off: by alternating inputs, with a held button as an accessibility option (answer 6).

## Decision

- **The lunge.** From 2.35 m down to 1.5 m, one that sees her draws back for 0.4 s, then throws itself a metre and a half. It uses the leap the hounds had (ADR-0149), and rests five seconds between two.
- **The grab.** A lunge that lands takes hold of her. Her view is pulled to its face, she cannot walk, aim or fire, and it bites 1.1 s in and every 1.2 s after, for 7 each. After three bites it lets go by itself. For four seconds after a grab nothing takes hold of her again.
- **Shaking it off (`Grab.hpp`).** Each push to the other side takes her an eighth of the way, and time takes some back: at eight pushes a second she is free after one bite, at five after two at most, at one never. The option "Hold to break free of a grab" does it with the action button held, in 2.6 s. A line on the screen says which.
- **What frees her at once.** A knife is left in its neck (30 damage), and a flash grenade blinds everything within 5 m for five seconds. Each is used by itself 0.4 s into a grab, once. The grenade is kept for when others are near, unless there is no knife. The manor has two knives and one grenade.
- **Crawling.** One that loses a leg goes down on its front and drags itself on by its hands, a third as fast, clawing for 8. It takes no hold, does not lunge and opens no door. It is shot by its bones, since its capsule lies nowhere near them. A save keeps which parts it lost.
- **Banging on doors.** One that follows her to a shut door on hinges, or goes to a noise behind it, stops before it and bangs, louder each time, with a caption. A door gives after five blows and bursts open; shut again, it holds two. For a noise alone it strikes three times and turns away, but what it wore stays worn. A locked or sealed door never gives. The house's refuges are left alone as before (ADR-0152).
- **Older saves** find the three things lying in the house: `Manor.saves.json` says they are new (ADR-0204).
- **Six clips,** made by `scripts/make_dead_clips.py` for each of the manor's six, by IK from key poses as `get_up_front` was: `leap`, `grab`, `fall_front`, `crawl_wait`, `crawl`, `crawl_attack`. A character without them neither lunges nor crawls: the factory's dead fight as they did, and its doors slide.

## Balance

The model of a playthrough still counts a blow of 12 for each time one of the dead reaches her. A grab shaken off costs 7 to 14, so it stands for one. The knives and the grenade are not counted: they are to spare.

## Checked

- Unit tests: how long shaking takes at several paces, one side held doing nothing, the button held, the bites' times; the lunge reaching whom it springs at; the crawler's traits; which door is banged on; the view thrown to the side pushed to, and back.
- In the game, filmed on a software renderer: the lunge and the grab, let go after three bites, shaken off, and ended by the knife; one whose shin is shot off crawling to her; one that hears shots through a door, bangs, bursts it open, comes through and takes hold of her.
- `manor.smoke.grab` and `manor.smoke.door` play a grab shaken off and a door that gives, in two new levels.
- Not seen on a graphics card, nor played: how often they lunge, how hard shaking off feels and how long a door holds are for the owner's playthrough.

## Consequences

- The manor no longer ends when none of its dead is left: that is the factory's aim, and here only the story ends the game. A shot that felled the test room's one zombie, held still by its own grab, showed it.
- Distance is worth more, and a shut door buys some seven seconds instead of safety. Legs are worth shooting.
- Doors that break for good, and things pushed in front of them, wait for the roadmap's Doors step (E3).
- `scripts/make_dead_clips.py` must be run again after a character is made anew, as before.

## Alternatives considered

- **A button hammered:** what the genre did first, and hard on the hands. The owner chose alternating.
- **Defence items on a button of their own:** a choice in a moment that has none, and one more control. They are used by themselves, as the genre has them.
- **The dead opening doors by the handle:** quieter, and it takes away both the warning and the time.
- **Her arms seen pushing it away:** better, and it needs clips for her hands that nothing makes yet.
