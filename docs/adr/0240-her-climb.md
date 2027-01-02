# ADR-0240: Her climb

- **Status:** Accepted
- **Date:** 2027-01-01
- The roadmap's step B5: 38.2 of `proposals/ladders.md`, on the ladders and the climb of ADR-0220.

## Context

A ladder was a box: within half a meter of it, looking ahead went up at 2.1 m/s and looking down went down. No level had one. The owner asked for a modern climb, with realistic movement and a realistic place on the ladder, got on with the action button, and the manor library's ladder as the first.

ADR-0220 made the climb itself: where hips, hands and feet are at every moment, on any ladder, for any body. The dead have climbed with it since ADR-0224.

## Decision

- **Who decides is `apps/game`** (`world/Ladders.hpp`). The action button and its hand mark get her on, from the foot or from the floor at the top, where she turns round and steps down. Forward and back climb at 0.5 m/s, or 0.85 with the run button. Let go, she finishes the step and rests.
- **Sliding** is new in the engine's climb: back with the run button, from the third rung up, she takes the rails, lets her feet off and goes down at up to 3 m/s, then her knees take it.
- **Off it:** over the top onto its floor, by the last step at its foot, or anywhere by a jump, which pushes off and falls. A blow that hurts knocks her off. The dead do not take hold of her there.
- **The climb may have no body to pose.** Her entity is her eyes, so `scene::Climber` takes no model and need not move the entity; it then climbs with a grown body's measures. In third person the same climb poses the investigator.
- **The view rides the body:** her eyes are where the back of the climb has them, 8 cm back so that both hands are seen. They turn with her as she gets on from the top. She looks 70° aside while climbing and 150° over a shoulder at rest, with the hand on that side off the ladder. The camera shake setting softens the rise of each step.
- **Her hands are seen** holding what the climb says: the bare arms' model hangs from her body, not from her view, with IK to each hold. `make_reach_clips.py` finds the fingers round a rung and round a rail by least squares, nothing deeper in them than flesh gives. They hold as the owner's own hand does a box, in photographs: the hand aslant across the bar, the fingers round its back beside each other, and the thumb not round it but along its near face, its pad flat.
- **The climb flows.** From rung to rung the body never stops: it slows a little as a foot takes the weight, sways over the foot that stands, and turns towards the hand that reaches. It comes to rest gently. The dead climb so too.
- **The hand goes on from the forearm.** What she holds does not fix how her hand is turned: it turns round the rung or the rail until it follows the forearm, as far as a wrist gives, and more while it swings. Her elbows are out to her sides, and the forearm takes over half of the hand's roll (`TurnedNode::shares`), or the wrist would be wrung.
- **Flat treads** (`treads` on a ladder): steps too deep to close a hand on. The hands then hold the rails, as people do on such a ladder. The library's has them.
- **Her flashlight** goes from her shoulder's strap to the middle of her chest while she climbs: there her arms do not pass a few centimeters before it, where it burnt them white.
- **Her weapon** is put away as she gets on and drawn when she is off. At rest, her left hand may take what is in reach, and she leans to it.
- **Sounds** are the climb's contacts, her clothes, and a creak now and then from a wooden one. The dead hear her at 3.5 m.
- **A game saved on a ladder** keeps the end she would stand at and her rung, and puts her back on it.
- **The library's ladder** goes to the shelf over the lower bookcase, where a flash grenade lies. Nobody needs it, and it cannot be taken from the floor.
- **The old box is gone,** with its tag, its speed and its sound every 1.05 m. No level had one.

## Checked

- Unit tests: the slide on three ladders, without a jump and with the hands on the rails; flat treads; a climb without a model; getting on from both ends, going over the top, sliding, a jump, a blow, the look's limits, saving and loading; her hands' places and mirror.
- In the game, on a software renderer: both ladders of `LadderGallery` and the library's filmed in first person, one in third person.
- `manor.bot` climbs for what is in reach only from a ladder, and comes down again: `manor.smoke.bot` shows that the library's grenade can be had.
- A smoke test climbs the iron ladder and slides down it.
- Not played by anyone yet, nor run on a graphics card.

## Consequences

- **An ankle caught from below** (38.2) is not done: her legs are not seen yet, so the player would not see what holds her. It came with them (ADR-0243).
- The dead who stand under her strike her if she is within 1.4 m over them, which knocks her down among them.
- `Shared/Sounds/ladder.wav` is played by nothing now.

## Alternatives considered

- **Walking into a ladder to get on it:** the owner's answer 18. It starts climbs nobody asked for.
- **Hands always on the rungs:** on the library's treads, 9 cm deep, no hand closes.
- **Arms that follow the view,** as they do with a weapon: a look aside would pull the hands off the ladder.
