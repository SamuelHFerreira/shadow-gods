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
| Piers | East -80, South 40, West 92 | Each has struts into the cliff, rails, bollards, a crane, a rack of aether cells, a mooring mast and a moored airship (the Black Gannet at the South Pier) |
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

## Ships of one's own

**The shipbroker.** Shipbroker Oswin Larke (`npc_galeport_shipbroker`, an LLM-voiced vendor,
`Shop_Galeport_Shipyard`) stands across the shipyard's lane from Shipwright Dorrit Kael (local
`Polar(66, 4950)`, world about `(12879, -18274)`). She builds the ships, he sells them, and they
argue about it. He is silver-tongued and theatrical, and honest about hulls if not about his past.
His shop is the only place ships are sold.

**The six classes.** Every fact about a ship that isn't her item row lives in one catalogue,
`Source/ShadowGods/Public/Items/ShadowGodsVessels.h`: class, kind, length, crew, the broker's
line, her kit mesh and her procedural stand-in. Each ship is also an item (`DT_Items.csv`,
`ItemType` `Vessel`, `EquipSlot` `None`) whose `DisplayName` must read as the catalogue names her.
`ShadowGods.Data.VesselsResolve` fails if they drift, so a rename is the catalogue line plus the CSV
row that test names.

| Item | Class | Length overall | Crew | List price | Who may buy |
|---|---|---|---|---|---|
| `Vessel_Petrel` | Petrel-class Aether Skiff | 9.4 m | 1 (+1 passenger) | 450 | anyone |
| `Vessel_Tern` | Tern-class Courier Cutter | 21 m | 3-4 | 900 | anyone |
| `Vessel_Kittiwake` | Kittiwake-class Passenger Packet | 36 m | 6 (+24 passengers) | 1500 | anyone |
| `Vessel_Cormorant` | Cormorant-class Merchant Lugger | 40 m | 8-10 | 2400 | anyone |
| `Vessel_Skua` | Skua-class Frigate | 48 m | 40-60 | 3800 | `Class_Captain` |
| `Vessel_Albatross` | Albatross-class Heavy Galleon | 58 m | 70-90 | 5500 | `Class_Captain` |
| `Vessel_WrensLantern` | Wren's Lantern, a Tern-class cutter | 21 m | 3-4 | not sold | `Quest_Cap_FirstCommand`'s reward |

The server checks every purchase (`UShadowGodsVendorComponent::GetPurchaseBlocker`):
- the gold;
- the item's `RestrictedToClassIDs` (for every item, not only ships);
- one of each ship.

Captains pay 25% less for a ship. One function (`UShadowGodsVendorComponent::GetPrice`, through
`ShadowGodsVessels::GetPrice`) prices both the shop's list and the purchase. The shop shows each
ship's length, crew and the broker's line about her, and marks the Captains-only ships and those
already owned.

**The flagship** is a player's most valuable ship (`BaseValue`; on a tie the later catalogue
entry, so the Wren's Lantern outranks a bought Tern). Inventories replicate to every client, so
every machine can tell every player's flagship without anything extra on the player state.

**Berths.** Galeport has four player berths (`ShadowGodsGaleport::FPlan::Berths`). Each is a box
64 m long and 32 m wide over the drop beside a pier, big enough for an Albatross at full size, and
3 m or more clear of the cliff's edge:

| # | Berth | Box centre (world, at deck height) |
|---|---|---|
| 1 | Grand Pier, right side (the ticket booth's, opposite the ferry) | (8431, -10429, 9440) |
| 2 | East Pier, left side (toward the Aether Works) | (25116, -9128, 9440) |
| 3 | West Pier, right side (toward the warehouses) | (11795, -25565, 9440) |
| 4 | East Pier, right side: the merchant's place, its near side 6 m off the pier, clear of the crane's jib | (21807, -5920, 9440) |

The piers' cranes and the harbour's own ships are on the sides the first three berths don't use.
Players who own a ship take the berths in `PlayerId` order (`ShadowGodsVessels::AssignBerths`),
so every client fills them the same way. A fifth owner has no berth until one is free. A player's
ship at berth 4 hides the merchant that moors there.

`UShadowGodsBerthComponent` draws the berths. It is client-side art: the art layer adds it, so
nothing spawns on a dedicated server or without the art plugin. Twice a second it reads the
flagships and swaps in any ship that changed:
- the class's kit mesh, `/ShadowGodsArt/Meshes/Airships/SM_Airship_<Class>` (a named ship's own
  livery: `SM_Airship_Tern_WrensLantern`), bow along +X, the deck edge amidships at the origin,
  as `AddAirship` builds. It is drawn by `UShadowGodsAirshipComponent` with its screws idling;
