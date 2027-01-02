# Proposal: cinematics, Phase 43

*2027-01-02. Asked for by the owner: cinematics inside the game, made from storyboard videos that the owner has an AI generate. Agreed the same day: the missing parts of the engine first, then one short scene as a trial.*

## Where things are

- **There already:** a timeline of cues started by a trigger (ADR-0071), edited in the editor (ADR-0079): camera paths of three kinds with focus pulls, shake, sound with ducking, subtitles, lights, particles, fades, things moved, events for the game's code. The trailer is made of them (ADR-0168), and any run is recorded to video (ADR-0123).
- **Missing:** nobody acts. No cue plays a clip on a character, walks them to a place or turns their eyes. The lens has one length. The camera cuts to a cinematic and back. Her face does not move (B9).
- **Her full model is made for this** (`investigator_cinematic.gltf`, ADR-0244) and nothing shows it yet.

## What a storyboard video is for

It is a reference, followed shot by shot. It is not converted.

| From the video | How it is used |
|---|---|
| Cuts, order, lengths | Taken as they are |
| Framing: height, angle, lens | Matched by eye and by the room's own lines, in the real room, against a frame of the video |
| Camera moves | Made again as keys; one clear move per shot |
| Light and mood | A guide for the shot's lights |
| Bodies | The gesture and its timing. The movement itself from a library, from a film of the owner, or posed; an AI's bodies do things that bodies do not |
| Faces, lips, fingers | The idea only: from B9's expressions and the hands' own poses |

Where the video's room and the house differ, the house wins and the intent of the shot stays.

**What the owner gives for each shot:** the clip (1080p if possible, the whole body in it where the movement matters), the room, who is in it, what happens, the words said. The videos are the owner's and stay out of this repository.

## Plan

### 43.1 Characters act

- Cues for a named character: play a clip (blended in and out, over the whole body or from the waist up), walk to a place along the navigation mesh with D10's feet, turn, look at someone or something with eyes, head and chest, take and put down a thing.
- The game's own control of a character (hers, the dead's) stops while a scene has them, and takes them back where the scene left them.
- Her full model in place of the light one while a scene shows her, loaded before the scene needs it and let go after.

### 43.2 The camera as a film's

- A lens per key, so that a shot can be wide or long, and zoom. Focus that can follow a character instead of a distance.
- A camera fixed to a moving thing or person, and a handheld one that breathes.
- From play into a scene and back: a cut, a fade, or the view that leaves her eyes and returns to them. Nothing of the last shot's picture (denoiser, exposure) is carried over a cut.

### 43.3 Scenes as part of the game

- Skipped by holding a button; what a scene changes in the house (a door, a light, a thing taken) is done all the same when it is skipped. Never started in a fight, never saved in the middle. Paused with the game.
- The bot of C2 plays and skips every scene in CI.

### 43.4 Made shot by shot

- In the editor: a track for each character and one for the camera, the scene stopped at any time, and a frame of the storyboard laid over the view to match it.
- A script that cuts a storyboard video into shots and writes the sequence's skeleton: lengths, a still of each shot, empty camera keys.

### 43.5 One scene, as a trial

10 to 20 seconds, two or three shots, from the owner's storyboard. Judged by the owner before any other is made.

## Questions

| | Question | Recommended |
|---|---|---|
| 30 | Which scene is the trial? | Her first steps in the hall: one character, the best known room, no words |
| 31 | Do scenes show her from outside, or through her eyes? | From outside; through her eyes only for what happens to her in play |
| 32 | Black bands above and below, as a film's? | Yes, thin ones; they also tell the player that the controls are not theirs |
| 33 | Does she speak in them? | Not in the trial; lips that follow words come after B9, if asked |
