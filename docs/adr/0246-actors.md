# ADR-0246: Characters that act

- **Status:** Accepted
- **Date:** 2027-01-02
- **Amends:** ADR-0071 (sequences), ADR-0235 (what no clip has), ADR-0244 (her model), ADR-0245 (her face)

## Context

Cutscenes (Phase 43) need people. A sequence could move a camera, a lamp or a door, and play a sound; whoever stood in the picture did what the game had them do. Her model for cutscenes had nowhere to be shown.

## Decision

- **Eight cues tell a character what to do:** `act` (a clip, of the whole body or from the waist up), `walk`, `turn`, `look`, `say`, `face`, `take` and `put`. Each names an `actor`. They are written by hand or in the editor's timeline, as any cue.
- **`scene::Actor` does it,** and adds no animation system: the clips, the feet that stay where they are put (ADR-0235), the breath, the glances, the two-bone arms and the faces are those of the game.
  - **A walk** follows the navigation mesh, doors taken as open, with its corners rounded. It gathers speed and slows down, turns first when its way is behind it, and ends where the cue says.
  - **A look** is the eyes' at once, the head's after, the chest's a little. It is part of whatever else is done.
  - **A hand** reaches for the thing itself, where it is, and the fingers close on it. The thing then keeps the place it had in the hand. It is put down upright, where the cue says.
  - **A line** is a sound at the speaker's head, the lips from its `.lips.json`, an expression and a subtitle. A line not recorded yet is read all the same.
- **The game lends its characters.** `scene::Role` on an entity names it for the scenes, and says what to do as one takes it, moves it and gives it back. The player is `her`; the dead go by their names in the level, and stop hunting while they act. Scenes give them back where they left them, when no cue is left for them and no camera looks.
- **Another model can stand in.** A role may name one: she plays her scenes as her detailed model, where her own stood. It is loaded on the workers, as she comes near a trigger of a sequence that has her, or as the sequence starts, which then waits for it. It is let go a few seconds after its last scene, textures too, so that it costs the rest of the game nothing.
- **A model that can act has an `actor.json` in its folder:** the clips it stands and walks in, its face, and its bones where they are named otherwise. The manor's eight characters have one.
- **A scene that is skipped leaves what it would have left:** everybody where they would be, and what they took or put there. What is only seen or heard is not played.

## Checked

- Unit tests, on a walker of few bones: a way around a corner, its speed, its turns and its end; a way that starts behind; clips that end, hold, loop, or act from the waist up over a walk; a head that turns and a body that does not; a thing taken, carried and put down without a jump; all of it skipped.
- GPU tests: the scene takes a character, shows another model for it, gives it back, and lets the model go; a model let go takes only the textures that no other has.
- A scene in the manor's library on a software renderer: she comes in, looks up, takes a pair of spectacles from the table, speaks, and turns to the butler who comes in behind her. Not measured on a graphics card.

## Alternatives considered

- **Her whole performance as one clip,** from a tool or a capture: the best for a close scene, and it still is possible (`act` plays any clip of hers, and the clip moves her). It cannot follow a room that changes, and each scene would wait for an animator.
- **Her detailed model all the time:** five times the triangles and the textures of two people in memory, for a back seen in the third person and a mirror.
- **The game's own AI moving the dead in scenes:** it goes where it wants.