- or, until that mesh exists, the procedural stand-in. It is the harbour design her class maps to,
  scaled whole to her length: the Petrel and the Tern are the courier (the Petrel in honey oak, the
  Wren's Lantern with crimson bands), the Kittiwake the ferry, the Cormorant the East Pier's
  merchant, the Skua the navy patrol (the Black Gannet is a pirate refit of one) and the Albatross
  the West Pier's twin-envelope hauler with copper tapes.

`PlaceInBerth` puts a ship alongside with her widest part at the berth's near side. A short ship
noses up to the pier's mooring mast; a longer one runs out past the pier's end with her stern at
the berth's start. A ship is shrunk only if she would overflow the berth. The patrol frigate now
circles 33 m above the summit (it was 23 m), so it clears the tallest ship at a berth.

## Moorings and voyages

A ship sails between **moorings** (`UShadowGodsVoyageSubsystem::GetMoorings`):

| Mooring | Landing (point of interest) | Keeper | Where (world) |
|---|---|---|---|
| Galeport's Grand Pier | `POI_GaleportFerry` | Ferrymistress Wren (`npc_ferry_galeport`) | the Grand Pier's end |
| Millhaven's mooring mast | `POI_FerryVale` | Ferrymaster Hob (`npc_ferry_vale`) | mast (9300, -2900), landing (8411, -2895) |
| the Duskwatch mast | `POI_DuskwatchMast` | Dockhand Tamsin Rook (`npc_dockhand_duskwatch`) | mast (18000, -3000), landing (17387, -2356) |
| the Ashgrave mast | `POI_AshgraveMast` | Dockhand Ezra Fell (`npc_dockhand_ashgrave`) | mast (-15600, -3000), landing (-16137, -2291) |

The two new masts are copies of the ferry's mast, without a ferry: an iron lattice tower 26 m
tall, a stair up the front, a booth and the dockhand at its foot (`ShadowGodsSliceLayout::FMooringMast`).
The Duskwatch mast stands on the level ground west of the tower's platform, its front toward the
ramp's foot, 22 m from the cultists (out of their reach). The Ashgrave mast stands south-west of
the Sunken Field, past its graves, its front toward the barrow's door. Both are off the routes
between the Vale's places, and copses keep clear of every mast. `GetRouteToLocation` still takes
any leg that would pass within 3.2 m of a mast round it by two waypoints.

- **The ferry is unchanged for anyone without a ship.** Talking to Hob or Wren takes the ferry,
  as before.
- **A ship owner** who talks to any keeper gets the **voyage menu** (`EShadowGodsMenu::Voyage`, number keys):
  - `[1] Take the ferry to ...`, where a ferry runs from here;
  - then `Sail the <flagship> to <mooring>` for every other mooring they have charted.
- **A dockhand** tells a player with no ship that the mast is for hulls of their own.
- **Charting:** talking to a keeper, arriving at a mooring, or walking within 15 m of its landing
  charts it (`AShadowGodsPlayerState::DiscoveredMoorings`, replicated).
- **The server checks every request** (`UShadowGodsVoyageSubsystem::RequestVoyage`): the line must
  be one `GetOptions` offers that player at that keeper (the same function draws the menu), so it
  needs the ship and the chart, and the player must stand within 7 m of the keeper.
- **The trip** is the ferry's: the screen fades, and the player steps off at the landing facing
  inland (`Travel`).

## Routes for agents without a navmesh

`GetRouteToLocation` sends routes that touch Galeport to `ShadowGodsGaleport::GetRoute`:
- Each end joins the street graph at its nearest street.
- The shortest path along the streets (Dijkstra) connects them.
- String-pulling then goes straight to the furthest waypoint that `IsClearLine` certifies clear
  of buildings, landmarks, the tavern yard's wall, the rim and the crag stair.

Between the Vale and Galeport, a route runs to this side's ferry landing and continues from
the other landing. The autoplay bot takes the ferry itself: `SetTravelGoal` swaps a goal
across the ferry for this side's ferry master (or his landing, when he is out of relevancy
range). A bot that owns a ship (a Captain with the Wren's Lantern) gets the voyage menu there and
picks the ferry, like a player pressing `[1]`; it never buys ships.

## Art

`ShadowGodsSliceArtGaleport.cpp` builds:
- the cliff skin: a sculpted mesh over the terrain, fluted, buttressed and banded into strata,
  strongest where the face is sheer;
- the crag's spires, scree and pines;
- the streets, rim, decks, landmarks and houses;
- the airships: moored, three circling (a patrol round the summit, a courier round the cliffs
  and a trader over the Vale), and the ferry at the mast. The harbour's ship designs
  (`GetShipDesign`) are shared with the players' ships' stand-ins;
- the pier furniture: cranes with a cargo net at their hook, aether cell racks, the mooring masts
  at the piers' ends, and the city's lamps;
- the players' ships at their berths (`UShadowGodsBerthComponent`);
- the mooring masts in the Vale (`BuildMooringMast`).

**Kit ships and props.** With the art plugin mounted, every ship is the kit's (SGDE's Nanite
`SM_Airship_*`, `Game/Tools/shadow-god-design-engine`); the procedural designs remain the fallback:

