# ADR-0220: Ladders, and a climb any body can do

- **Status:** Accepted
- **Date:** 2026-12-25
- Step B4 of the roadmap: 38.1 of `docs/proposals/ladders.md`. Her own climb, with its controls and her view, is B5 (38.2).

## Context

A ladder was a box one floated up in, with no hands and no feet, and no level had one. The proposal asked for a ladder with rungs, and for a climb that puts any body's hands and feet on them.

**Clips.** The owner wants CC0 only (answer 17). Quaternius' Universal Animation Library, whose page is tagged "climbing", was downloaded: its free version has 46 clips, none on a ladder. Only the page of its second library was read: it speaks of parkour and names no ladder. KIT's motion database has a capture on a ladder, but asks to be cited and says nothing of CC0. So the climb is IK alone, as the owner had settled for that case.

## Decision

- **A level entity's `ladder`:** the foot of the line its rungs are on, `lean` in degrees, `width` between the rails, the `first` rung, the `spacing` and the number of `rungs`, the length of the `rails`, the `floor` at its top (none when it ends against a wall), how far behind the ladder one stands on it (`landing`), and its `surface`. Who climbs is on its +Z side. The lean is its own because a model may lean within its file, as the library's ladder does.
- **`animation::Climb` is the solver.** It knows a ladder in the world and a body's lengths, which `ClimberRig` measures from the pose its model rests in. It plays no clip, and gives the hips, the back and each hand's and foot's place at any moment.
  - **A step is one rung.** The lower foot and the opposite hand go past the others to the next free rung, and the body rises by one. Each side has every other rung, so where one got on from changes nothing.
  - **It never rests with a limb in the air.** With nothing asked, it finishes the step. Asked the other way, it goes back over the same step.
  - **The hips** hang a little over a third of a leg out from the rungs, over the foot that stands, and rise in steps rather than evenly. Over the last rung the hands take the rails, or the floor's edge.
  - **Getting on and off** are passages between a place to stand and a rest on the ladder: from the floor, and over the top. Down from the top is the climb over it, backwards. She first walks and turns to the place each one starts from, so any place within reach will do.
- **`ClimberRig::Apply` puts it on the skeleton,** over whatever the Animator plays: hips, spine, neck, two-bone IK to the palms and soles, their turn, and the fingers closing on what they hold. A leg too short for a flat foot lifts its heel. The climb takes the body over and gives it back in a fifth of a second.
- **`scene::Climber` moves who climbs** and its character with it, which is placed and not swept, so the ladder's own collision is not in its way. Rays from the hips up stop it under anything shut or anyone above, and it does not go over the top where there is no room to stand.
- **Contacts** are given as each hand and foot meets a rung, for the game's sounds.
- **In the editor:** a section of the inspector, the rungs and rails drawn over the model, and a box where one stands at each end, red without room. The map check warns of a first rung too high, rungs too far apart, rails too close, and a floor far from the top.
- **A test level,** `Manor/LadderGallery.level.json`: the library's leaning ladder against a shelf, and an upright iron one with rails over its floor. A mannequin with a `ladder` in its tags climbs each up and down.

## Checked

- On a made-up person, on three ladders (upright, leaning with close rungs, turned with rungs 37 cm apart): at rest every palm and sole is within 1 cm of its hold; through a whole climb from the floor over the top, and back down, within 3 cm, with no jump of the hips or of a limb between frames.
- One step is one rung and two contacts, the foot's then the hand's, in the other order going down. Got on from four places and directions, it holds the same rungs.
- Something over it sends it back to the rung it came from. It climbs at the speed asked, at 30 frames a second as at 240.
- In the manor's game: the investigator filmed on both ladders, from behind, from the side and from above. Run on a software renderer; not yet seen on a graphics card.
- The editor's inspector and outlines are compiled and the map check tested, but nobody has used them by hand yet.

## Consequences

- **The player did not climb them yet** when this was written. ADR-0240 has her climb them, and the old box is gone.
- Someone on a ladder is not saved on it: B5 does that for her, and D8 for the dead.
- A knee can go a little through a rail: legs are bent out to the sides, without a look at what is there.
- A ladder on a mover is read once, as one gets on: it must stand still while climbed.
- The rungs are typed in, not found in the model.

## Alternatives considered

- **A clip's timing with IK over it,** as the proposal had it: there is no clip. A CC0 one found later can play under the climb, for the back and the shoulders.
- **Both hands and feet on the same rungs, one rung at a time:** twice as many movements for the same height, and it looks like a child's first climb.
- **Sweeping the character up the ladder:** its own rungs and the floor's edge would catch it.
