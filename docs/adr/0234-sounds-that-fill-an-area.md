# ADR-0234: Sounds that fill an area

- Status: Accepted
- Date: 2026-12-31

## Context

The rain of the manor's opening came from one side. Every sound in the world was a point, heard through the HRTF from exactly its direction, however large what makes it is: the court's rain, 46 m by 22, came from a point 5 m up in its middle. Its volume was already even within `min_distance`; its direction was not.

Looking over every way a sound takes to the ears turned up a second fault. The HRTF was measured on a head whose ears differ: with noise, a sound straight ahead was 2.0 dB louder on the right, one above 2.9 dB, one behind 0.8 dB on the left, and a sound on the left did not mirror one on the right by up to 3.3 dB.

The project's sounds were looked over for the same fault. The 226 recordings are balanced: 221 are mono, and the stereo ones' two channels differ by less than 0.1 dB. The player's own sounds, the music and the thunder have no position and are even. Buses, the muffling, the limiter, the reverb and miniaudio's panner treat both ears alike. Fires, drips, lamps, fans, alarms, doors, impacts, explosions and the dead are where they are heard from. What fills a place, and was a point, was the weather, the wind, the water, a lift for who rides it, and a conveyor belt.

## Decision

- `PlayOptions::area` is a list of boxes, around the sound's position and along the world's axes. Inside one, a sound is even in both ears, at full volume, and nothing muffles it. Outside, it comes from the nearest point of the nearest box; its distances count from there, and so do the walls in between.
- It turns from even to directional without a jump: `directness = d / (d + r)`, with `d` the distance to the box and `r` half its size across the way to it. A wide area still surrounds from a few meters off; a small one is a point.
- A point is unchanged beyond half a meter. Nearer, it evens out, so that it does not jump from one ear to the other when the listener passes through it.
- Steam Audio's binaural effect takes it as its spatial blend, miniaudio's panner as its directional attenuation: both paths behave alike.
- Both ears are the HRTF's left one: the right hears the world mirrored, directly and around walls. It costs a second binaural effect a voice, 0.4% of a core instead of 0.25%; a voice that its distance has faded out no longer runs any, and most of a level's loops are.
- In a level, `"sound": {"area": [{"center": [...], "size": [...]}]}`; the editor's inspector edits the boxes and draws them.
- Areas given: the rain on the court, on the garden with the yard, and on the lake, the lake's water, the rain on each window (its pane), in the effects gallery the rain, the snow, the wind and the fog, and in the physics gallery the belt. A lift's sounds fill the box around the bodies it carries (`scene::CarriedBounds`). The rain's distances were shortened with it, since they now count from its edge.

## Consequences

- One area can have several boxes: two sounds of one recording side by side would add up where they meet.
- A box must not reach into a room: whoever stands in it hears the sound as if outside.
- Boxes do not turn with their entity.
