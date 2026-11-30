# Thistlewind: spots and points of interest (contract for the site builder)

What `FShadowGodsSite_Thistlewind` must place so that this folder's `Roster.csv`, `Encounters.csv`
and `Quests.csv` work. Sources: `GDD/continents/continent-04-thistlewind.md` ("Plan and street
structure", "Districts and landmarks", "Where the ruler sits", "Other places worth visiting",
"People of Hush", "Quests") and `GDD/data-dictionary.md`, "Thistlewind Isles".

**Conventions** (as `ShadowGodsSite_Proving.cpp` does):
- A **point of interest** is a `Plan.Places` point: a quest waypoint (`ObjectiveLocationID`), a
  respawn point or a landing. A **spot** is a `Plan.Spots` transform that a roster or encounter row
  stands on (`IShadowGodsContinentSite::FindSpot`). Capital spots are `Spot_Hush_*`; spots outside
  the rings (the Shoal, the Drowned Choir, the Glass Sands, Tern Isle) are `Spot_Thistlewind_*`,
  as the points of interest are `POI_Hush*` and `POI_Thistlewind*`.
- An NPC stands on its spot facing the spot's forward direction, which points to where players walk
  up from. Put the spot within about 5 m of the point of interest its quests name, at the same
  height: quest locations are 3D (600 cm across the ground, `|dz| < 400 cm`), and the Hushway's deck
  is 6 m above the lagoon, the rings 1.5 m, the Terraces up to 60 m and the Gate-spire's crown about
  100 m.
- An encounter's enemies stand at their `Offset` in the spot's space (+X is the spot's forward, the
  side the player comes from) within 4.5 m of the spot: keep a flat, clear circle of 6 m round it.
  Enemies aggro at 11 m: keep every encounter spot at least 15 m from any NPC spot and off the
  routes the main thread walks, except where a world event gates the encounter (below).
- Two rows on one spot (the `Hush_Wayfinder` / `Hush_WayfinderInked`, `Hush_Duelist` /
  `Hush_DuelistUnmasked` variants) never show together: their world events are opposite.
- Positions below are the GDD's: the Veinreef is the centre of Hush, radii are from it, bearings are
  compass bearings (the Eyegate and Stormward Quay are due west). The playable map compresses the
  Eye's 12 km to about 3 km, so the Eye's rim (the Glass Sands, the seamarks) lies about 1.5 km out.
- `Tools/validate_data.py` checks that every `SpotID` the rows use is built (a `TEXT("Spot_...")` in
  `Source/`) or listed here, which makes it pending. Add a spot here before a row uses it.

## Points of interest

