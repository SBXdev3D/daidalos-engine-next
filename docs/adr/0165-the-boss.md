# ADR-0165: The boss

- **Status:** Accepted
- **Date:** 2026-12-03

## Context

Manor step 29.4 (`docs/proposals/manor.md`): "a CC-BY monster, or one made from MPFB2 and sculpted shapes. It has three phases in the chapel, weak points to shoot, and a ragdoll death."

The chapel (ADR-0164) held a stand-in: one of the house's dead with more health. The valves' puzzle opens its door, and the boathouse's key lay on its floor for whoever walked in.

What the game's creatures were until now: a breed is one set of numbers for a creature's whole life (ADR-0149), a shot counts where it strikes the creature's capsule, and a creature that is hit flinches.

## Decision

**He is the master of the house, made by script** (`make_boss.py` and `make_character_in_blender.py`, in the scripts repository), from the same MakeHuman assets through MPFB2 as the house's dead, on the same skeleton: the clips, the ragdoll and the wounds are theirs, and nothing needs an attribution.

- He is MakeHuman's tallest, heaviest man, 2.4 m, in his suit's trousers and bare above them. His skin is greyed, bruised, bloodied and grimed as the dead's is.
- The script sculpts him: his right arm is swollen into a club, a hump is raised on his back, and his flesh is made uneven above the waist.
- **Three sacs grow through his skin,** on his chest, on his back and on his right shoulder. Each is a mesh `sac_<n>` over a wound `pit_<n>`, with an empty `weak_<n>` at its middle that its bone carries, turned so that its +Y looks out of his body.
- The sacs glow, 0.8 nits of orange: they show where he is in the dark and light nothing (`extras.light` false). At 4 nits they were white under the chapel's exposure.
- His clips are Quaternius' (CC0): the dead's walk and idle, a hook for his blow, a shield dash for his charge, a death and the hit reactions.
- His ragdoll weighs 260 kg (`make_ragdoll.py --mass`). At the dead's 75 kg, the shots that killed him threw him over the altar.
- 33,390 triangles, 53 joints, 3.7 MB with his textures.

**A breed can become another** (`apps/sandbox/src/Breeds.hpp`). `turnsAt` is the health at which it does, `turnsInto` what it becomes, and `turning` the seconds it staggers when it does. The boss is three breeds with the same body and the same 600 of health:

| | From | Pace | Blow | Charge |
|---|---|---|---|---|
| `kBoss` | 600 | walks at 1.25 m/s | 30, from 2.1 m | none |
| `kBossCharging` | 400 | 1.4 m/s | 30 | at 7.5 m/s, then winded for 2.2 s; one every 6 s |
| `kBossEnraged` | 200 | strides at 2.2 m/s | 35 | at 8.5 m/s, then winded for 1.4 s; one every 4 s |

- The investigator walks at 1.2 m/s and runs at 4.3: she outruns him on foot, and cannot outrun a charge.
- **The charge** (`charges`) is the dogs' leap made to be seen coming. He charges at who he sees between 4.5 m (`chargeFrom`) and 11 m away. He turns to her while he gathers himself (0.8 s, and 0.6 s enraged: `leapSprings`), then runs straight for some 6.5 m: he no longer turns, and a step aside is enough. He strikes her if he passes within three quarters of his reach. Then he stands winded (`winded`), his back to where he came from.
- **His hide** (`hide`) lets 0.4 of a shot through. **A shot that finds a sac** takes 1.5 times its damage (`weakDamage`, within `weakRadius`, 0.24 m): a rifle shot takes 75 in a sac and 20 in his trunk, the handgun 15 and 4. Eight rifle shots in the sacs kill him, or forty of the handgun's.
- **A sac on his trunk is found only from the side it faces** (`WeakPointShot`, `apps/sandbox/src/Wounds.hpp`): the chest's from in front, the back's from behind, which is what the winded pause is for. The shoulder's is found from every side: his arm turns it every way.
- **At each change the sac hurt most bursts:** its mesh goes, blood spurts, he staggers for 2 s and roars. The last bursts when he dies. So the fight has three sacs and three phases, and what is left to shoot gets harder to reach.
- He does not flinch (`flinches`), sees in the dark as far as in the light (`nightSight`: the dead see who stands in the dark only up close, ADR-0070, and the chapel is dark), stays within 9.5 m of the chapel's middle (`leash`, about his `home`), and takes 2.6 s to rise when he is woken (`rouses`).

**A shot can find what the capsule does not hold.** Hunched, his shoulder's sac is outside his capsule, and a shot there struck the wall behind him.

- `WoundZombies` now takes a shot that struck something else, or nothing, if it passes a weak point before what it struck.
- The third-person aim does the same (`WeakPointSeen`): when the camera's centre passes a sac, the investigator aims at the sac's middle, not at the wall behind it.
- A sequence's `shot` cue that strikes nothing is still told to the game, with where it went.