| Ship | Kit mesh | Where |
|---|---|---|
| Ferry | `Kittiwake` | Grand Pier, left side; gangway from the pier to her brow |
| Ferry at the Vale mast | `Kittiwake` | Nose bridled to the boom's end, lying out from it side-on to Millhaven |
| Merchant | `Cormorant` | East Pier, right side, exactly where berth 4 lies |
| Hauler | `Albatross` | West Pier, left side |
| Black Gannet | `Skua_Pirate` | South Pier, right side, stern 10 m along (her stern screws clear the slipway) |
| Patrol, courier, trader | `Skua`, `Tern`, `Cormorant_TraderCrimson` | Circling, as before |
| The hull on the slip | `Tern_Frame` | On her own keel blocks and shores (the procedural trestles go) |

A moored kit ship lies as a player's ship would in a berth on her side of the pier
(`PlaceInBerth`): stern 3 m past the cliff's edge, side 70 cm off the pier, deck 60 cm below it.
The kit ships are longer than the procedural ones, so most run out past the pier's end. Bow and
stern lines run from the pier's bollards to her rail, and a three-line bridle from the pier's
mooring mast's cone to her envelope's nose (each of the Albatross's two).

`UShadowGodsAirshipComponent` draws a kit ship: the hull with no collision, and a rotor mesh on
each `prop_*` socket (`SM_Airship_<Class>_Screw<N>`; SGDE numbers a class's screw sizes smallest
first). Rotors turn about their shafts, leading edge first, at 0.35 rev/s moored and 2 rev/s under
way; port rotors are mirrored, so each pair turns opposite ways. They cast no shadow and stop
turning beyond 200 m (where a screw is a few pixels across) or while the ship is hidden.

The harbour props (`SM_Harbour_*`) replace the procedural ones, with no collision (the blockout's
decks keep theirs, so walkable space is unchanged): the pier masts (14 m, cone turned towards the
moored ship), the cranes (jib swung in along the pier, a cargo net on the deck at the hook), a cell
rack at each pier's root in place of a clutter pile, and every Galeport lamp (one component each:
the kit's material is not flagged for instanced meshes).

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
  Captain's first command, which hands over the Wren's Lantern.
- `ShadowGods.Items.ShipPurchaseRules`: gold, one of each ship, the Captains-only classes, and the
  Captain's price (the same for the list and the purchase, and for ships only).
- `ShadowGods.Items.FlagshipAndBerthAssignment`: the most valuable ship flies the flag; berths go
  out in `PlayerId` order, whatever order the players are listed in.
- `ShadowGods.World.BerthsClearThePiers`: each berth is clear of every deck, of the other berths
  and of the moored ships (but the one it replaces), procedural and kit. Every class's stand-in,
  at her full length, and (with the art plugin mounted) her kit mesh fit each berth unshrunk, hang
  over the drop and stay under the patrol. Each moored kit ship keeps off her pier's rail, clear of
  the others, over the drop and under the patrol.
- `ShadowGods.World.KitAirshipsHaveTheirScrews` (with the art plugin mounted): every kit ship has
  her class's screws, each with its rotor mesh, in mirrored port and starboard pairs turning
  opposite ways.
- `ShadowGods.World.VoyagesNeedAShipAChartAndTheKeeper`: the ferry is unchanged without a ship.
  Dockhands send ship-less players away. The menu's lines are as described above. The server
  refuses a voyage without a ship, to an uncharted mooring or from out of the keeper's reach.
  Walking up to a mooring charts it.
- `ShadowGods.World.FallbackRoutesRoundTheMasts`: routes between the Vale's places and its
  moorings keep clear of the masts, and replanning walks arrive.
- `ShadowGods.Data.VesselsResolve`: the catalogue, the item rows, the shipyard's stock and the
  first command's reward agree.