| POI | District (radius, bearing, height) | Landmark | Used by |
|---|---|---|---|
| `POI_HushStormwardQuay` | Outer Ring, western arc (r 470 m, W; +1.5 m) | Stormward Quay, 160 x 14 m: four coral mooring pillars 22 m tall, canoe slips below, Juniper Bailer's stilted sail-loft (18 x 10 m) | **Landing and mooring** (keeper `npc_thistlewind_quaymistress`); `Quest_TW_Eyegate`, the Wayfinder's Knot |
| `POI_HushEchoWell` | Inner Ring at the Hushway's landing (r 330 m, W; +1.5 m) | The Echo Well: a coral ring 2.5 m across, rim 0.9 m high | **Rest point and respawn** (`npc_thistlewind_shrine`; `DT_Continents.DefaultRespawnID`); `Quest_TW_EchoThiefWell` |
| `POI_HushHushway` | Mid-span on the Hushway (r about 180 m, W; deck +6 m) | Glass deck 300 x 8 m on coral piers every 30 m, rails 1.1 m, lantern-spires every 15 m | Ithane's duel (`Quest_TW_SilentDuel`, `Quest_TW_SilentDuelFight`) |
| `POI_HushChoirSpire` | The Veinreef, the Seat Hall at reef level (r 0) | Glass-floored dome 24 m across, 14 m high; the Listening Seat over the brightest seam; Aumery's antechamber off its east side | Queen Oselle (`Quest_TW_ListeningSeat`, `Quest_TW_NinthVoice`); Aumery (`Quest_TW_EchoThiefConfront`) |
| `POI_HushAumeryCabinet` | The antechamber's garden, the Choir-Spire's east side (r 30 m, E) | A glass cabinet of some three hundred vials | `Quest_TW_EchoThiefCabinet` |
| `POI_HushVeinreef` | The open reef round the Choir-Spire (r 35 m, N side) | The reef platform glowing silver-blue | `Quest_Vwd_Veinreef` |
| `POI_HushNightChoir` | Under the Choir-Spire, below the waterline (r 0; about -8 m) | The Night Choir's halls: sleeping mats on a glass floor over the vein; reached by the stair behind the Seat | Myrr (`Quest_TW_NightChoir`, `Quest_TW_TeaReported`); the mat; the dream (`Quest_TW_NightChoirDream`) |
| `POI_HushGlassworks` | Middle Ring, southern arc (r 400 m, S; +1.5 m) | The Glassworks, a long hall 40 x 14 m with kilns and cooling racks | Neriss (`Quest_TW_GlassGardens`) |
| `POI_HushLowtide` | The Lowtide Quarter, the NE shore between the Outer Ring and the slope (about r 520 m, NE) | 200 x 120 m of stilt-houses and boardwalks: the Accord House (20 x 12 m), Fenna's market raft, Birdie's stilt-porch | Keelmouse, Corran, Fenna, Birdie |
| `POI_HushTeahouse` | The Lowtide Quarter, its landward edge | Quince's tea-house | Quince (`Quest_TW_TeaOfForgetting`, `Quest_TW_TeaGiven`); Aumery after `Event_TW_AumeryExposed` |
| `POI_HushTerraces` | The third terrace, the caldera's inner slope (r about 575 m, N; about +30 m) | Prince Tamsael's lantern garden among coral pod-houses | Tamsael (`Quest_TW_EchoThief`, `Quest_TW_ChorusWhole`) |
| `POI_HushWardensRing` | The caldera rim at the Gate-spire's foot (r about 700 m, W; +55 m) | The Wardens' Ring, ring barracks 60 m across with a practice floor | Vessa (`Quest_TW_ChorusReleased`, `Quest_TW_SilentDuelBow`, `Quest_Vwd_Oath`, `Quest_Vwd_Sworn`) |
| `POI_HushGateSpire` | The Gate-spire's crown above the Wardens' Ring (W; about +100 m) | A fulgurite crown with twelve copper-tipped rods and the parting prism | `Quest_Vwd_Wheel`; `Encounter_TW_GateHold` |
| `POI_ThistlewindSleepersShoal` | The Shoal's beach, east of the rings (r about 600 m, E) | Turquoise shallows where the sleepwalkers walk into the sea | `Quest_TW_Sleepwalkers`; Lark |
| `POI_ThistlewindShoalInfirmary` | The Shoal's edge (r about 620 m, E) | Ysvar's stilt-hall, 30 x 12 m, rows of hammocks | Ysvar (`Quest_TW_SleepwalkingChild`, `Quest_TW_NightChoirWake`) |
| `POI_ThistlewindDrownedChoir` | Offshore at the Shoal's deepest point (r about 900 m, E) | The Drowned Choir's upper galleries, knee-deep at low water; the drowned Seat in the apse | `Quest_TW_DrownedChoir`; the drowned Seat |
| `POI_ThistlewindDreamside` | A sealed arena reached only through the drowned Seat (anywhere in the site's bounds, not reachable on foot) | The dome turned over: a ribbed bowl 50 m across, the lagoon's surface glowing above like a sky | `Quest_TW_ChainedNightmare` (boss arena); the Seat's mirror |
| `POI_ThistlewindGlassSands` | Dune islets on the Eye's southern rim (about 1.4 km, S) | The third row of lightning-rods, the one with the copper ribbon | `Quest_TW_GlassGardensHarvest`; `Encounter_TW_GlassSands` |
| `POI_ThistlewindSeamarkReef` | The Eye's western flats (about 1 km, W) | The reef drop | `Quest_TW_SeamarkReef` |
| `POI_ThistlewindSeamarkSpire` | The Wheel's lee (about 1.3 km, NW) | The Needle, a sea-stack | `Quest_TW_SeamarkSpire` |
| `POI_ThistlewindSeamarkUnderwheel` | The caldera's eastern foot (about 1.2 km, E) | The mouth of the Underwheel's sea-caves | `Quest_TW_SeamarkUnderwheel` |
| `POI_ThistlewindSpiritPosts` | Tern Isle: Lowbough, past the Underwheel's 600 m of cave | Lowbough's spirit grove: a clearing of six carved posts with rain-bowls | The Keepers' riddle (the waypoint is the grove, never a post) |
| `POI_ThistlewindThornwood` | Tern Isle: the Thornwood, beyond Lowbough | The Thorn-Mother's thistle hollow | `Quest_TW_ThornMother` |
| `POI_ThistlewindWhiteThistle` | Tern Isle: the Thornwood | A white thistle-bloom among the purple ones | `Quest_TW_WhiteThistle` |
| `POI_ThistlewindVeinThiefCamp` | Tern Isle: the western reef-cliff | The vein-thieves' dig on a cliff ledge (the harpoons pull toward the edge) | `Quest_TW_LowboughRescue` |

`POI_GaleportLanes` (the long-lane berth at Galeport's Grand Pier) is the quaymistress's
`FerryDestinationID`; it belongs to Galeport's site (P0-E).

## NPC spots (`Roster.csv`)

| SpotID | Who (row) | POI | Where exactly |
|---|---|---|---|
| `Spot_Hush_Quaymistress` | Quaymistress Juniper Bailer (`Hush_Quaymistress`, Ferry: passage to Galeport) | `POI_HushStormwardQuay` | At the door of her sail-loft at the quay's landward side, facing the pillars |
| `Spot_Hush_Wayfinder` | Kib Outrigger (`Hush_Wayfinder`; `Hush_WayfinderInked` once `Event_TW_WayfinderCharm` is set) | `POI_HushStormwardQuay` | At the foot of the first mooring pillar, where ships tie up, 10 m from Juniper |
| `Spot_Hush_Queen` | Queen Oselle | `POI_HushChoirSpire` | The Listening Seat in the middle of the Seat Hall; petitioners stand on the coral ring 6 m in front of her, two steps lower: put the spot's forward toward the hall's door |
| `Spot_Hush_Chancellor` | Chancellor Aumery (hidden once `Event_TW_AumeryExposed` is set) | `POI_HushChoirSpire` | In the antechamber off the Seat Hall's eastern side |
| `Spot_Hush_PrinceSeat` | Prince Tamsael as Voice-in-Waiting (only once `Event_TW_ChorusWhole` is set) | `POI_HushChoirSpire` | Beside the Listening Seat, 3 m to the Queen's left |
| `Spot_Hush_Precentor` | Precentor Myrr | `POI_HushNightChoir` | At the foot of the stair from the Seat Hall, at the head of the rows of mats |
| `Spot_Hush_ChoirMat` | A Night Choir mat (Fixture) | `POI_HushNightChoir` | One mat among the rows, 6-8 m from Myrr |
| `Spot_Hush_EchoWell` | The Echo Well (Shrine; respawn `POI_HushEchoWell`) | `POI_HushEchoWell` | The well at the Hushway's landing on the Inner Ring; the respawn point a few metres from it, off the bridge |
| `Spot_Hush_Duelist` | Ithane the Silent (`Hush_Duelist` until `Event_TW_DuelAccepted`; `Hush_DuelistUnmasked` once `Event_TW_IthaneYielded` is set); also her foe (`Encounters.csv`, 3 m along the span) between the two | `POI_HushHushway` | Mid-span on the Hushway, on the deck's centre line, forward toward the Inner Ring (players come from the quay) |
| `Spot_Hush_Glasswright` | Glasswright Neriss (Vendor, `Shop_Hush_Glassworks`) | `POI_HushGlassworks` | At the Glassworks' cooling racks by the door |
| `Spot_Hush_WayfinderGeneral` | Wayfinder-General Tolly Keelmouse | `POI_HushLowtide` | Inside the Accord House, at the council table |
| `Spot_Hush_MootSpeaker` | Moot-speaker Corran (hidden once `Event_TW_ChorusWhole` is set: he leaves for Squall Point) | `POI_HushLowtide` | On the Accord House's porch, where he lodges by Accord hospitality |
| `Spot_Hush_LowtideTrader` | Fenna Underleaf (Vendor, `Shop_Hush_Lowtide`) | `POI_HushLowtide` | On her market raft, moored at the Quarter's boardwalk |
| `Spot_Hush_Grandmother` | Grandmother Birdie Squall | `POI_HushLowtide` | On her stilt-porch over the boardwalk |
| `Spot_Hush_TeaMistress` | Quince Paddlewright (Vendor, `Shop_Hush_Teahouse`) | `POI_HushTeahouse` | Behind the tea-house's counter |
| `Spot_Hush_ChancellorTeahouse` | Aumery, dismissed (only once `Event_TW_AumeryExposed` is set) | `POI_HushTeahouse` | At a corner table of the tea-house, 4 m from Quince |
| `Spot_Hush_Prince` | Prince Tamsael (hidden once `Event_TW_ChorusWhole` is set) | `POI_HushTerraces` | In his lantern garden on the third terrace |
| `Spot_Hush_WardenCaptain` | Warden-Captain Vessa | `POI_HushWardensRing` | On the Wardens' Ring's practice floor, facing the stair up from the lagoon |
| `Spot_Thistlewind_Lark` | Lark Underleaf (authored lines only; the Escort target once P1-F lands) | `POI_ThistlewindSleepersShoal` | On the Shoal's beach at the waterline, 20 m from the infirmary |
| `Spot_Thistlewind_DreamHealer` | Dream-healer Ysvar | `POI_ThistlewindShoalInfirmary` | Inside the infirmary, among the hammocks |
| `Spot_Thistlewind_DrownedSeat` | The drowned Listening Seat (Ferry move to `POI_ThistlewindDreamside`) | `POI_ThistlewindDrownedChoir` | In the apse, on the dry top of the drowned Seat, past the galleries' encounter (at least 15 m beyond it) |
| `Spot_Thistlewind_DrownedSeatMirror` | The Seat's mirror on the dream-side (Ferry move back to `POI_ThistlewindDrownedChoir`) | `POI_ThistlewindDreamside` | At the bowl's rim, opposite the boss's spot; the dream-side's arrival point is `POI_ThistlewindDreamside` itself, 5 m in front of it |
| `Spot_Thistlewind_SpiritPostWatcher` | Spirit-post of the Eye (first to pour for) | `POI_ThistlewindSpiritPosts` | The six posts stand round the grove's clearing about 3 m apart, in this order: Eye, Mouth, Ear, Hand, Closed Eye, Fish, so the three that matter never stand side by side |
| `Spot_Thistlewind_SpiritPostMouth` | Spirit-post of the Mouth (decoy) | `POI_ThistlewindSpiritPosts` | Second in the circle |
| `Spot_Thistlewind_SpiritPostListener` | Spirit-post of the Ear (second to pour for) | `POI_ThistlewindSpiritPosts` | Third in the circle |
| `Spot_Thistlewind_SpiritPostHand` | Spirit-post of the Hand (decoy) | `POI_ThistlewindSpiritPosts` | Fourth in the circle |
| `Spot_Thistlewind_SpiritPostSleeper` | Spirit-post of the Closed Eye (last to pour for) | `POI_ThistlewindSpiritPosts` | Fifth in the circle |
| `Spot_Thistlewind_SpiritPostFish` | Spirit-post of the Fish (decoy) | `POI_ThistlewindSpiritPosts` | Sixth in the circle |

## Encounter spots (`Encounters.csv`)

| SpotID | Encounter (enemies) | POI | Where exactly |
|---|---|---|---|
| `Spot_Thistlewind_DrownedChoir` | `Encounter_TW_DrownedChoir`: 3 `Enemy_Dreamwalker`, 2 `Enemy_Dreamwrack` (counted: 5) | `POI_ThistlewindDrownedChoir` | In the knee-deep upper galleries, on the way to the apse |
| `Spot_Thistlewind_Dreamside` | `Enemy_ChainedNightmare` (the boss, `Quest_TW_ChainedNightmare`) | `POI_ThistlewindDreamside` | The centre of the bowl, 20 m or more from the mirror |
| `Spot_Hush_Duelist` | `Enemy_WardenDuelist` (Ithane, `Quest_TW_SilentDuelFight`; yields), offset 3 m along the span, only between `Event_TW_DuelAccepted` and `Event_TW_IthaneYielded` | `POI_HushHushway` | As her NPC spot above. Outside that window nothing hostile stands on the Hushway, the main thread's only road to the Choir-Spire |
| `Spot_Hush_NightChoirDream` | `Encounter_TW_NightChoir`: 3 `Enemy_Dreamwrack` (counted: 3), only once `Event_TW_ChoirDreamEntered` is set | `POI_HushNightChoir` | Among the rows of mats at the far end of the halls, 15 m from Myrr and the mat |
| `Spot_Hush_GateSpire` | `Encounter_TW_GateHold`: 2 `Enemy_StormSkate`, 2 `Enemy_Dreamwalker` (counted: 4) | `POI_HushGateSpire` | On the crown's platform, among the rods; at least 15 m above the Wardens' Ring (only the Veinwarden chain climbs here) |
| `Spot_Thistlewind_GlassSands` | `Encounter_TW_GlassSands`: 3 `Enemy_StormSkate` (ambient, not counted) | `POI_ThistlewindGlassSands` | Over the rows of rods, 20-30 m from the third row's copper ribbon so the harvest point is reachable |
| `Spot_Thistlewind_ThornMother` | `Enemy_ThornMother` (the bounty, `Quest_TW_ThornMother`) | `POI_ThistlewindThornwood` | In her thistle hollow, with room to roll (30 m of clear ground) |
| `Spot_Thistlewind_VeinThiefCamp` | `Encounter_TW_VeinThieves`: 4 `Enemy_VeinThief` (counted: 4) | `POI_ThistlewindVeinThiefCamp` | On the cliff ledge by the dig, the drop on one side (their harpoons pull) |

## Also needed on the site (not data in this folder)

- **The mooring**: `POI_HushStormwardQuay` registered as a mooring kept by
  `npc_thistlewind_quaymistress` (P0-E's voyages and lanes; `DT_Lanes`' Thistle Gales and Long Gale).
- **Looks** (`ShadowGodsLooks_Thistlewind.cpp`): every `ArtLook` in `Roster.csv`, `Npc_Hush_<Role>`,
  plus `Npc_Hush_WayfinderInked` (Kib with his tattoo finished); elves tall and thin, halflings
  through `Look.Scale`. Fixtures and the shrine have none.
- **Enemy classes**: `ShadowGodsEnemy_Dreamwalker`, `_Dreamwrack`, `_StormSkate`, `_VeinThief`,
  `_ThornMother`, `_WardenDuelist` (yields at the defeat threshold: `needs: Yield`) and
  `_ChainedNightmare`, from `bestiary.md`, "Thistlewind's foes".
- **The drowned Seat** is a `Ferry` row today (the ferry's fade and move, as the GDD says); switch
  both rows to `Transfer` once P0-E adds that role ("a fade and a teleport with no charting").
- **Transfers** (P0-E): canoes from the Lowtide slips through the Underwheel to Lowbough, if the
  600 m cave is not walked.
