# Tidemarch: spots and points of interest (contract for the site builder)

What `FShadowGodsSite_Tidemarch` must place so that this folder's `Roster.csv`, `Encounters.csv` and
`Quests.csv` work. Sources: `GDD/continents/continent-06-tidemarch.md` ("Plan and street structure",
"Districts and landmarks", "Other places worth visiting", "People of Moonhythe") and
`GDD/data-dictionary.md`, "Tidemarch".

**Conventions** (as `ShadowGodsSite_Proving.cpp` does):
- A **point of interest** is a `Plan.Places` point: a quest waypoint (`ObjectiveLocationID`), a
  respawn point or a landing. A **spot** is a `Plan.Spots` transform that a roster or encounter row
  stands on (`IShadowGodsContinentSite::FindSpot`).
- An NPC stands on its spot facing the spot's forward direction, which points to where players walk
  up from. Put the spot within about 5 m of the point of interest its quests name and at its height:
  quest locations are 3D (`|dz| < 400 cm`), and the dyke's crest stands 18 m above the bowl floor.
- An encounter's enemies stand at their `Offset` in the spot's space (+X is the spot's forward, the
  side the player comes from) within 4 m of the spot: keep a flat, clear circle of 6 m round it.
- `Tools/validate_data.py` checks that every `SpotID` the rows use is built (a `TEXT("Spot_...")` in
  `Source/`) or listed here, which makes it pending. Add a spot here before a row uses it.
- Heights are the GDD's: mean sea level 0 m, the Ring-Dyke's crest +15 m, the bowl floor -3 m, the
  High Walks 3 m above the floor. Moonhythe stays without moon-tides in v1 (cut plan, section 6).

## Points of interest

