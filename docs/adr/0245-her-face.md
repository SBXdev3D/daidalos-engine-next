# ADR-0245: A face that lives

- **Status:** Accepted
- **Date:** 2027-01-02
- **Amends:** ADR-0235 (what no clip has), ADR-0236 (her lines), ADR-0244 (her model)

## Context

Cutscenes come next (Phase 43), and in the first one she speaks. Her face was a mask: no inside to her mouth, lids that did not close, nothing to move them. The owner asked for expressions after two sheets of her: nervous, angry, scared, surprised, focused, hurt, horrified, exhausted, disgusted, traumatized, and gritting her teeth; and for lips that follow what she says.

## Decision

- **Morph targets in the engine.** A glTF primitive's targets are read with their names (`targetNames` in the mesh's extras, as most tools write them), positions and normals, sparse or not. What is kept is, for each vertex, the targets that move it: 16 bytes each, in half floats. The compute pass that skins a mesh adds them by their weights first, so a face costs nothing where it has no expression, rays and shadows see it, and motion vectors know how it moved. A face that holds still is shaped once (ADR-0207).
- **Shared by name.** The weights are on a model's root, `scene::MorphWeights`, and its parts take theirs by name: `jawOpen` opens the skin and takes the lower teeth and the tongue with it.
- **Her units are the 52 of ARKit,** so that a capture made by a phone fits her later, and a tongue that rises. Each moves her skin, the corners of her eyes, her lashes, her eyes or her mouth. They come from MakeHuman's CC0 face units, carried to her head; the folds that a real brow, nose or eyelid makes are sculpted into them, on a face whose triangles were cut along those folds.
- **A mouth:** two rows of teeth, gums and a tongue, made for the width of her lips.
- **A lid goes round an eye, and a target goes straight.** Halfway along a blink a lid would cut through the eye. A second target holds what is missing there, and comes and goes with the first: 4w(1 - w) of it. `halves` names the pairs.
- **`animation::Face` runs it,** from a file beside the model (`investigator.face.json`): expressions and mouth shapes as amounts of units. It turns from one mixture of expressions to another, each part of the face at its own pace; no expression holds quite still. It blinks by chance, more or less often with what it wears, and its eyes jump and stray as eyes do. A mouth that speaks keeps some of its expression, and gives all of it up for lips that close on a "p".
- **In play her face shows what she goes through** (`LookOf`): a wound first, then what holds her, then her last shots, her wounds, her breath and her fear. It is seen in mirrors, in the third person and in cutscenes.
- **Lips from the recording and its words.** `scripts/make_lips.py` looks the subtitle up in the CMU Pronouncing Dictionary and lays its sounds along the recording where they sound most like it: loud and low for a vowel, a hiss for an "s". It writes `<line>.lips.json` beside the sound, and the game plays both. English only, as her voice is.

## Checked

- Unit tests: targets read from dense and sparse accessors; a vertex split along a seam moves as its original; weights by name, and where they were a frame before; expressions the same at any frame rate, blinks, looks, lips that close; damaged files; everything that her file asks for is in both her models.
- GPU test: a target moves its vertices by its weight, with its motion; a face that holds still is not shaped again.
- The lips, against a speech synthesizer that says when it makes each sound: on 40 of the game's lines, half of the sounds checked are within 17 ms and nine in ten within 33 ms. Her voice is not recorded yet: a real one is harder.
- On a software renderer: each expression on both models, from the front and from the side. Not measured on a graphics card.

## Alternatives considered

- **Bones for her face,** as the roadmap had it: nothing new in the engine, but four bones to a vertex do not make a wrinkle, and lips need dozens.
- **Visemes as targets of their own:** 14 more shapes of her whole mouth. As mixtures of units they cost no memory, and any face with the same units speaks.
- **A speech recogniser to align the lines:** better on a noisy recording, and a large model to install for 33 short dry lines whose words are known.
