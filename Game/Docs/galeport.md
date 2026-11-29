# Galeport and the Greyspire

Galeport is the sky-harbour on the summit of the Greyspire, a limestone mountain in Emberfall
Vale's north-west corner (centre at world `(17500, -16500)`). Its plateau is level at 95 m
above the Vale floor and about 140 m across, with cliffs falling to scree and pines below. The
crag (the spire the mountain is named for) rises 65 m behind the city. A ferry links Galeport
to a mooring mast outside Millhaven's north gate. Lore and quests:
`GDD/continents/continent-01-valcrest.md`, "Galeport and the Greyspire".

Like the rest of the slice, Galeport is built at runtime. Everything comes from one
deterministic plan (`ShadowGodsGaleport::GetPlan()`, `Source/ShadowGods/Public/World/ShadowGodsGaleportLayout.h`)
that the blockout, the art and the tests all read.

## The plan

Galeport's local frame has X pointing toward the Vale (south-east), Y to its right and Z above
the plateau. `Polar(Angle, Radius)` measures angles in degrees from the front, positive to the
right.

| Part | Where (local) | Notes |
|---|---|---|
| The square | radius 17 m round the centre | The Wind Monument (a column, brass armillary and airship vane), flagstones and compass rose, market stalls, trees in planters, bunting across the avenues |
| Six avenues | 0, ±60, ±120, 180 degrees, square to ring | Paved, with lamps |
| Six civic buildings | between the avenues, facing the square | Wind Hall (mayor, -150), Sailors' Guild (150), Gilded Gull tavern (30), Customs House (-30), Chandlery (-90), cartographer's observatory (90) |
| The ring street | radius 41 m | Lamps; spurs run from it out to the harbour quarter |
| Ferry landing and Grand Pier | 0 | Cargo, windsock and harbour office; the pier has a gate arch, a shelter and a ticket booth, with the ferry moored at its end |
| Piers | East -80, South 40, West 92 | Each has struts into the cliff, rails, bollards, a crane, a mooring mast and a moored airship (the Black Gannet at the South Pier) |
| Lighthouse | -40, on a bastion | Its beacon (lens, light and sweeping beams) lights when `Event_GaleportBeaconLit` is set |
| Aether Works and vat yard | -98, -120 | The refinery hall, brick stacks, copper stills and a glowing tank |
| Shipyard and slipway | 60 | A half-built hull on its cradle under a gantry |
| Warehouses | 120 | Two sheds round the smugglers' yard |
| Tavern yard | 21 | Walled, with a gate toward the city; Iron Mags waits here |
| Wind Shrine | 180 | A rotunda under the crag; the respawn point `POI_GaleportShrine` |
| Crag stair and ledge | 148-164 | 4.5 m up; the moss quest's `POI_GaleportCrag` |
| Overlooks | North -150, East -60 | Stone balconies with a telescope |
| Houses | everywhere else in the harbour quarter | Placed by the planner facing the nearest street: harbour houses of pale stone and whitewash under copper roofs, with round windows |

The rim's balustrade stands 3.5 m inside the cliff edge and has a gap wherever a deck leaves
it. Its collision wall rises out of reach and, behind the shrine, as high as the crag.

## Getting there: the ferry

`EShadowGodsNpcRole::Ferry` NPCs (Ferrymaster Hob at the mast, Ferrymistress Wren at the Grand
Pier's end) talk like any NPC (`Quest_GaleportPassage` targets Hob). They then fade the screen
and move the player to the other landing (`FerryDestinationID`: `POI_GaleportFerry` /
`POI_FerryVale`), facing `FerryArrivalYaw`.

## Routes for agents without a navmesh

`GetRouteToLocation` sends routes that touch Galeport to `ShadowGodsGaleport::GetRoute`:
- Each end joins the street graph at its nearest street.
- The shortest path along the streets (Dijkstra) connects them.
- String-pulling then goes straight to the furthest waypoint that `IsClearLine` certifies clear
  of buildings, landmarks, the tavern yard's wall, the rim and the crag stair.

Between the Vale and Galeport, a route runs to this side's ferry landing and continues from
the other landing. The autoplay bot takes the ferry itself: `SetTravelGoal` swaps a goal
across the ferry for this side's ferry master (or his landing, when he is out of relevancy
range).

## Art

`ShadowGodsSliceArtGaleport.cpp` builds:
- the cliff skin: a sculpted mesh over the terrain, fluted, buttressed and banded into strata,
  strongest where the face is sheer;
- the crag's spires, scree and pines;
- the streets, rim, decks, landmarks and houses;
- the airships: moored, three circling (a patrol round the summit, a courier round the cliffs
  and a trader over the Vale), and the ferry at the mast.

The palette (pale limestone and whitewash, verdigris copper, brass, canvas and aether teal) is
original. The reference boards in `.sources/images/Ships` set only the mood. Review it with
`SG_ARGS=-SGArtReview=galeport` (see `playing-and-testing.md`).

## Testing

- `ShadowGods.World.GaleportRoutesClearTheCity`:
  - every leg of every route between Galeport's places sweeps clear;
  - replanning walks arrive;
  - Vale-to-summit routes pass both landings.
- `ShadowGods.World.SliceBuildsWithEveryEncounter`: every Galeport NPC is placed clear of
  walls, and every encounter has the enemies its quest counts.
- `ShadowGods.Progression.SailorRisesToCaptain`: the Sailor's chain, the promotion and the
  Captain's first command.
