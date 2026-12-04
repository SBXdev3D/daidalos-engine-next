# ADR-0178: Hands on the handgun, a trial

- **Status:** Accepted, as a trial: what follows it is the owner's choice (see "What the trial is for")
- **Date:** 2026-12-03
- **Amends:** ADR-0177 (the manor's first person had no hands; its handgun now has them, and its reload is the hands' clip; the pistol's trigger and the front of its guard are moved back)

## Context

The manor is played in first person with a weapon that floats in front of the eyes (ADR-0177). The project's owner asked on 3 December 2026 whether it could have realistic hands: a woman's, with realistic movement, weapon handling and reloading, of high quality in both the model and the animation.

Hands are the hardest thing a first-person game shows: they are a quarter of the picture, a few centimetres from the eye, and every player knows what a hand looks like. So before a plan for every weapon and every action, a trial was agreed: hands made completely for the 9 mm pistol alone, in the manor, to be judged in the game and on film.

What exists to start from was searched first. No realistic woman's first-person arms with pistol clips exist under terms a public repository can hold (CC0, CC BY, MIT, public domain). The nearest are arms without clips (a CC BY mesh whose skin tone and thumb do not fit), and gloved pistol clip sets made for a man's arms on rigs of their own. Mixamo's and the paid packs' files cannot be committed. Whatever the mesh, the animation has to be made here.

## Decision

### The trial's scope

In: the handgun in the manor's first person. Holding it, firing, the last round, a reload, a reload from empty, drawing it, the run's carry, aiming, and the finger on the trigger.

Out, on purpose: the rifle, which is held with no hands as before; hands on doors, items and the flashlight; a body, a shadow and a reflection of the arms.

### The arms are MakeHuman's, cut and dressed by script

`make_hands_in_blender.py` builds a woman with MPFB2 (MakeHuman's base mesh and skin, CC0), as the manor's people are (ADR-0143), with slender fingers and wrists. It keeps the arms from the lower half of the upper arm, subdivides them once, and makes fingerless gloves out of the hand's own skin: the mesh is cut at each finger's first joint and at the wrist, the part between lifted 1.3 mm and given a rolled hem. A glove made this way fits in every pose, because it is skinned as the skin under it; the gloves MakeHuman ships were tried first and left an open palm.

Skin and leather are two materials whose textures are baked in Cycles from procedural ones: the skin from MakeHuman's own, with creases at the joints, redder knuckles and freckles; the leather with grain, wrinkles at the knuckles, seams, hems and wear. Base colour, occlusion-roughness-metal and normals, 2048 texels for the skin and 1024 for the gloves, as KTX2. The skin is shaded as skin (ADR-0155).

26,100 triangles of skin and 9,500 of gloves, on 38 bones.

### The hold is solved, not posed

Nobody places these fingers by eye, so `make_hands_clips_in_blender.py` finds the hold from the pistol's own shape:

- **The right hand** is laid by marks (the web under the frame's tail, the knuckles down the grip's right side), then seated: moved until the pads under its knuckles press on the grip as deep as flesh and leather give, and turned about the line of its knuckles until its heel does too. Its fingers close joint by joint until their skin touches.
- **Its first finger** is found three times: along the frame over the guard, nearly straight, where a finger waits; on the trigger, come round the front of the grip into the guard; and with the trigger pulled, as the pistol's own clip of a shot has it. Each time its pad is on what it presses, none of its skin is in the pistol, and its last joint bends less than the one before it, as a finger's does.
- **The left hand** closes round the right: its knuckles at the front of the grip on the left, the first under the trigger guard, seated the same way against the grip and the right hand. Its fingers go across the front of the right hand's and round them as far as they reach, each wanted with all three of its bones on what it holds, so that it holds and does not only reach. Its thumb lies forward along the frame, and the right thumb on its root, beside the slide and not on it. This is the hold shooters are taught, and the one that reads as two hands on one weapon from behind.
- Flesh gives, and the search lets it: the palm's pads, its heel and the roots of the fingers may be 4 mm in what they lie on; the web between the thumb and the first finger is not tested, because it folds round what is held (it ends up to 6 mm in the grip); and the root of the right thumb folds round the frame's tail.
- Skin is tested against the pistol's meshes, one closed piece at a time, and a hand against the other as rounded rods. A point is inside a piece when a ray from it leaves through an odd number of the piece's faces, by two rays of three. The first hold asked instead which way the nearest face of the whole part looked, and that is wrong twice on this pistol: a part is several pieces pushed into one another (the frame is ten), and where a bevel is wider than what it rounds, the nearest face may look anywhere. It called a fingertip in the frame clear, and the free space beside the trigger's guard 13 mm inside, which is where a finger goes to the trigger.
- Every pose the hold is seen in is then audited, bone by bone (how deep in the pistol, how deep in the other hand), and rendered close from eight to twelve sides. A search's own report of what it found is not proof of it.

### The pistol's trigger came back

The pistol of ADR-0177 was drawn with its trigger's face 84 mm from the back of its grip. No service pistol's is that far: a compact's is 66 to 70 mm, a full-size one's 72 to 74. Nothing showed it while the pistol was held by nobody; a hand did. Her first finger, from a knuckle 23 mm in front of the grip's back, could not come round in front of the trigger, and went through the frame or stayed beside the guard.

So the trigger is 16 mm farther back, 68 mm from the grip's back, and the front of the guard 7 mm, for the trigger to sit in it as one does. The pistol looks a little different in both games. Nothing else of it changed: its clips, its parts and its names are the same.

The arms follow the hands by two-bone IK from shoulders fixed under the eyes, the forearm taking most of the hand's twist as a forearm does.

### One model, played as the pistol is

`make_hands.py` writes `pistol_9mm_hands.gltf` beside the pistol: the pistol's own model with the arms added. Same parts under the same names, in the same space, and clips of the same names that move the hands with the parts. So the game holds it, fires it and reloads it as it does the pistol alone, with one animator, and nothing can drift apart.

| Clip | Length | What the hands do |
|---|---|---|
| `fire`, `empty` | 0.30 s | The pistol kicks up 4.5° and back 6 mm in the hands, and settles |
| `reload` | 1.5 s | The pistol comes up into the view, muzzle up. The left hand lets go, the magazine falls, the hand goes down to the belt, comes back with a magazine, pushes it home, and closes on the grip again |
| `reload_empty` | 1.5 s | The same, then the right thumb lets the slide go |
| `draw` | 0.45 s | The left hand comes to the pistol |
| `finger_trigger`, `finger_pull` | | The first finger on the trigger, and pulling it in step with the trigger's own move in `fire`: a layer over the others |

The model rests in the hold, and its skin is bound there, so it is whole before any clip plays. Clips are sampled at 60 poses a second from the solved poses, the left hand's way between them a smooth curve.

The reload's time is the game's 1.5 s, unchanged: the hands were fitted to the game, not the game to the hands.

### In the engine

- `HoldWeaponAs` (factory's `Combat`) gives the player another model for a weapon. The manor asks for the hands' model when its first person is set up; the factory and the view from behind keep the pistol alone.
- `HoldMotion::reloads`: the view takes the weapon through a reload itself, and the game adds no dip of its own. With hands, `StepView` sets it and adds nothing: the clip brings the pistol up, with the arms bending as it does. Without hands the reload of ADR-0177 is unchanged.
- With hands the pistol is held 2 cm higher and 1.2 cm nearer the middle at the hip, where more of them is seen. On the eye it is where it was: the sights are the reticle either way.
- `MoveHands`: `draw` plays when the handgun comes to hand. The first finger has a layer of its own, rooted at `index_01_r`: it rests along the frame, goes to the trigger while aiming and for 1.2 s after a shot, and each shot pulls it.

No change to the animation system: a clip over a rest pose, and a layer by a root's name, were already there.

## What the trial is for

After seeing it, the owner chooses:

1. **Go on**: the rifle, hands on doors, items and the flashlight, and whatever of a body the view should show.
2. **Change where the animation comes from**: keep the arms and the engine side, and replace the solved clips with captured or bought ones, outside the public repository if their terms require.
3. **Drop it**: one constant in `Manor.cpp` and the files beside the pistol.

## Consequences

- The manor's handgun is held by two hands that fire, reload and aim with it.
- The handgun's trigger and guard are where a compact pistol's are, in the factory too.
- The hands are the pistol's: another weapon needs its own hold and its own clips from the same tool, about as much again as this one took for its hold, less for the tool.
- What is weak, said plainly:
  - The motion is solved from poses, not captured. It is clean and correct, and it has none of the small irregular movements a filmed hand has: no fumbling, no weight shift, fingers that all arrive together.
  - The palm is a stiff plate. A real one cups round the back of the grip; this one lies on its side, so the right thumb comes to the frame's left from a little too far right, and lies at an angle to the slide and not along it.
  - The first finger goes between the frame and the trigger by a blend of the two poses. Half way it is in nothing; the rest of the way is not audited.
  - The reload takes its magazine from below the view and shows no pouch. The old magazine falls and is gone.
  - The skin is good at arm's length and plain close to: no veins, no fine hair, nails painted in the texture.
  - The arms end above the elbow. Looking far down would show where: the view does not go there with the pistol in hand, and a body is out of the trial.
  - The arms are seen in the manor's mirrors as the pistol is, held in the air by nobody.
  - After a fast move (the pistol raised to the eye, a hand back from the belt) the bare forearms show the denoiser's grain for about half a second, and each muzzle flash renews it. It is the renderer's (ADR-0121), and bare skin a hand's length from the eye shows it more than anything the games had so far.
- The model and its textures are 9.3 MiB beside the pistol's 4.6 MiB.

## Alternatives considered

- **A free model with clips.** None exists for a woman's arms and a pistol under terms the repository can hold.
- **Bought or captured clips.** The best result for the money, and the second choice above. They cannot be in a public repository, so the trial was made first with what can.
- **Arms as a second model, played in step with the pistol.** Two animators to keep in time, and a hand that slides on the grip whenever they are not. One model cannot come apart.
- **Arms fixed to the view, the pistol fixed to the hand.** The game aims the pistol by its sights; a pistol that follows a hand would aim wherever the animation left it.
- **The game's own reload dip kept under the hands' clip.** It moved the arms as one stiff piece, shoulders included. The clip moves the pistol instead, and the arms bend.
