# ADR-0244: Her model, made anew, in three weights

- **Status:** Accepted
- **Date:** 2027-01-02
- **Amends:** ADR-0178 and ADR-0237 (the arms of the first person), ADR-0231 (her ponytail), ADR-0243 (her model)

## Context

The heroine was MakeHuman's stock young woman in a stock casual suit: 58,000 triangles, 1024-texel textures. The owner asked for a much better model after reference images: an Asian woman of 25, a high ponytail, a worn leather jacket, a torn pair of jeans, boots, a thigh holster, fingerless gloves. Since ADR-0243 mirrors and shadows have her in play, and later cutscenes are to show her face close.

## Decision

- **One source, three weights.** The engine has no levels of detail, and needs none for one person whose uses are known:

  | Model | Triangles | Textures | For |
  |---|---|---|---|
  | `investigator_cinematic.gltf` | 299,000 | up to 4096 texels, 92 MB | Cutscenes, her face close |
  | `investigator.gltf`, its visible parts | 97,000 | half of those, 26 MB | Play: mirrors, her own legs, other cameras |
  | `investigator.gltf`, its shadow parts | 7,500 | none | Every shadow of the model for play |

  The lighter ones are made from the full one by simplification; zips' teeth become blocks. All have the same bones, so every clip plays on each.
- **A plain shape casts the shadow.** A glTF node whose extras say `{"shadow": "only"}` shows in shadows and nowhere else, and one that says `{"shadow": "none"}` casts none (`resources::ModelNode`, `MeshRenderer::shadowOnly`). Shadow rays then meet a closed, opaque shape: no strand of hair whose texture must be read to know whether light goes through. The shape is 2 to 6 mm inside the surface it stands for, so that it does not shade it. Who hides the figure hides its shadow. The model for cutscenes casts its own.
- **The hands of the first person keep the full quality:** the jacket, gloves and skin of the full model, 49,000 triangles of them, with its textures. They are the nearest thing on the screen. The two models of hands are in her folder now, `pistol_9mm_hands.gltf` and `bolt_action_rifle_7_62_hands.gltf`: they are hers, not what the games share. Every clip is as it was.
- **Her hands in her body's clips are posed anew.** The clips come from a library made on another skeleton: on hers the fingers twisted as well as bent, up to 57°, and the thumb stood out. In every clip each joint now only bends, between a hand at rest and a fist, as far as the clip had it closed; the thumb lies by the first finger, or over it in a fist, at a place found from the distances between the fingers; neighbours keep together; all move a little and are never still. Where the hands are free, the forearm and the wrist turn until the palm is towards her.
- **How she is made:** her body is MakeHuman's base mesh, shaped by its own targets; her head is sculpted on it, her clothes are cut and simulated on her in Blender, sewn and given their metal by script, and her hair is grown in cards. Her skin's colours are fitted from the owner's reference picture; the rest is painted by script. Eyes, lids, lashes and lips are parts of their own, for the expressions to come. The scripts are in the author's scripts, not here: they need the reference pictures and hours of simulation.

## Checked

- Unit tests: what only casts a shadow shows in shadows alone and is hidden with its figure; her model for play has a plain shadow, no other, and is no heavier than it should be; her hands have every joint and every clip that they had.
- On a software renderer: the two models side by side, their shadows on a wall, running, in the manor by candles and by her flashlight, the pistol, the rifle and its reload, the ladder and looking down it, a mirror, the flashlight on her jacket.
- Not measured on a graphics card.

## Alternatives considered

- **One model everywhere:** 299,000 triangles skinned each frame for a mirror and a shadow.
- **Levels of detail in the engine, by distance:** she is always as near as she is. They may come for the dead.
- **The model for play as its own shadow:** simpler, and its hair costs shadow rays the most.
