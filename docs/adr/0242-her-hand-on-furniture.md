# ADR-0242: Her hand on furniture

- **Status:** Accepted
- **Date:** 2027-01-01
- Goes on from ADR-0239 and ADR-0241, asked for by the owner with two films of their own hand on a drawer and on a cupboard.

## Context

Her hand still opened furniture as ADR-0239 had it: the same pinch, made for a knob 16 mm wide, on knobs of 28 to 46 mm, on pulls and plates and on the lids of trunks that have nothing to pinch. Her fingers were in the larger knobs, the arm was stretched out straight, and the hand was where the handle had been a frame before. The owner's films show the thumb over the handle, the first finger hooked under it and behind, the back of the hand to the eyes, and the other three fingers open beside them, closing a little as the arm pulls; then the hand goes flat into the drawer, palm down, and feels about.

## Decision

- **A hand for each handle.** `make_reach_clips.py` finds it as it finds the one on a door's knob: for a small knob, for a wider one and for a plate that lies flat, the back of the hand to her eyes and the other fingers side by side, in a loose fist as she pulls; for a cup, which is open below, palm up, the fingers up inside it and the thumb on its front; for a door without a knob that stands ajar, the fingers behind its free edge and the thumb on its front; and for a lid, palm up, the fingers' ends under its edge (`reach_under_small` to `reach_off_lid`). The first finger and the thumb close over the last of the hand's way, so that the finger comes round behind the knob rather than through it.
- **The model says which.** `open_furniture.py` puts a node under each knob's rim, `rim_1`, on the front it stands on. How far it is from the handle is the knob's size, how long it is and how far it stands out (`game::Grip`). A lid has none. A door without a knob is taken by its edge, in its middle two thirds, no higher than her chin.
- **A knob where there is no other way.** The left doors of the gothic and the painted cabinets have the right one before their edge, where no hand gets behind them. The painted one had a hole where its knob was: it has its neighbour's, mirrored. The gothic ones get a small iron knob (`lost_knobs`).
- **The arm of the doors:** bent at the elbow, the fingers never quite still (`ReachKnob`). Her elbow is out to her left, so that the forearm comes from there and goes on straight into the hand: a wrist bent aside is what the owner saw first. A hand is strongest with its wrist straight, too. To a handle as high as her eyes the arm comes up from below: stretched out before her, it filled her view.
- **The hand is where the handle is drawn.** `game::HandleAt` gives where the clip is about to have it, this frame, rather than where the last frame left it.
- **Into the drawer** the hand goes on from the handle without leaving her sight: flat, palm down, its fingers spread, and moving over what is there (`ReachIn`, `reach_feel`). Then it closes on it and goes home curled (`reach_home`), as does a hand that took something. From a lid it turns over with its thumb up, the way a forearm turns (`TurnedBetween`).
- **Nothing passes through the wood.** `WayIn` says what is in her way. Over a drawer's front or a trunk's, hand and forearm are one line, no steeper than she still sees along them. Round a door that swung open, the hand goes past its edge and about its hinge, with the whole arm on the open side, and comes out again the same way.
- **Slower.** Pulled by a hand, a drawer takes 0.7 s instead of 0.45 s and a door 0.85 s; a hand lets a lid or a door go after 20 cm, and it goes on by itself; a drawer it holds to the end. She feels about for 0.25 s. From the press of the button to what she finds is about 0.5 s more than before.

## Checked

- Unit tests: every knob of the furniture has its rim; the hand on each kind of handle, how it lies and its clips; the hand inside; and the handle's place ahead of its clip.
- In the game, on a software renderer: filmed at six pieces of furniture, with drawers, doors on both sides and a lid, and beside the owner's films; with the handgun and with the rifle, whose left hand lets go of it and comes back. In nine such films her forearm and hand were measured against the furniture, frame by frame: the forearm was up to 41 mm in the wood at first, and is now at 1 mm at most; the palm brushes the commode's drawer by 8 mm in a few frames.
- Not played by anyone yet, nor run on a graphics card.

## Alternatives considered

- **One grip for all:** it is either in the large knobs or off the small ones.
- **Shutting the drawer again,** as the owner does in the films: what she searched stays open, which tells where she has been (ADR-0239).
