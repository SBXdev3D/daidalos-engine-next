# ADR-0236: Her body, heard

- Status: Accepted
- Date: 2026-12-31
- Step B1 of the roadmap: 31.7 of `docs/proposals/manor-feel.md`. Builds on ADR-0194's fear, ADR-0192's voice and ADR-0067's mix.

## Context

The house's mind measures how afraid she is, and nothing of it reached the player but what the house did next. She was heard when struck, killed, or out of breath from a run. In danger of dying she limped, in silence. The heartbeat was a synthesized layer of the score, at one pace.

## Decision

- **`game::Body`** decides, in `apps/game` and without a scene, from her fear, her breath left, her wounds, the dead about and what startled her. `HerBody` in the games' code plays it.
- **Breath**, one at a time: uneasy, afraid, in pain once in Danger, and out of breath from a run, which is over the others. Calm, or in a safe room, she is not heard.
- **She holds it** crouched within 5 m of one of the dead that has not found her, 14 seconds at most, and lets it go after. Hunted, there is no letting go. It changes nothing of what the dead hear: it tells the player that one is near and does not know.
- **She gasps** at a blow of the house (its events' `startle`), 10 seconds apart at least.
- **Her heart** is heard from a fear of about a half, 66 to 138 beats a minute, comes within a second and goes over several. With a heart of her own the score's layer of it is silent; the other layers come in when they did.
- **Her hand** trembles: the flashlight's beam, by a third of a degree at most. The view does not.
- **Her steps** have her clothes, and from two keys on, the bunch she carries; louder at a run, nearly nothing crouched.
- **She speaks** (`game::Remarks`) of a door that slams, one of the dead heard near, her last magazine, falling into Danger, a locked door, what the house does, and a long silence. 25 seconds apart at least, minutes for the same subject, never hunted and never while she holds her breath; what goes unsaid then stays so.
- **All of it is files** in the voice's directory. What a voice lacks is not heard: the factory, which has none, is as it was.
- **Her lines are written, not recorded.** The owner makes them (`docs/voice-lines.md`). Until a line's file is there it is neither said nor shown.

## Sounds

Recordings under CC0, cut and levelled: `assets/Shared/Sounds/RECORDINGS.md` lists them. The breaths loop from a quiet moment to a quiet moment, over 8 to 17 seconds.

## Not done

- The flashlight that rattles at a run: no recording found that does not sound like the keys.
- What she says on finding a body: the house has no such moment yet. The scenes' lines are the sequences' own.
- The breaths are several women's. One voice for all waits on the owner's.
