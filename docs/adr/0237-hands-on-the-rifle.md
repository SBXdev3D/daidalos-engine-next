# ADR-0237: Hands on the rifle

- Status: Accepted
- Date: 2026-12-31
- Step B6 of the roadmap: 31.12 of `docs/proposals/manor-feel.md`. Follows ADR-0178, whose trial had the handgun's hands alone.

## Context

In the manor the handgun is held, fired and loaded by two hands, and the rifle by none: it floated, dipped out of sight to load, and threw its case at the shot without its bolt moving.

## Decision

- **One model, as the pistol's:** `bolt_action_rifle_7_62_hands.gltf` beside the rifle has the rifle's parts, the arms of ADR-0178 with their own textures, and the clips `fire`, `reload`, `draw`, `finger_trigger` and `finger_pull`. The factory, the view from behind and the inventory keep the rifle alone.
- **The hold is solved from the rifle's shape,** by `scripts/make_rifle_hands.py`, without Blender. The rifle becomes a field of distances to its surface. Least squares seat each hand in it: the pads on the wood, the flesh no deeper than flesh gives (3 mm for a finger, 5 for the palm), the joints within what joints do, the wrist within reach of a forearm that comes from behind and below. The right hand is round the stock's wrist, its thumb over it; the left one is under the fore-end.
- **The bolt is worked after each shot,** in the 1.3 s the game gives between two: the hand leaves the wrist, hooks two fingers under the knob, lifts, draws back, pushes home, turns down and returns. `WeaponSpec::ejects` has the case leave when the bolt is back, where a clip shows it. The finger is off the trigger meanwhile.
- **Its magazine is changed,** in the reload's 3 s. The left hand leaves the fore-end, grips the magazine from below in the whole hand (its floor in the palm, the thumb up its near side, the first finger round its front edge and the others closed on the far side), pulls it out of the stock, goes to her belt with it and brings a full one, the top round to be seen. The model's magazine is whole pieces of the body's mesh, so the script makes a part of its own of them. From an empty rifle (`reload_empty`) the change is a fifth faster and the right hand works the bolt after it.
- **No finger is frozen:** a hand opens before it takes and as it lets go, its fingers close one after another, and the bolt is drawn by two hooked fingers and pushed home by the thumb.
- **The flashlight goes to her chest** (always worn there since ADR-0239) while both hands are on the rifle (`Player::lightAtChest`): it leaves from the left of her breastbone, sways and lags a third as much, and does not tremble.
- **Its sounds:** a Mosin-Nagant's bolt and a rifle's magazine, recorded (CC0), on the times of the clips. The shot is the legacy shotgun's without its pump.

## Consequences

- The clips are made for the place the manor holds it at (`kRifleHandsOffset`). Moving it means making them again.
- The left shoulder comes up to 6 cm forward as the rifle is brought in to work the bolt. It is out of the view.

## Alternatives

- **Five rounds from a stripper clip:** made first, and taken out. It belongs to rifles whose magazine is fixed; this model has a box magazine under the action, and its scope is over where a clip would go in.
