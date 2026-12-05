# ADR-0187: The second playtest: cloth at half the cost, a nearer and weaker flashlight, dimmer candles, wounds as blood

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0058 (the flashlight's place, and its strength given by the game), ADR-0085 (where a wound came from, and no hit markers), ADR-0183 (the manor's flames dimmed again), ADR-0186 (half the cloth a frame moves, and whose turn it is)

## Context

The project's owner, after playing the manor again with the first playtest's changes (ADR-0180 to ADR-0186) in it, on 4 December 2026:

- "Half per frame cost for cloth"
- "The player flashlight is too far on the left, move it closer to the center and reduce its strength"
- "Reduce the candle light strength, the manor is still too bright"
- "Change the damage indicator for the player and the enemis, i don't want a pixelated style, more realistic"

And, standing since the first: "Any improvement should be done globally if possible, either on the engine part, or game logic, not only in the manor demo".

What there was:

- **Cloth.** `scene::StepCloths` moved 3200 points of cloth a frame at most, the nearest first, and those a frame left out before the others in the next. Six of the manor's curtains in a draught, 3000 points, cost 1.55 ms of CPU a frame (ADR-0186).
- **The flashlight** (ADR-0058) hung 30 cm left of the eye and 15 cm below it, at 1090 cd, in both games. The factory is exposed at EV 3 with its auto exposure; the manor at a fixed EV 0, for its candles. The same beam was three stops brighter there: it burnt the wallpaper white, and came from well left of the pistol.
- **The manor's flames.** Each of its hundred candle flames is the shared `candle.effect.json`, whose particles carry a light of 3 cd (ADR-0053's emitter lights). Beside them are 96 point lights that flicker, at the sconces, oil lamps and lanterns, already halved above 2 cd by ADR-0183, and five fires. Halving the 96 alone darkened the frame by 1 to 7%: most of the candlelight was the flames' own.
- **Wounds on the HUD** (ADR-0085): a flat red over the whole view after a blow, an arc of thirteen red squares around the crosshair toward the attacker, and four corners of squares when a shot hit a zombie, red when it killed. The canvas drew no rotated shapes then, so all of it was squares.

## Decision

### Cloth: half the points, and turns by waiting

`StepCloths` moves 1600 points a frame at most: some three curtains. Eight of the manor's curtains in a draught, measured as one frame after another on the CPU (`StepCloths.ARoomOfCurtainsInADraughtIsMovedWithinTheFramesPoints`), cost 0.86 ms a frame for 1500 points, against 1.58 ms for 3000 at the old bound. Nothing else in a frame costs anything to speak of: with every cloth out of reach, `StepCloths` takes a microsecond. Halving it showed a fault in whose turn it was. Every curtain a frame left out came before the others in the next, but among them the nearest went first. Once a cycle took more than two frames, the nearest were left out again and were first again, and the farthest never moved. A cloth now counts the frames that left it out (`HungCloth::waited`). Those that waited longest go first, then the nearest.

What a cloth is owed for the frames it missed still stops at two frames' time. A cloth's longest step (`physics::Cloth`) goes from 1/30 s to 1/20 s, three frames at 60 a second. A cloth that moves every second or third frame keeps its pace.

A longer step is taken in more steps within it (`physics::ClothSubsteps`): four, as before, for a frame at 60 or 30 a second, and six for a step of 1/20 s, so that none is longer than 1/120 s, as none was before this. In four, a 1/20 s step left the links softer: in a 50 m/s gale (`Cloth.AGaleALongFrameAndNoTimeAtAllDoNotBreakIt`), a cloth stretched by 22% where it had stretched by 16%, and by 29% in the Linux build with ASan, over the test's 25%. In six, by 15%. Measured again on one machine, the eight curtains cost 0.97 ms a frame in six against 0.79 ms in four, since those that waited two frames take six; the 1.58 ms of the old bound is still far off.

### The flashlight: nearer the middle, and the game's strength

- **Its place, in the shared rules:** 12 cm left of the eye instead of 30 cm, still 15 cm below it. From the eye its shadows would fall straight behind what casts them. At 12 cm they still show beside it, and the beam comes from by the pistol.
- **Its strength, the game's:** `FactoryOptions::flashlightCandela`, through `BuildOptions` to the `Player` (`flashlightCandela`), read where the light is made and where the battery dims it. 0 is the factory's 1090 cd, which suits its exposure. The manor gives its own: 180 cd. Filmed against the dining room's dark north wall at 1090, 300, 180 and 100 cd: 1090 burnt the wallpaper, 300 still glared, 100 barely held the room, and 180 lights the wall without burning it. At EV 0 it is about the factory's beam at EV 3, a little brighter.

