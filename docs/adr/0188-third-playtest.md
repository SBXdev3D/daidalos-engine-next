# ADR-0188: The third playtest: locked doors that show their lock, the front door shut behind her, the weapon put away until the first of the dead

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0120 (a cinematic camera opens no door held shut), ADR-0141 (a keyed door's leaves are its key's own), ADR-0165 (doors held shut by name), ADR-0166 (the hall's scene), ADR-0167 (a room's second box of rounds), ADR-0170 (the door kit's ornaments)

## Context

The project's owner, after the second playtest (ADR-0187), on 4 December 2026:

- "I want the doors that are locked by a key to look different. Add for example decorations to those doors, hight details."
- "In the story, I want the entrance door to the manor to be locked as soon as the player enter inside"
- "The player should not have it weapon draw until the first enemy encounter"

And, standing since the first playtest: "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What there was:

- **Keyed doors** looked like every other door of their kind. A door's leaf model came from its kind alone (`manor_plan.leaf_model`): the raven's door on the landing was the plain single leaf, the cellar's were plain plank leaves. Only trying one said it wanted a key (`message.locked.<key>`, ADR-0141).
- **The front door** opened by hand both ways, all game. The flashlight and a box of rounds lay on the crates by the gate, in the court.
- **The weapon** was in her hands from the first frame. The hall's scene (ADR-0166) gets up the first of the dead a few steps inside the front door.
- **Holding a door shut** (`seal <key>`, ADR-0165) named a key: every door that key opens. The front door has none.

## Decision

### The weapon put away, in the shared rules

A game can start its player with the weapon put away: `FactoryOptions::startHolstered`, through `BuildOptions` to `Player::holstered`. The manor does; the factory does not.

- **Put away:** nothing in the hands or in a shadow (`PlaceWeapons` hides the models; the third person's pistol too). There is no crosshair and no count of rounds. Nothing fires, reloads or is switched.
- **Drawn** (`DrawWeapon`) when the first zombie hunts the player (`ZombieThreat().hunting`). Also by a sequence's `draw` event, by aiming, by a pull of the trigger, by a weapon's button, or by taking a weapon from the inventory. The pull that draws fires nothing; the trigger must come up first. Pressing a weapon's button draws that weapon if it is carried, or the one put away if not. A carried thing is still thrown by the trigger.
- **When:** never under a cinematic. It is asked for (`Player::drawWanted`) and comes up as a switch brings a weapon (its sound, `kSwitchTime`, the first person's "draw" clip) once the camera is the player's again.
- **A save** keeps it put away, or drawn. A save made before this has it drawn.

In the manor the hall's scene has it drawn as the first of the dead gets up: the camera hands back to the player with the pistol coming up.

### The front door shuts behind her

- **By name** (shared rules): `seal` and `unseal` also take a door's own name in the level, for a door no key opens.
- **No door held shut opens for a camera.** A cinematic camera near a door opened it so that it could fly through (ADR-0120). The front door was held shut and opened again at once for the scene's camera, which looks at it.
- **The hall's scene** (`manor_story.first`, the scripts repository): she calls out, the leaves creak behind her, the camera turns to them, they swing shut over the rainy court, and the door slams (a heavy blow, a shake of the camera). A bolt is heard from the other side. Then the camera goes down the aisle to who lies there, as before, 4.1 s later than before. The door is held for good: the way out is the boathouse (ADR-0141).
- **Nothing is lost outside.** The flashlight and the court's box of rounds lie on a second hall table, east of the front door, matching the west one. The balance table (`manor_balance.py`, ADR-0167) allows a room a second box of a kind, there on the normal difficulty only. The hall holds it now, the court none. The house holds as much as it did on either difficulty.

### Locked doors that show their lock

A door a key opens has leaves of its own: `Doors/leaf_<kind>_<key>`, made by the door kit with its key's ornaments (`kit2/locks.py`, the scripts repository). Each matches what its lock says when tried (`message.locked.<key>`). They are on both faces, turned so that they read the same from either side, as a pair's second leaf needs.

- **raven** (the landing's single door): a tall brass lock plate, its knob and keyhole, an ebony raven over them. A carved raven on each upper panel, in a turned medallion, the two facing each other.
- **moth** (the conservatory's pair, and the garden stairs' cellar door): a gilt moth on the largest panel, or in brass on the boards. It has swept forewings, feathered antennae, veins engraved, eyes on its wings and a ringed body. The lock is engraved with one.
- **serpent** (the kitchen's cellar door): a brass serpent coiled one and a half turns round the keyhole. Its neck rises over the coil, diamonds run down its back, and it has green eyes and a red forked tongue.
- **valves** (the chapel's pair, held by the boiler's valves): the bolt the pressure drives. A cylinder across each leaf, banded to the boards, its rod meeting the other leaf's, a copper pipe up the hinge side and a brass gauge in the red.
- **boathouse** (the chapel's way out): an iron anchor with a rope wound round its shank and through its ring.

Every panelled one has brass corners in its panels' fields and studs along its lock rail. Every plank one has iron corners, spear-headed straps and studs along its head and foot, and its lock in an iron box riveted to the boards (the serpent's is its coil).

The six leaves have 12 000 to 29 000 triangles each, against 1900 to 3000 for a plain one. Nine leaves in the house carry them.

## Consequences

- A locked door is seen as one before it is tried, and its ornament says which key it wants.
- The opening is shorter: there is no flashlight before the hall, and the court is crossed by the lanterns' light.
- The first fight starts with the weapon coming up, a beat after the camera hands back.
- A player who never meets a zombie and never aims keeps the weapon put away. The factory plays as before.
- `manor.smoke.first` plays the hall's scene through, 900 frames. It wants, in that order, the front door held shut, the first of the dead getting up, and the weapon drawn.

## Alternatives considered

- **Drawing as soon as a zombie wakes,** rather than when one hunts: a zombie woken in another room would have the player draw for nothing.
- **Keeping the flashlight at the gate:** a player who walked past it would have lost it for good once the door shut.
- **Shaking dust down over the door:** filmed, the ceiling dust's particles read as orange orbs that near.
- **Decals or a texture on the keyed doors:** flat under the flashlight. The owner asked for high detail, and the kit makes relief cheaply.
