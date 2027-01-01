# ADR-0241: Her hand on a door

- **Status:** Accepted
- **Date:** 2027-01-01
- Goes on from step B2 (ADR-0239), asked for by the owner with two films of their own hand on a door.

## Context

Her hand went to a door's knob as it goes to a drawer's: the thumb and two fingers pinched it, the door moved, and the fingers stayed as they were while it swung. The palm that pushes a door was a hand let go, its fingers spread like a fan. The owner's films show what a hand does: it closes round the knob whole, turns it, and only then does the door move; it loosens as the door goes; and it pushes flat, the last three fingers together and the first and the thumb apart.

## Decision

- **A whole hand on a round knob.** `make_reach_clips.py` finds it by least squares on the knob's own shape, with the door behind it: from below and the left, palm up, the thumb over the neck, the fingers under the knob and up round its far side, each below the one before (`reach_knob`), and the same hand loosened (`reach_ease`). Her open hand is found too, so that it clears the knob all along the way it comes and leaves (`reach_under`, `reach_off`); the fingers close one after another and the thumb last. Which doors: those whose knob stands at least 6 cm out from the leaf's middle. The cellar's flat rings are still pinched.
- **The knob turns before the door opens.** On a shut door the hand closes in 0.24 s, turns by 29° in 0.24 s, and then the door is opened; the hand comes back as it goes. A locked door's knob is tried the same way. The knobs are round and plain, so that the models need no moving part.
- **The hand lies as the door does,** not as she looks: as the leaf swings, the hand goes with it, and round the knob a little to her side, as far as a wrist would rather. Where the frame is on the knob's left that hand would have to come through the frame, and rolled round to come from below it held the knob as one holds a light bulb. There her palm goes over the knob from before it, its fingers over the top and its thumb on the near side, and turns the other way (`reach_under_over` to `reach_off_over`; `KnobGrip`).
- **The hand is where the door is drawn.** A door is drawn between two steps of the physics and her hand held it where the last step had it, and her arm was bent from where she was drawn a frame before: up to 44 mm of her hand were in the knob of a swinging door. The hand now goes between the same two steps, and an animator whose arm reaches for a place is posed from where it is now.
- **Her arm bends.** The forearm goes on from the hand, in part from her side, and the shoulder is put where the elbow needs it (`SetIkTarget`, `rootAt`): it is out of her sight. The forearm takes most of the hand's turn.
- **Nothing of it is still:** the fingers trail and open as the hand comes, shift on the knob in turn while it leads the door (`reach_led`, round and round), and press and ease on a door they push; the hand hangs a little on its way and gives as the door swings. It lets go over the last 0.28 s that it goes with the door. As it leaves, the fingers that opened to clear the knob curl again into a hand at rest, and so do those of a palm that pushed (`reach_rest`).
- **She stands 0.58 m from a knob,** from her eyes.
- **The palm that pushes** is flat and goes on from her forearm (`reach_palm`), for doors and, with both hands, for the library's bookcase.
- **A door takes 0.5 s longer to open** from shut. Games that show no hands, such as the factory, open theirs at once as before.

## Checked

- Unit tests: which knobs a hand goes round and from which side; the hand on the knob through its turn, without a jump, and with the frame on its left; the clips in both files of hands.
- In the game, on a software renderer: filmed from both sides of a door, opened, held and pushed; and her hand's skin measured against the knob and the door in every frame of those on a knob: 5.5 mm deep at most, where flesh gives.
- Not played by anyone yet, nor run on a graphics card.

## Alternatives considered

- **Her right hand where the knob is on the left:** it holds the weapon.
- **Knobs that turn in the models:** nothing of it would be seen on a plain round one.
