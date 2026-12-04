# ADR-0179: Faces that share a plane

- **Status:** Accepted
- **Date:** 2026-12-04
- **Amends:** ADR-0171 (the level is audited for a fourth thing), ADR-0173 (a firebox's lining), ADR-0172 (a coffer's moulding), ADR-0174 (the court's wall behind the front is not drawn), ADR-0164 (a boathouse's basins), ADR-0170 (a pair's leaves close the gap between them), ADR-0173 (the hall's fire and its light)

## Context

The project's owner, playing the manor: "some textures of the chimney are flickering, same for some exterior walls".

Both are z-fighting. Two faces lie in one plane, look the same way and cover one another; which of them a pixel shows depends on rounding, and the frame's jitter (ADR-0037) changes it from one frame to the next, so the surface shimmers between two materials even with the eye still:

- a fireplace's firebox was lined with soot-black brick drawn out to the chimneypiece's face, through the planes of the inner faces of its marble legs and of the underside of its frieze. Six rooms have one;
- the court's north wall is made of blocks that stand 2 cm behind the house's front (ADR-0174). The front lines every window and the door with limestone reveals that go through that wall, and the blocks showed nothing but the sides of those same openings, in the same planes.

Nothing in the builders says so. Each piece is right by itself, and the fight is between two pieces, written weeks apart. Looking for the others by eye, room by room, would not have found them all, and would not keep them from coming back.

## Decision

### A rule, and a tool that holds it

No two faces that a player can see lie in one plane, look the same way and cover one another.

`audit_faces.py` (in the scripts repository, beside `audit_manor.py`) reads a level as the game shows it: its models where their entities place them, its blocks that are not hidden. Models on bones are left out, as are faces under 20 cm².

- **In one plane** means within 0.1 mm. The depth buffer is 32-bit float with the far plane at zero and the near one at 0.1 m: at any distance a room has, it tells apart surfaces some microns from one another. A rug's border lying half a millimeter over its field does not fight, and is not listed.
- **Cover one another** by more than 100 cm² in all, over the plane two parts share (or two materials of one part).
- **Seen** means that an eye has a clear line to the middle of one of the plane's three largest shared pieces, from before it. Eyes within 14 m are asked, forty at most. They stand in the level's visibility cells, 1.1 m apart, 1.0 and 1.7 m over each floor, where something is drawn under them and nothing within 25 cm beside them. The level's larger faces stand in the way everywhere, and every face within 60 cm of the place looked at: a lamp hides what is inside it.

It lists the planes that are seen and exits with 1 when there is one. `--hidden` lists the others, `--from` says which eye sees each, `--part name` looks at one thing in a few seconds. `audit_faces_meant.txt` names the pairs the audit passes over: two states of one thing in one place, of which the game shows one (a wardrobe shut and open, a window whole and broken).

`build_manor.py --faces` runs it after the level is made. It is not part of every build: the whole house takes some three minutes.

### The cure is in the builder

What is drawn stops where what covers it begins, or stands 2 or 3 mm off it. Nothing in the engine hides a fight (see the alternatives), and the list of pairs passed over is not a cure. It holds one fight that was left in: the library's steps against the gallery they climb to, where both faces are the same oak, in strips a few centimeters wide.

| What flickered | Where | The cure |
|---|---|---|
| A firebox's sides and roof, soot against marble | `kit2/pieces.py`, six rooms | The lining stops at the wall's face. Before it, the mouth's sides and head are the chimneypiece's own stone |
| The sides of the front's windows and door | `make_manor_greybox.py` | The court's north wall is not drawn: the front covers it. Its blocks stay for what walks and what is thrown |
| The portico's pilasters, in the face of the hall bay's plinth | `kit2/exterior.py` | The pilasters stand 4 cm before the plinth |
| A coffer's moulding, gilt or oak against the beam and against the ceiling | `kit2/ceilings.py`, seven rooms | The moulding leaves the beam and meets the ceiling square to them, without a fillet flat on either |
| The top of the walls under a boathouse's stage, stone against the stage's own lining | `kit2/cellars.py` | The walls begin under the lining |
| The top of a trunk's box, leather against the ends of its iron bands | `kit2/upstairs.py`, four models | The iron stops 2 mm under the rim |
| A stand's top, against the top of its cap | `dress_detail.py`, thirteen stands | The cap ends 2 mm under the top |
| A creeper on the conservatory's wall, a cobweb behind the hall's clock | `dress_east.py`, `dress_detail.py` | They hang a centimeter off the wall |
| Shards of a plate on five floors, the rim of a heap of coal | `dress_*.py`, `kit2/downstairs.py` | They lie 3 mm over the floor |