| POI | District (height) | Landmark | Used by |
|---|---|---|---|
| `POI_MoonhytheMooringMills` | The Ring-Dyke's crest, east (+15 m) | The East Mill, a sail-less brick windmill with an iron mooring arm at 20 m; the notary's booth at its foot | **Landing and mooring** (keeper `npc_tidemarch_lockmaster`); arrival; protecting Prudence |
| `POI_MoonhytheNoticeDyke` | The dyke's inner face, by the East Mill | The notice-board at the dyke stair | `Quest_TM_TornPageDyke` |
| `POI_MoonhytheTideHall` | Built into the dyke's seaward (west) face, between the sea-locks | The throne room before the Low Window, a pane 8 x 6 m with its sill at sea level | The Queen: the letter, the Clause |
| `POI_MoonhytheTreasury` | The Tide Hall's north wing | The Lord Treasurer's rooms | `Quest_TM_DebtSold` |
| `POI_MoonhytheSeaLocks` | The dyke's west arc, between the two sea-locks | The lockmaster's house and the navy's guardhouse, between chambers 60 x 14 m | The Lockmaster's and the Admiral's quests |
| `POI_MoonhytheLowBow` | The inner basin's northern half | The deck of the *Low Bow*, a 46 m frigate | `Quest_TM_WagerDuel` |
| `POI_MoonhytheTitheDocks` | The inner basin's southern half (~110 m of quay) | The Quiet Fleet; the *Full Measure*'s bow and gangway | The shipwright; the Drawn Lot |
| `POI_MoonhytheTallyhouse` | The Tallyhouse island at the bowl's centre (45 m radius) | Under the crossing, the Great Ledger's lectern | The Archnotary |
| `POI_MoonhytheSettlingBench` | The Tallyhouse porch | The Settling Bench | **Rest point and respawn** (`npc_tidemarch_shrine`; `DT_Continents.DefaultRespawnID`); `Quest_TM_ShrikeClosed` |
| `POI_MoonhytheBailiffsCourt` | The Tallyhouse's south annex | The Bailiffs' Court | Hask: the forgeries, the Bailiff's road |
| `POI_MoonhytheNoticeTideboard` | The Tallyhouse's west door | The public tide-board, in the Ledger Wardens' sight | `Quest_TM_TornPageTideboard` |
| `POI_MoonhytheAlmanac` | The north-east bastion of the dyke (+12 m bastion) | The Almanac's ground floor, at the foot of the stair to the orrery room | Calder |
| `POI_MoonhytheOrreryRoom` | Inside the Almanac's brass dome | The orrery: seven brass moons on arms 12-20 m long, seven handles | The Moon-Tables puzzle (the waypoint is the room, never a handle) |
| `POI_MoonhytheAlmanacTop` | The gallery round the top of the dome | | `Quest_TM_BailiffMoon` |
| `POI_MoonhytheLowTown` | Low Town, the bowl floor (-3 m) | Wynn Marsh's stall under a High Walk | The apothecary |
| `POI_MoonhytheTornPagePress` | Low Town's west | A disused pump-mill; Tess's press in its flooded cellar | The Torn Page; tearing the page |
| `POI_MoonhytheDebtorsRow` | The Outer Canal's southern arc | A terrace of 40 narrow houses; Old Gil's doorstep | Old Gil |
| `POI_MoonhytheStrangersHall` | The North Spoke | The Strangers' Hall, three storeys | The envoy |
| `POI_MoonhytheNoticeSpoke` | The foot of the North Spoke | The notice-board | `Quest_TM_TornPageSpoke` |
| `POI_MoonhytheDykeBreach` | The Ring-Dyke's south-west revetment, seaward | The ring-shaped bores | `Quest_TM_DykeGnawerHunt` |
| `POI_MoonhytheSaltGate` | The dyke's eastern base | The Saltgate: a 6 m tunnel with two flood doors, out to the causeway | The end of the Saltwives' Crossing |
| `POI_TidemarchSaltwortBeds` | The Flats just beyond the Saltgate | Mud-banks of red saltwort | `Quest_TM_SaltwortBeds` |
| `POI_TidemarchSallowmere` | The Saltpans of Sallowmere, south across the Flats | Sallowmere Hard, the saltwives' sheds and carts | `Quest_TM_SaltwivesMeet` |
| `POI_TidemarchSaltgrave` | Saltgrave, the drowned Tithe-Isle offshore | The Counting-Tower's tide-steps and flooded lower floors | `Quest_TM_Saltgrave` |
| `POI_TidemarchSaltgraveShrine` | The top of the Counting-Tower | The counting-floor, 30 m across, open arches on four sides; the Compact's lectern at the north arch | `Quest_TM_TallymansBailiff` (boss arena) |
| `POI_TidemarchShrikeStone` | The High Heath, inland | The Shrike debt-stone among the standing stones | Debts of the Dead |
| `POI_TidemarchDebtrunnerMill` | The Polders | A drowned pump-mill, the debtrunners' hideout | The Bailiff's road |

The cut plan keeps Moonhythe (dyke, Tide Hall, locks, Tallyhouse, Low Town, Almanac), Saltgrave,
Sallowmere and the Flats in Tier A. The High Heath (`POI_TidemarchShrikeStone`) and the Polders
(`POI_TidemarchDebtrunnerMill`) are not in that list: building neither cuts Debts of the Dead and the
Bailiff's road. Saltgrave is reached on foot at the Long Ebb while `Quest_TM_Saltgrave` is active;
that state follows one player's quest, not a world event, so it is the site's to solve (for example
a walkable sand causeway that is always there in v1).

## NPC spots (`Roster.csv`)

