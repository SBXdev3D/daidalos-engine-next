# Proposal: depth, a house that remembers and a fight that has choices

*2026-12-14. Draft for the owner, asked for after `manor-feel.md` as more ways to raise the demo, in how it plays and how it looks. Read from the code and the ADRs, not played. Sizes are guesses from reading the code.*

*It follows the owner's rule of 4 December 2026 (ADR-0185): "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo." Every step below lands in the engine or the shared game layer (`apps/game`, after step 0 of `manor-progression.md`), and the manor only places it.*

## Why

`manor-feel.md` makes the house feel alive and makes the player feel like her. Two things are still thin:

- **The fight has few choices.** A zombie is shot until it falls. There is no way around it but walking, no way to spend something other than rounds, and a grab is a scratch (ADR-0148: the lunge, crawling and the grab with its struggle are not there). The genre's tension comes from choices: kill it, slow it, avoid it, or spend a knife.
- **The house forgets.** Since ADR-0185 a fight leaves blood, but for some minutes: the scene keeps 96 marks that come and go, and none are saved. A shot into a wall leaves a flat decal (ADR-0060: "the hole has no depth to look into"). Glass, mirrors and frames don't react. Coming back to a room should show what happened in it.

And three of the moments players remember are plainer than the rest of the house: the puzzles (dials), the notes (a text screen) and the windows (no outside behind most of them).

## Plan: Phase 32

Seven steps, each one branch, one pull request and one ADR, stacked. Phase 31's steps 31.7 to 31.10 and `manor-progression.md` can come before or after: nothing here depends on them, except 32.5 on the progression's crest.

### 32.1 Marks that stay

- **Holes with depth.** A bullet's decal gains a parallax depth in the decal material: a hole into plaster shows its edge and its dark inside, a hole into wood its splintered rim. One set per `surface` (plaster, wood, stone, metal), the surfaces blocks already have (ADR-0153).
- **What comes off.** Plaster dust and chips from plaster, splinters from wood, sparks and a ring from metal, as effect files keyed by surface, like the footsteps' sounds.
- **Glass that cracks** (built with 35.6 as one system of things that break, `docs/ROADMAP.md`). Windows, mirrors and cabinet doors take a crack decal at a hit and break at the second: glass shards as loose objects, the pane gone, the rain heard louder through it. Breakable glass is a tag on a model's node, `"breaks": "glass"`.
- **Frames knocked crooked.** A painting hit swings on a hinge joint (ADR-0126) at its top nail and settles askew; a second hit drops it.
- **The house keeps the marks.** Marks become two kinds: those that come and go (as now, 96), and those that stay, kept per room (a cell, ADR-0089) up to a budget, written in the save. The renderer still draws the 64 nearest of all, so the cost is memory, not frame time. Blood pools and trails (ADR-0185) become marks that stay.

**Size:** medium. About 1,200 lines, the decal and effect content, and a measure of the save's size.

### 32.2 Power and darkness

*Done (ADR-0216), as the owner chose: the wings are lit one after another, a fuse for each. The box is in the pantry, not in the boiler room, which she comes to too late for it.*

The lights already have circuits, switches and a cut that the house uses (ADR-0057, ADR-0183, ADR-0195). What is missing is a reason to choose.