The wear of the rooms behind the court's wall (ADR-0176) is laid where nothing stands before a wall, and counted that wall's blocks. `dress_wear.py` still counts them: the wear stays where it was.

### Found on the way: a pair's leaves

Not a fight, but seen in the same films. A pair's leaves hang 3 mm apart, and the room behind showed between them as a bright hair down the middle of the door: from inside the hall, the portico's lantern between the front door's leaves.

A leaf of a pair now carries a tongue on the edge it meets the other with: across the gap and 4 mm into the other's stile, 8 mm thick, to one side of the leaf's middle. The other leaf is the same model turned half round, so its tongue lies beside this one and not in it. `audit_manor.py` measures the gap between leaves with the tongues taken off, and the unit test of the doors (`BlocksTest.TheManorsDoorsFillTheirDoorways`) asks that a pair's leaves leave nothing between them.

### Found on the way: a firebox whiter than its fire

The hall's firebox read as a white panel, and no flames were seen in it. The manor's fires burn the factory's fire effect, made for a burner in a hall of machines: its own light is 60 cd (ADR-0053), and a level cannot turn it down. Beside the flames in a firebox, whose back is 27 cm away, that light whitens the brick and the bare iron of the fireback more than the flames themselves glow. The hall's placed fire light, the 3.2 cd of ADR-0173, was a twentieth of what the fire gave.

At the owner's word ("tone down the hall firebox"), in the hall first:

- the fire burns `Factory/Effects/hearth.effect.json`: the same flames, brighter (`emissionOverLife` 40 for 6), with a light of 1.5 cd, for the firebox only;
- what the fire gives the room is the hall's fire light, now a spot of 40 cd at the firebox's mouth, turned into the room and nowhere else. The room keeps the fire's pool on its floor, a third less;
- the fireback is black iron.

Then, at the owner's word again ("do the same for the other fireplaces"), in the drawing room, the dining room, the study and the master bedroom: the same effect, the same spot of 40 cd at the mouth in place of each room's placed fire light (3.0, 2.4, 1.0 and 0.9 cd beside the effect's 60), and a black fireback. A fireback is black in the kit now, the library's too, where no fire burns. The plan holds the rule (`manor_plan.hearth_glow`: the spot stands 5 cm before the chimneypiece's face, 45 cm over the floor, and is turned into the room), and the five rooms' dressing asks it for their fire's light. Each room keeps its firelight, somewhat less, as the hall does.

The boiler's fire burns in an open furnace, not a firebox, and keeps the factory's effect. Every candle's flame likewise carries 3 cd of its own beside its placed light; the rooms were approved by eye with it, and it is left.

## Consequences

- The manor as it was held 94 planes that were shared and seen, and 165 hidden. It holds none that is seen; 127 are shared and hidden (undersides on floors, backs against walls, the backs of pictures).
- The house looks as it did, but for: a firebox's mouth shows marble where soot fought it; a coffer's moulding has lost the flat fillet at each of its edges; a trunk's rim and a stand's cap have a lip of 2 mm; a pair of leaves shows wood where it showed the room behind.
- Seventeen models and 47 of the level's 2,604 entities changed, and one effect file is new. The kit builds the same bytes from the same plan, so nothing else did. The sound paths' bake (`Manor.paths`, ADR-0141) is the one of the new shells.
- A new piece that lies in another's plane is found by `build_manor.py --faces`, with the place and the eye that sees it.
- What the audit does not see: a door's leaf anywhere but shut, what a sequence shows later against what it shows now (hence the list of pairs passed over), decals, particles, and anything smaller than 100 cm². A plane is judged by three of its places and by eyes on a grid: one seen only from a place nobody stands at is listed as hidden, and one seen only through a crack between those eyes too.
- The gap between a single leaf and its lining is still open, 3 mm wide. It shows the room behind only to an eye straight before the jamb.
- The factory's level is not audited. The tool reads any level file.

## Alternatives considered

- **A depth bias on one of the two materials.** It hides the fight in the pass that draws it and nowhere else: reflections, shadows and indirect light are traced against the same two triangles (ADR-0028), and a ray that meets both at one distance takes either. It also has to be given material by material, by someone who already knows where the fights are.
- **Looking, room by room.** It found the two the owner saw. The tool found nine more kinds, on ceilings and under a stage among them, and it will find the next.
- **Hiding the reveals of the front instead of the court's wall.** The wall's blocks are grey box stone with no relief at their edges; the reveals are the front's own limestone, cut round each opening.
- **A wider tolerance (1 mm).** It lists every rug and every sheet of paper on a table, which do not flicker, and buries the ones that do.
