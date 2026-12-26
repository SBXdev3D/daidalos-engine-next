# ADR-0225: Things in the way of the dead

- **Status:** Accepted
- **Date:** 2026-12-26
- **Amends:** ADR-0199 (the doors), ADR-0209 (open leaves were not on the navigation mesh), ADR-0210 (the crowd), ADR-0224 (what is loose and heavy)

## Context

The roadmap's D12, step 39.4 of `docs/proposals/walking.md`. No chair in the manor could move, and the dead walked round each as if it were a wall. An open door's leaf was solid, but the navigation mesh knew nothing of it: one of the dead walked into it until it gave up.

## Decision

**What is light is pushed.**

- A character has a `strength`, in newtons: how hard it pushes a loose body it walks into. The dead have 150, one that crawls 60, and she keeps the 100 she had.
- A loose body is not on the navigation mesh, so the dead walk through where a chair stands, and it goes over.
- It is silent (the owner's answer 23). What one of the dead pushes makes no sound of its own, neither for her nor for the others, until it has lain still for 0.6 s.
- In the manor, 22 chairs and stools are loose: 5 kg and 2.5 kg, with their hull as their shape. A save keeps where they lie.

**What is heavy is walked round.** That is ADR-0224's `blocks`: once it lies still, it is cut out of the mesh.

**An open door leaf is on the mesh.**

- When a leaf stands open, a thin obstacle as long as the leaf is on the mesh, on the side it opened to. It `gives`: the mesh is not cut there, but a metre through it costs as much as 15 on the floor. The dead go round its end when that is not much longer, and walk up to it when nothing leads round. Cut out, a leaf across a narrow corridor left the bot, and would leave the dead, with no way at all.
- Nobody cuts a corner through a leaf, and nobody is sent to stand where one is.
- A pair with one leaf open has the other, still shut, as such an obstacle too. The pair's doorway is shut on the mesh only while both leaves are: before, the leaf still shut closed the whole doorway again when its tile was built again.
- One held by an open leaf for 0.6 s pushes it shut from behind, as the house would, if its breed bangs on doors. A leaf across the only way through a corridor so holds nobody. A pair's two leaves go together.

**One that is stuck steps away.** Held for a second, it walks 0.9 m back and to one side, then takes its way again. It does so once in 8 s at most; if it is held again before, it gives up as before.

## Furniture's footprint

The proposal had furniture cut out of the mesh by what stands on the floor. The manor's 434 fixed boxes were measured against their models below 0.3 m. Only the five plants differ in a way that matters: their box was as wide as their leaves. The others are narrower at the floor under a top that would stop a body anyway. So there is no `footprint` in the level format: the plants' boxes are now the size of their pots.

## Not done

- **A stumble** when what is pushed is heavy: nothing loose in the manor is heavy enough to slow one of the dead, but not enough to be walked round.

## Consequences

- `Manor/PushGallery.level.json` and the `manor.smoke.push` test have one of the dead come through a row of chairs, round a crate, and push shut a door that closes its way.
- The factory lifts and throws its crates with the action button (ADR-0073). The manor does not (`liftObjects`): a chair in front of her would take the button from what lies on the table, and the trigger from her weapon.
- She pushes the chairs too, and they are heard when she does.
- A door that opens or shuts has its tile of the mesh built again, one tile a step. That took 3 ms in the middle and 8 ms at most in the manor, on a busy machine with four cores.
- The bot of ADR-0209 is held by leaves less often, and still walks the manor whole. It now stands only where the action button would take what it came for, and not what lies beside it.