### Candles of one candela

- **The flame's own light, in the shared effect:** `candle.effect.json` gives 1 cd instead of 3. A candle gives about one candela, the unit's own measure, and the engine's lights are in physical units (ADR-0043). It is the light of every candle in every level: the manor's hundred, and the effects room's and gallery's.
- **The lamps beside them, in the manor:** `manor_switches.py` (the scripts repository) dims every flame once the lamps are on their circuits. Every point light that flickers and is on no circuit gives half its light (`FLAMES`): the 96 at the sconces, oil lamps and lanterns. The level is built from its grey box (`build_manor.py`), so the pass is made once. Only those 96 intensities changed in `Manor.level.json`.

The fires, which are aimed lights, the bulbs a switch puts out and the moon are as they were.

### Wounds as blood, in the shared rules

Two images, made from noise by `make_hud_blood.py` (the scripts repository), so they carry no outside licence:

- `Factory/hurt_edges.png`: blood at the edges of the view, thick and dark in the corners, its inner border uneven.
- `Factory/hurt_blot.png`: a blot of it, its rim soft and uneven.

`WoundViewOf(Player)` says how much of each shows, and the HUD draws them with the canvas's images (linear, blended):

- **A blow** brings the edges at once to 80%. They ebb as the flash ends (0.35 s), and some stays while the blow's side shows (1.2 s).
- **The side it came from** is the blot, laid beyond the edge of the view that way, toward the attacker as the player faces. Only its rim shows. It turns with the view, so a blow from behind is at the bottom and one from the left is at the left. A blow from nowhere known has no blot.
- **Low on health**, under 35, the edges stay, up to 60% at the last point.
- **In death**, all of the edges, over a darker view.

The enemies' marker is gone. A hit is seen where it lands: the blood thrown from it (ADR-0185), the flinch (ADR-0085), the sound. `Player::hitTime` and `hitKilled` went with it. The world is still muffled for the flash (ADR-0067), and the first-person camera still rolls (ADR-0177).

## Consequences

- Cloth costs about half what it did: 0.86 ms a frame instead of 1.58 ms for a room of curtains in a draught. Of six curtains in reach, three move each frame. Those that waited two frames take six steps within their step, which gives back some of it (0.79 ms to 0.97 ms on one machine), and keeps them as stiff as they were.
- The same views of the manor, filmed before and after, are 22 to 31% darker on screen with both changes to the candles, about one stop of light. Halving the 96 flame lamps alone made 1 to 7%.
- The manor's rooms are darker everywhere their flames light them. The bulbs a switch puts on are now what makes a room bright: a reason to find the switch.
- The factory's beam is as bright as it was; only its place changed, in both games.
- With more than nine of the manor's curtains in reach, a curtain moves every fourth frame or less often. It then loses some of its pace: one that moves every fourth frame sways at three quarters of its speed.
- Without a hit marker, a shot that hits something in the dark is known by its sound and its blood only, as in the survival horror the manor takes after.

## Alternatives considered

- **Cheaper cloth instead of less of it:** three substeps instead of four, or fewer points to a curtain. Both change how every curtain moves, and fewer points shows as coarser folds. Moving the farthest less often is not seen.
- **A 1/20 s step in four steps within it:** cheaper, but softer in a strong wind (above). Counting the steps within in the frame's budget instead of the points kept the cost (0.70 ms), but moved 1000 points a frame instead of 1500: the curtains waited longer, lost their pace, and of eight, one moved once in eight frames.
- **The manor exposed brighter, rather than a weaker beam:** EV 0 is set for the candles. The beam is the one light that is wrong there.
- **Dimming the candles with the exposure:** that also darkens the bulbs, the fires and the beam, which were right.
- **A softer marker for hits, a red tint, a thinner cross:** still a mark on the screen that the world does not make. The owner asked for realism.
- **A shader for the wound, blurring and darkening the view:** heavier, and a post-process the HUD does not own. Two images drawn over the view give the look for next to nothing.
