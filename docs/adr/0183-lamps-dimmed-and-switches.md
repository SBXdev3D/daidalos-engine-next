# ADR-0183: Lamps dimmed, and switches for the electric light

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0057 (a game's switch cuts a power circuit, and a saved game holds it), ADR-0180 (one more thing the action button is used on), ADR-0158 and ADR-0164 (how strong the manor's lamps are, and which of them are flames)

## Context

The project's owner, after playing the manor (4 December 2026):

- "Too bright: reduce the light force and add switches to enable/disable rooms lights (not the candles!)"
- "Some rooms should be with lights off by default"
- "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo"

What there was:

- **Circuits, and nothing to switch them.** A light can name a power circuit (ADR-0057, `LightAnimation::circuit`), and the scene holds the circuits (`scene::PowerCircuits`): cut, the lights on one sag and die in a third of a second, and what their fitting gives off goes dark with them; restored, they blink twice and are on. Only a sequence's cue cut one. A game did not, and a saved game did not hold them.
- **The manor's lamps.** Each room had a light under its ceiling, at its chandelier or its lantern: 13 cd each for the hall's two, 9 cd for the kitchen's and each of the library's two. Some were steady and some flickered as flames, by no rule. Nothing put one out.

## Decision

### A switch is a level entity tagged `switch`

    "game": {"kind": "switch", "circuit": "dining_room", "on": "false"}

The lights it switches name the same circuit in their animation, as the lights a sequence cuts do. The shared rules make the switch one of the things the action button is used on (ADR-0180): looked at within 2.1 m, the prompt says "Switch on" or "Switch off", as the circuit stands.

A press cuts the circuit or restores it (`SetCircuit`, in `Factory.cpp`), with a click. Every switch of the circuit turns with it: off, a switch stands as its level turned it; on, it is turned half round about the way it looks out of its wall. A model whose dolly points down therefore points up when its light is on, and a room with three doors has three switches that agree.

`"on": "false"` leaves the circuit cut as the level starts: its lights are out, with no sag to see. A circuit whose switches say nothing is on.

A saved game holds how each circuit stands (`power.<circuit>`), and a loaded one puts the circuits that have a switch back as they stood, unseen.

### A fitting's glow follows its light

Nothing new: the engine dims what an entity's model gives off when a light that is its child dims (ADR-0057). A level that wants a lamp's glass dark when its switch is off makes the light the fitting's child.

### The manor's lamps, dimmed

`manor_switches.py`, in the scripts' repository, runs once the rooms are dressed. Every lamp of more than 2 cd, a flame's or a bulb's, gives 2 cd and half of what it gave over that:

| Lamp | Before | Now |
|---|---|---|
| The hall's two chandeliers, each | 13 cd | 7.5 cd |
| The kitchen's lantern, the library's two chandeliers | 9 cd | 5.5 cd |
| The cellar workshop's hung lantern | 8 cd | 5 cd |
| The front door's two lanterns | 6 cd | 4 cd |
| The court's lanterns, the kennels' | 5 cd | 3.5 cd |
| The dining room's chandelier | 3.7 cd | 2.85 cd |

and some twenty more by less. The candles, the sconces and the lamps on tables, at 2 cd and under, are as they were. So are the lights that are aimed: the fires (ADR-0179), the gallery's picture lights, the library's reading lamp. So is the moon.

### The manor's electric light

Ten rooms are wired. Their ceiling lights are bulbs: steady, each room's on its own circuit, sixteen lights in all.

| Room | As the game starts | What is switched |
|---|---|---|
| Entrance hall | on | its two chandeliers |
| Kitchen | on | its lantern |
| Servants' corridor | on | its lantern, whose bulb is at the end of its life and stutters |
| Groundskeeper's office | on | a lantern it did not have: its light came from nowhere |
| Dining room | off | its chandelier |
| Drawing room | off | its chandelier |
| Library | off | its two chandeliers |
| Portrait gallery | off | its chandelier and the four picture lights |
| East corridor | off | its lantern |
| Upper corridor | off | its lantern |

A switch is by every door of a wired room, on the room's side of the wall, 1.22 m up, on the latch's side where the wall is free there: twenty-four of them. Its model is a tumbler switch on a wooden block (`switch`, made by `make_detail.py`).

Everything else is a flame, and no switch touches it: the candles and the sconces of the wired rooms themselves, the oil lamps on their tables, the fires, and all the light of the bedrooms, the study, the cellars, the attic and the outbuildings. A test holds it (`ManorLightsTest`): no light that flickers is on a circuit, every circuit has its switch and its lights, some rooms start dark and the hall does not.

## Consequences

- Six rooms are entered in the dark, by their candles, their fire and the flashlight, until their switch is found by the door.
- The dead see the player by the light that falls on them (ADR-0070), and a lamp that is out gives none: in a room whose light is off, and in every room whose lamps are dimmer, the player is seen from less far. The flashlight shows them as it did. A switch is therefore something to choose: light to aim by, or the dark to pass in.
- Six of the wired rooms' ceiling lights flickered as oil lamps (the kitchen's, the drawing room's, the library's, the three corridors'). They are steady now. It is how a lamp that a switch puts out is told from one that it does not.
- A light restored blinks twice before it is on, in under a second: ADR-0057's start, made for the factory's tubes. In the manor it reads as old wiring.
- The factory has no switches. Its level can tag some, and its sequences still cut its circuits; a circuit cut by a sequence is put back by a loaded game only if a switch is on it.
- A chandelier whose model gives off nothing needs no parent. The lanterns and the picture lights do, and the manor's build hangs their lights from them.
- How dark is dark enough is the owner's to say. The numbers are two in one file: the 2 cd, and the half.

## Alternatives considered

- **Less exposure.** One number for the whole picture. It dims the candles, the fires and the flashlight with the rest, and the house is meant to be pools of candlelight in the dark: it is the strong lamps that flattened it.
- **Switching lights on and off directly** (`Light::enabled`). It needs no circuit. It has no sag and no blink, a second way to do what ADR-0057 does, and nothing a sequence could cut with the same name.
- **A switch for each fitting.** A room's light is one thing to the one who enters it.
- **Every room wired.** The bedrooms' and the study's ceiling lights are oil lamps on their furniture. A house half converted is the house of the story, and it keeps most of its flames.
- **Every wired room dark as the game starts.** The hall is what the game opens on, and a switch is understood sooner where the light it cuts is seen to go out.
- **A switch that is only a prompt on the wall, without a model.** It would be found by sweeping the view along the walls.
