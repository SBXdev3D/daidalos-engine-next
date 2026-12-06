# ADR-0193: Nothing on screen but the house: the manor without a HUD

- **Status:** Accepted
- **Date:** 2026-12-07
- **Amends:** ADR-0177 (the first person's reticle), ADR-0180 (the action button's prompt), ADR-0184 (the inventory's health), ADR-0187 (how a wound shows), ADR-0068 (the old demo's track under the score)

## Context

The owner found the manor's feel "average" and wanted to feel that they are her, immersed in a house that is the story's villain. The plan that answers it, Phase 31 (`docs/proposals/manor-feel.md`, accepted on 2026-12-06), starts here. On the HUD the owner's answer was: "Remove it."

What there was: the factory's HUD (`apps/sandbox/src/Hud.cpp`) drawn over the manor as over the factory:

- health and armour as percentages, bottom left;
- the rounds as "magazine / reserve", bottom right, with "Reloading";
- the flashlight's icon and its battery bar, top right;
- under the middle of the view, the action button's prompt as text: "[E] Take: Handgun rounds";
- blood at the edges of the view for a wound;
- in the first person, a reticle at the hip (ADR-0177);
- the inventory's health as a number and a bar (ADR-0184);
- and, under the score, the old factory demo's track, `enter_the_maze.ogg`, at 0.1: the factory's music, playing in the manor since the manor played on the factory's rules.

Armour was never in the manor's level; only its HUD said 0 %.

## Decision

A game's options (`FactoryOptions`) gain three switches, which the manor sets and the factory keeps as they were:

- **`hud = false`: no HUD.** `DrawHud` takes a `HudStyle`. Without its screen, it draws only three things:
  - **a wound as a darkening, not blood:** the same edges and the same blot on the side of the blow, tinted near black (`kWoundShade`). It stays at the edges from 35 health down, where she limps;
  - **a mark at what the action button would be used on**, with no text: a hand for what is done with one (take, open, search, switch, turn, the item box, the typewriter), an eye for what is looked at or read (`MarkOf`). It is drawn where the thing is, projected through the active camera (`ToCanvas`, `Use::place`), kept 46 units from the canvas's edges, and not drawn for putting down what is held;
  - **the last message**, as before ("Locked.", "Not here. Not until I need it.").
- **`marks`: the marks' texture** (`assets/Manor/UI/marks.png`): two white drawings with a soft dark halo, made by `make_prompt_marks.py` in the content scripts.
- **`demoTrack = false`: the score alone.** The manor plays no factory music.

**Her state** is heard and seen, as before: breath, limp, grunts and the darkening. The inventory says it in a word, after the first Resident Evil: **Fine**, **Caution** from 70 down, **Danger** from 35 down (`ConditionOf`, `kCautionHealth`, `kDangerHealth`). There is no number and no bar.

**The rounds** show only in the inventory: each weapon's cell gives the rounds in its magazine, green, or red when it is empty. The reserve is the ammunition's own cells, as before.

**The battery** shows only in the beam, which dims, buzzes and stutters when low (ADR-0058).

**The reticle:**
- The first person's reticle at the hip is no longer drawn in the manor. The raised sights are the reticle, which keeps the owner's choice of a reticle while aiming: the sights already replaced the reticle there (ADR-0177).
- `manor.hip_reticle true` brings back the reticle at the hip.
- The view from behind (ADR-0144) keeps its own.

## Measured

- **Recorded in the entrance hall after its scene:** the hand marked on a box of rounds within reach, nothing else on the screen. The inventory shows "Condition: Fine" and 15 on the handgun's cell.
- **Tests:**
  - unit tests on `MarkOf`, `ToCanvas` (ahead, the view's top edge, sides, behind, a turned camera) and `ConditionOf`;
  - the 88 sandbox and 44 manor unit tests;
  - the 12 manor smoke tests;
  - the full non-smoke run. The audio tests fail only when run in parallel, a known flake, and pass on their own.

## Consequences

- **What a thing is** is no longer named before it is taken: the message that follows the taking names it.
- **The action button's name** is no longer shown. The controls screen still says it.
- **The factory is unchanged:** its HUD, its prompts, its crosshair and its music.
- **Her voice saying her last magazine** (in the plan) comes with her lines in step 31.7.

## Alternatives

- **A HUD that shows for a moment** on a change, as many games do, a "smart" HUD: refused, since the owner said to remove it.
- **No mark at all**, as in some immersive games: without it a key in a dark drawer cannot be told from the dresser around it, and the house is dark on purpose.
- **Text beside the mark:** the mark alone says enough, and text is what was removed.
- **A dot at the hip:** the hip's reticle is kept behind `manor.hip_reticle` for players who want it.
