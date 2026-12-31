# ADR-0238: Words as in a film, and a grab that shows its own way out

- **Status:** Accepted
- **Date:** 2026-12-31
- The roadmap's step B7. It changes how a grab (ADR-0222) is shaken off and told, and where the manor's messages show (ADR-0193).

## Context

The manor shows no heads-up display, but its messages were still the legacy demo's: yellow, above the middle of the view. A grab wrote "Left, right, left, right!" across the dead's face at the one moment she should look at nothing else. The owner asked for words as in a film, and for a grab whose way out is told by the game and not by a sentence.

## Decision

- **The words.** Without the screen's display, a message is off-white, smaller, low in the middle under the subtitles, over a soft shadow and no box. It comes in over a third of a second and goes over its last second. There is one at a time; said again while it shows, it stays. It follows the option for the size of subtitles, and shrinks to fit the view. The factory keeps its yellow.
- **A grab throws her.** Its weight throws the view to one side at once, the side of it she stands on. A push the other way forces its head back, is heard in her effort and felt on the pad, then throws her to the other side: alternating is what the view asks for. The heavy motor is felt for the left, the light one for the right. As she wins, it is held further off.
- **Any button helps.** Action, jump, fire, reload or crouch, or a push the wrong way, count for three quarters of a push. Who hammers one button in a fright gets free, a little later.
- **The arrows.** Only after two seconds of doing nothing, two small arrows show low in the view, the one to push to brighter and leaning. She who has shaken one off never sees them again; a save keeps that.
- **The option to hold** the action button stays. It is told in words, by the same rule, since no arrow can say it.

## Checked

- Unit tests: a push, a push the wrong way, other buttons, one side held, who is told and when, and a message coming in and going.
- In the game, on a software renderer: filmed shaken off by alternating, by one button hammered, and with nothing done.
- Not played, nor felt on a gamepad.

## Consequences

- A new kind of message in the manor needs no place of its own on the screen.
- What holds her must keep showing which way it throws her: another enemy's grab needs the same view.

## Alternatives considered

- **Small words in a corner:** missed in a dark room by who looks at the middle.
- **Button icons at once, as most games:** clear, and they turn the scare into a test of reading. They come only when nothing else worked.
- **Nothing at all:** who has never played one would be bitten three times and not know why.