- **A fuse box** in the boiler room feeds the house's wings. The west wing starts dark. The player finds fuses (pickups, in the inventory) and decides where they go: there are fewer than wings.
- **Dark rooms change the fight.** In a dark room the dead see less (the sight cone of the AI takes the light at the player's position) but they still hear. Her flashlight shows her to them. Turning it off to slip past a group is a choice, with the battery (ADR-0058) as its cost the other way.
- **The map** shows which wings have power.
- **The house's mind** (ADR-0194) can still cut a room's circuit as now; a fuse put in by the player is not taken back by it.

**Size:** medium. About 800 lines, the fuse box's model and the level's circuits regrouped.

### 32.3 The dead as the genre has them

- **The lunge:** at close range a zombie throws itself forward a metre and a half. Backing off is no longer enough.
- **Crawling:** a zombie whose legs are cut (ADR-0147) crawls, slowly, and grabs at ankles.
- **The grab, in first person.** First person makes it cheaper than the third-person plan: only the zombie's side has to be animated, and her side is the view. The zombie takes her by the shoulders; the view is pulled toward its face; the player shakes free by alternating inputs (or one held button, an accessibility option), taking damage while held.
- **A defence item.** A knife, or a flash grenade found in the house, is used at once on a grab: she is freed and the zombie stunned. One use each, in the inventory. A grab becomes a cost to plan for.
- **Banging on doors** (with 35.6's doors broken through and 36.6's things pushed in front: the roadmap's Doors step, `docs/ROADMAP.md`). A door she closes in a zombie's face (ADR-0180) is banged on, louder each time, and gives after a few seconds: she gains time, not safety. A locked door holds.
- **The owner's choice:** whether the dead get up again, as the remake's did, unless their head is gone or they are burnt (see 32.4). It is not a stalker (the owner said none), but it makes every body a question.

**Size:** large. About 1,800 lines, three zombie clips keyed by script (as ADR-0178's hands were) or retargeted, and the AI's states. The grab's clip is the risk: see Risks.

### 32.4 Things thrown

- **A bottle** (the house is full of them: kitchen, wine cellar, dining room) is picked up and thrown. Where it breaks is a noise the dead hear (ADR-0190's loudness): they go there (`Investigating`, already in the AI). A way to empty a corridor without a shot.
- **An oil lamp** thrown breaks into a fire on the floor for some seconds (the fire effect exists): the dead in it burn and stay down (the answer to 32.3's choice), and it lights the room.
- Thrown things are loose objects (Phase 21) with an aim arc drawn while held. The weapon is put away to throw.

**Size:** medium. About 900 lines and two models.

### 32.5 Puzzles in the hand

The item view already turns a thing and finds what is hidden under it (`Reveal`, ADR-0150). Only the tin box uses it.

- **The music box** (the nursery's, ADR-0163): opened in the hand, its cylinder is missing a comb tooth. With the tooth found elsewhere, it plays a melody whose notes are the order of something else in the house.
- **A locket** on one of the dead: open it, and the back of the photograph inside has a date, which is a code.
- **The crest** (`manor-progression.md`): its back shows the pattern of the chapel's lock.
- **The dials become things:** the clock gets its face and hands, the portraits their paintings, the valves their wheels and gauges, where the art pass left fins and messages (ADR-0153).

**Size:** medium, mostly content. About 600 lines (a revealed item that becomes two, an item that plays a sound or a sequence in the hand).

### 32.6 Notes as paper

- **The files' screen** (ADR-0166) shows the sheet itself: paper or card by kind, handwriting for letters (an open handwriting font, credited), print for the cook's orders and the kennel book, a child's hand and drawing for Lucie's page, stains and folds.
- **The text** stays one key away, as now, in English or French, and for anyone who can't read the hand.
- Each file names its look in its text file (`"paper": "letter"`), so another game uses the same screen.

**Size:** small. About 500 lines, two fonts and a few paper textures.

### 32.7 Outside the windows

- **The house has an outside behind every window:** the court and its trees from the front rooms, the garden from the east, the lake from the cellars' boathouse side and the attic. Far things are cards and low models lit by the storm; lightning shows them for a moment.
- **ADR-0163 says** the attic's window has no roof around it from outside, and the front's model does not know of it. Fixed with the rest.
- **Rain is heard by window:** louder next to glass, louder still through a broken pane (32.1).

**Size:** medium in content. About 300 lines; the rest is the court's and garden's far models, made by script.

## Order and reviews

*The order across all proposals is now in `docs/ROADMAP.md`; what follows is this proposal's own reasoning, kept for reference.*

32.1 → 32.2 → 32.3, then an owner playthrough (the fight is changed most there), then 32.4 → 32.7. As before, the pull requests are stacked and the owner merges.

If only two steps are done: 32.1 and 32.2. Both build on systems that are already there and change every room.

## Sizes

7 steps. About 6,000 lines of C++, the decal and effect sets by surface, three zombie clips, five small models, fonts and paper, far scenery.

## Risks

- **The grab's animation** (32.3). The free libraries have no paired grab, as `manor.md` said. First person halves the problem; the zombie's side is keyed by script, and if it looks stiff the grab stays the scratch it is and the defence items are used on a knockdown instead.
- **Marks that stay** (32.1) grow the save and the scene's memory. The budget per room is measured; the oldest marks go first.
- **Darkness that only frustrates** (32.2). A dark wing must still be readable: the flashlight's beam, the lightning, the windows. Tuned by playing.
- **Too many systems for a 30 to 45 minute demo.** Each step must be met early and used more than once on the main route, or it is cut. The owner's playthrough after 32.3 decides.

## Questions for the owner

1. **The dead getting up again** unless their head is gone or they burn: yes or no.
2. **The grab's escape:** alternating inputs, or one held button?
3. **Fuses:** a real choice (fewer fuses than wings), or only a sequence of rooms lit one after another?

## The owner's answers (2026-12-18)

1. **The dead get up again:** yes, unless their head is gone or they burn.
2. **The grab's escape:** alternating inputs.
3. **Fuses:** rooms lit one after another, no choice.