| SpotID | Who (row) | POI | Where exactly |
|---|---|---|---|
| `Spot_Moonhythe_Notary` | Notary Prudence Wyle; the same spot holds the relief notary once `Event_TM_NotaryReported` is set | `POI_MoonhytheMooringMills` | Under the small ink-black awning of her booth at the East Mill's foot, facing the gangway |
| `Spot_Moonhythe_LockmasterMills` | Lockmaster Hendrick Sallow at his day post (`Moonhythe_Lockmaster_Mills`, **Ferry**, the mooring's keeper) | `POI_MoonhytheMooringMills` | By the East Mill's door, a few metres from the notary |
| `Spot_Moonhythe_Lockmaster` | Lockmaster Hendrick Sallow at the sea-locks (`Moonhythe_Lockmaster`, Storyteller: his quests are handed in here) | `POI_MoonhytheSeaLocks` | At the lockmaster's house between the two locks |
| `Spot_Moonhythe_Admiral` | Lord High Admiral Corentin Wake | `POI_MoonhytheSeaLocks` | At the navy's guardhouse door, beside the lockmaster's house |
| `Spot_Moonhythe_Queen` | Queen Maelis Ostrel | `POI_MoonhytheTideHall` | On the throne, facing the Low Window; petitioners come up behind her |
| `Spot_Moonhythe_Treasurer` | Lord Treasurer Aldous Merrin | `POI_MoonhytheTreasury` | In the Treasury, the Tide Hall's north wing |
| `Spot_Moonhythe_Archnotary` | Archnotary Severine Quire; the same spot holds her refusing row once `Event_TM_PageTorn` is set | `POI_MoonhytheTallyhouse` | At the Great Ledger's lectern under the crossing |
| `Spot_Moonhythe_Shrine` | The Settling Bench (Shrine) | `POI_MoonhytheSettlingBench` | The bench in the Tallyhouse porch; the respawn point just in front of it |
| `Spot_Moonhythe_ChiefBailiff` | Chief Bailiff Mortimer Hask | `POI_MoonhytheBailiffsCourt` | In the Bailiffs' Court, the south annex |
| `Spot_Moonhythe_Almanacker` | Royal Almanacker Thea Calder | `POI_MoonhytheAlmanac` | On the Almanac's ground floor at the foot of the orrery-room stair |
| `Spot_Moonhythe_Orrery_Widow` | The Widow's handle (first to set) | `POI_MoonhytheOrreryRoom` | Seven handles round the orrery's rail, in the order of the moons' periods: Widow (91 days), Cartwheel (64), Bailiff (47), Glass (30), Thimble (19), Lantern (11), Mote (3) |
| `Spot_Moonhythe_Orrery_Cartwheel` | The Cartwheel's handle (decoy) | `POI_MoonhytheOrreryRoom` | Second handle |
| `Spot_Moonhythe_Orrery_Bailiff` | The Bailiff's handle (last to set) | `POI_MoonhytheOrreryRoom` | Third handle |
| `Spot_Moonhythe_Orrery_Glass` | The Glass's handle (decoy) | `POI_MoonhytheOrreryRoom` | Fourth handle |
| `Spot_Moonhythe_Orrery_Thimble` | The Thimble's handle (decoy) | `POI_MoonhytheOrreryRoom` | Fifth handle |
| `Spot_Moonhythe_Orrery_Lantern` | The Lantern's handle (second to set) | `POI_MoonhytheOrreryRoom` | Sixth handle |
| `Spot_Moonhythe_Orrery_Mote` | The Mote's handle (decoy) | `POI_MoonhytheOrreryRoom` | Seventh handle |
| `Spot_Moonhythe_Shipwright` | Shipwright Annick Tarr | `POI_MoonhytheTitheDocks` | On the quay under the *Full Measure*'s bow |
| `Spot_Moonhythe_Apothecary` | Apothecary Wynn Marsh (Vendor, `Shop_Moonhythe_Apothecary`) | `POI_MoonhytheLowTown` | Her stall under a High Walk |
| `Spot_Moonhythe_Gunwright` | Gunwright Odile Marrack (Vendor, `Shop_Moonhythe_Arms`) | none (no quest names her) | The arcade on the West Spoke, in Low Town |
| `Spot_Moonhythe_Clothier` | Master Clothier Jory Lisle (Vendor, `Shop_Moonhythe_Outfitter`) | none (no quest names him) | His bow-fronted shop on the North Spoke |
| `Spot_Moonhythe_Pamphleteer` | Tess Halloran (hidden once `Event_TM_PageTorn` is set) | `POI_MoonhytheTornPagePress` | At the press in the old pump-mill's flooded cellar |
| `Spot_Moonhythe_PamphleteerStreet` | Tess Halloran, printing in the open once `Event_TM_PageTorn` is set | `POI_MoonhytheTornPagePress` | In the lane outside the same pump-mill, within 5 m of the point of interest so her quests' waypoint still finds her |
| `Spot_Moonhythe_Debtor` | Old Gil Shrike | `POI_MoonhytheDebtorsRow` | On his doorstep on Debtors' Row |
| `Spot_Moonhythe_DragonEnvoy` | Envoy Sarrow of the Seventh Drop | `POI_MoonhytheStrangersHall` | In his rooms at the Strangers' Hall |
| `Spot_Tidemarch_Saltwife` | Saltwife Agna Dunmore (authored lines only) | `POI_TidemarchSallowmere` | By the lead cart of the convoy at Sallowmere Hard |
| `Spot_Tidemarch_CompactLectern` | The Compact's lectern (Fixture) | `POI_TidemarchSaltgraveShrine` | At the counting-floor's north arch, clear of the boss's spot |

## Encounter spots (`Encounters.csv`)

| SpotID | Encounter (enemies) | POI | Where exactly |
|---|---|---|---|
| `Spot_Tidemarch_SaltgraveSteps` | `Encounter_TM_Saltgrave`: 4 `Enemy_Tithed` (counted: 4) | `POI_TidemarchSaltgrave` | On the tide-steps and in the flooded lower floor of the Counting-Tower |
| `Spot_Tidemarch_CountingFloor` | `Enemy_TallymansBailiff` (the boss, `Quest_TM_TallymansBailiff`) | `POI_TidemarchSaltgraveShrine` | The centre of the counting-floor |
| `Spot_Moonhythe_TitheDocksGangway` | `Encounter_TM_TitheDocks`: 4 `Enemy_LedgerWarden` (counted: 4) | `POI_MoonhytheTitheDocks` | At the *Full Measure*'s gangway, 10-15 m along the quay from the shipwright |
| `Spot_Moonhythe_LowBowDeck` | `Enemy_BoardingChampion` (Captain Morwen Hale, `Quest_TM_WagerDuel`) | `POI_MoonhytheLowBow` | The middle of the *Low Bow*'s deck |
| `Spot_Moonhythe_DykeBreach` | `Enemy_DykeGnawer` (`Quest_TM_DykeGnawerHunt`) | `POI_MoonhytheDykeBreach` | On the south-west revetment at the bores |
| `Spot_Tidemarch_ShrikeShade` | `Encounter_TM_ShrikeShade`: 1 `Enemy_Tithed`, the Shrike shade (counted: 1) | `POI_TidemarchShrikeStone` | Beside the Shrike debt-stone |
| `Spot_Tidemarch_DebtrunnerMill` | `Encounter_TM_Debtrunners`: 4 `Enemy_Debtrunner` (counted: 4) | `POI_TidemarchDebtrunnerMill` | Round the drowned pump-mill's yard |
| `Spot_Tidemarch_SaltwortBeds` | `Encounter_TM_SaltwortBeds`: 3 `Enemy_FlatsCrawler` (ambient, not counted) | `POI_TidemarchSaltwortBeds` | On the mud-banks, 10-20 m from the saltwort |
| `Spot_Tidemarch_FlatsAmbush` | `Encounter_TM_SaltwivesAmbush`: 3 `Enemy_FlatsCrawler` (not counted) | none | Halfway along the convoy's track from Sallowmere Hard to the Saltgate |

## Also needed on the site (not data in this folder)

- **The mooring**: `POI_MoonhytheMooringMills` registered as a mooring kept by
  `npc_tidemarch_lockmaster` (P0-E's voyages and lanes).
- **Looks** (`ShadowGodsLooks_Tidemarch.cpp`): every `ArtLook` in `Roster.csv`, `Npc_Moonhythe_<Role>`
  and `Npc_Tidemarch_Saltwife`; fixtures and the shrine have none.
- **Enemy classes**: `ShadowGodsEnemy_Tithed`, `_LedgerWarden`, `_FlatsCrawler`, `_DykeGnawer`,
  `_Debtrunner`, `_BoardingChampion` (should yield: `needs: Yield`) and `_TallymansBailiff`, from
  `bestiary.md`.
- **Transfers or roads**: the bowl to the crest by the dyke stairs (every 60 m), the Saltgate to the
  Flats and Sallowmere, the sands to Saltgrave, the roads to the High Heath and the Polders.