**The chapel shuts behind who comes in** (`manor_plan.py`'s `BOSS`, `make_manor_greybox.py`):

- A trigger from wall to wall, inside the door, plays `boss.sequence.json`: the door slams, dust falls before the altar, and two new events are said. **`seal <key>`** shuts the doors of that key and holds them (`Door::sealed`, saved): they answer "It won't open. Something holds it shut." **`wake boss`** wakes him (ADR-0162).
- Until then he waits 9 m under the floor. What sleeps is unseen but still a body, and at his place before the altar he could be walked into and shot.
- **He carries the boathouse's key.** A creature's `drops` tag names an entity of the level that lies where it dies (`drops_lift` over the floor). The card waits 3 m under the floor until then. The tunnel's door needs it, so nobody leaves the chapel while he lives.
- **His death plays a sequence** (the `dies` tag, a path under the assets' root): the vaults shake, dust falls, and after three seconds `unseal valves` lets the door go.
- A save keeps his health, and a load makes him the breed that health makes him, with as many sacs burst as he has changed. A dead one's key lies where he fell.
- The chapel gets a box of handgun rounds on the shut coffin and a first aid kit on a pew, with the rifle rounds already on the west tomb.

**Staged, not played.** `stage_boss.py` (scripts repository) starts the investigator inside the trigger with `sandbox.start`, holds a camera with a check sequence, and fires `shot` cues at the sacs' own nodes, from her muzzle or from behind him. Its plans are the first change, the second, and the whole fight to his death.

## Consequences

- **Seen**, from recordings on Ultra with no key pressed:
  - the door is held, he rises before the altar and roars, walks to her and strikes: her health goes from 80 to 50 to 20;
  - after three rifle shots in his chest's sac it bursts, and he charges from then on: he gathers himself, crosses the nave, strikes, and stands winded with his back's sac showing;
  - after three in his shoulder's he strides and charges sooner;
  - two in his back's, from behind, kill him: he falls as a ragdoll, the key lies where he stood, the vaults shake, and the door is let go.
- **Tested:**
  - `BreedsTest`: the three breeds follow one another at their thirds of his health; he is outrun on foot and his charge is not; the house's others have no hide, do not change and do not see in the dark;
  - `WoundsTest.AShotFindsTheWeakPointThatFacesIt`: a sac is found from its side only, one that faces no way from every side, and a burst one never;
  - `BlocksTest.ADoorTheManorHoldsShutIsLetGoByADeath`: a trigger that seals a key's doors wakes a creature whose death unseals them, which drops a key of the level's, and both wait under the floor until then;
  - `BlocksTest.TheManorsTriggersNameWhatIsThere` also reads the sequence a death plays;
  - `manor.smoke.boss` starts inside the trigger and fails unless he wakes.
- **Not tested:** the fight was not played with keys. Nobody stepped out of a charge, aimed at a sac with the mouse, ran out of rounds, or picked the key up from beside his corpse. The numbers are first values: step 30.2 balances them against what the house gives (four boxes of ten rifle rounds and eleven of twelve for the handgun, in all). With 3 times the damage in a sac, the first value, four rifle shots killed him.
- **Found on the way:**
  - **The frame limit ended the manor's smoke tests behind the loading screen.** `manor.frames 150` counted the frames drawn while the house loaded, and the house takes longer: the three tests quit before the level was built, and passed. The limit now counts only frames with a level on the screen. They take 35 s each, and they play the house.
  - **`Teleport` did not move the player's entity,** only their body: triggers test the entity, which the player's movement writes, and a player who waits (in a cinematic) stayed where they were for the triggers. It moves both.
  - **A shot wounded what still slept:** an unwoken creature is unseen, not gone. Shots now pass it; it is still solid, which is why he waits under the floor.
  - Blender's glTF exporter writes an empty's local Z, when a bone carries it, as its node's +Y: the sacs' markers are turned for that.
- **GPU time** (RTX 3090), logged over a hundred frames from the level's 600th, at native 1080p with dynamic resolution off, from inside the chapel's door:

  | | High | Ultra |
  |---|---|---|
  | He sleeps | 10.8 ms | 13.4 ms |
  | He is awake, before the altar | 11.3 ms | 13.4 ms |

- **Known limits:**
  - but for the sacs, a shot counts only where it strikes his capsule: hunched, his head and his club arm reach out of it, and a shot there passes;
  - the sacs glow at one strength: they do not swell, pulse or dim as they are hurt;
  - a charge into one of the chapel's columns was not staged: a column may be too good a shelter;
  - his voice is the dead's moan, pitched down;
  - the key lies where he died, and his corpse can lie over it;
  - he has no clip for rising: he is simply there, in the dust, when the door slams, and stands for 2.6 s;
  - his `run` clip is not used: enraged, he walks faster.
