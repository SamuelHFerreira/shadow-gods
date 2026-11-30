# The Sunwound: spots and points of interest (contract for the site builder)

What `FShadowGodsSite_Sunwound` must place so that this folder's `Roster.csv`, `Encounters.csv` and
`Quests.csv` work. Sources: `GDD/continents/continent-07-sunwound.md` ("Plan and street
structure", "Districts and landmarks", "Where the ruler sits", "Other places worth visiting",
"People of Gildmaw", "Quests", "The King's Bite in brief"), `GDD/bestiary.md` and
`GDD/data-dictionary.md`, "The Sunwound".

**Conventions** (as `ShadowGodsSite_Proving.cpp` does):
- A **point of interest** is a `Plan.Places` point: a quest waypoint (`ObjectiveLocationID`), a
  respawn point or a landing. A **spot** is a `Plan.Spots` transform that a roster or encounter row
  stands on (`IShadowGodsContinentSite::FindSpot`). Capital spots are `Spot_Gildmaw_*` (the city,
  the Throat and the Crown of Teeth); spots beyond it (the Moltings, the Scorch, Vesk, the Eyries,
  the Unkept Hills, the Tiers) are `Spot_Sunwound_*`, as the points of interest are `POI_Gildmaw*`
  and `POI_Sunwound*`.
- An NPC stands on its spot facing the spot's forward direction, which points to where players walk
  up from. Put the spot within about 5 m of the point of interest its quests name, on the same
  terrace: quest locations are 3D (600 cm across the ground, `|dz| < 400 cm`), and Gildmaw's
  terraces are 12-30 m apart.
- An encounter's enemies stand at their `Offset` in the spot's space (+X is the spot's forward, the
  side the player comes from) within 4.5 m of the spot: keep a flat, clear circle of 6 m round it.
  Enemies aggro at 11 m: keep every encounter spot at least 15 m from any NPC spot and off the
  routes the main thread walks, except where a world event gates the encounter (below).
- Two rows on one spot (`Gildmaw_Arkhmuth` / `Gildmaw_ArkhmuthYielded`) never show together: their
  world events exclude each other, and the King's Bite boss shows only between them.
- Heights are the GDD's, from the rim's crest (0 m): the Gilt Court on the crest, the Hoard-Vaults
  at -20 m, the Crown of Teeth at -40 m on the Wound's side through the Throat, the Tithe-Market at
  -100 m, the Kept Terraces between -80 and -150 m, Supplicants' Ledge at -170 m. The city faces
  west, down the outer slope; the Wound lies east of the crest.
- `Tools/validate_data.py` checks that every `SpotID` the rows use is built (a `TEXT("Spot_...")` in
  `Source/`) or listed here, which makes it pending. Add a spot here before a row uses it.

## Points of interest

| POI | District (height) | Landmark | Used by |
|---|---|---|---|
| `POI_GildmawSupplicantsLedge` | The outer cliffs below the city (-170 m) | A shelf 90 x 40 m, two basalt mooring towers 22 m tall with 14 m arms; the Patience, a waiting hall cut into the cliff | **Landing and mooring** (keeper `npc_sunwound_scenter`); `Quest_SW_Supplicant`, `Quest_SW_OutflowBeacon`; the Herald |
| `POI_GildmawTributeStair` | The foot of the Tribute Stair, just above the Ledge (about -165 m) | A square 30 x 20 m: the Tribute-Crier's block and the gilt petition board | The Glass Drake bounty |
| `POI_GildmawShineAltar` | The landing halfway up the Tribute Stair (about -85 m) | A 12 x 12 m landing: a gilt basin of polishing sand and a long bench | **Rest point and respawn** (`npc_sunwound_shrine`; `DT_Continents.DefaultRespawnID`) |
| `POI_GildmawKeptTerraces` | Terraces 4-6 (-80 to -150 m) | Goodwife Merel's street: 8 x 6 m houses, gilded backs, the Shine Lane behind | Shine for the Walls |
| `POI_GildmawTitheMarket` | The widened third terrace (-100 m) | A plaza 60 x 35 m under linen awnings; the Tooth Post | Tobit Larkspur; Water for the Tiers |
| `POI_GildmawSloughWarrens` | Galleries under terraces 3-6 (doorways at the retaining walls' feet) | Galleries 2.2 m tall and 2 m wide; the Scaleforge; the basking halls | Seventh-of-the-Brow; the Crumbling |
| `POI_GildmawStrangersTerrace` | A walled spur off the north flank (-120 m) | 80 x 30 m: the Tidemarch embassy (saffron pennant), Doctor Sev's apothecary | The Counting of Drops; the Tidemarch Embassy |
| `POI_GildmawLowerGate` | Where the Kept Terraces meet the road to the Tiers (-150 m) | The gatehouse and its Kindled guard post | Durrik Without; the road out to the Unkept Hills and the Cloud-Wells |
| `POI_GildmawUnkeptCistern` | Under terrace 5, entered from a Shine Lane drain | An old cistern 20 x 12 m | Joss Harrow (`Quest_SW_UnkeptCistern`) |
| `POI_GildmawGiltCourt` | The crest (0 m) | The Gilt Court, 140 m long, three storeys; malachite doors 4 x 7 m; the Steward's offices | Steward Caddoc (`Quest_SW_FourthLetter`, `Quest_SW_Refusal`, `Quest_SW_UnkeptBetrayed`, `Quest_SW_ToothToken`) |
| `POI_GildmawHallOfDrops` | The Gilt Court's south wing (0 m) | 50 x 24 m, 14 m tall: the Font of Drops (a 3 m basin on a 1.2 m plinth); Imra's sand floor | Lady Imra (the Counting of Drops, the Twelfth Drop, the Dragon-sworn chain) |
| `POI_GildmawHoardVaults` | The rim face under the Gilt Court (-20 m) | About forty round vault doors 5 m across on a vault terrace; the riddle-vault; an alcove | The Hoard Lock, the drained Kindled, the embassy's business (`Quest_SW_HoardRiddle`, `Quest_SW_EmbassyWitness` with the Steward) |
| `POI_GildmawCrownOfTeeth` | Through the Throat (a 60 m tunnel through the crest), on the Wound's face (-40 m) | A basalt ledge 120 m along the lip and 90 m deep; 14 lip columns and 10 back columns 40 m tall; the gilt central ring | Arkhmuth's audience (`Quest_SW_Audience`, `Quest_SW_Sworn`, `Quest_Drs_ThirdDrop`) and the King's Bite arena |
| `POI_SunwoundMoltings` | Caves in the rim's outer flank north of Gildmaw | The threshold of the Slough Hall, past galleries of drifted scale | `Quest_SW_Moltings` |
| `POI_SunwoundMoltingsMouth` | The Moltings' cave mouth | Yrrhane's basking place among the orphaned Sloughs | `Quest_SW_Adopted` |
| `POI_SunwoundGreatSlough` | Deep in the Moltings | The Slough Hall, a cavern 80 x 50 x 30 m lit by a crack of Wound-light; the shed skin over a spine of rock | `Quest_SW_TrialOfTeeth` (boss arena; respawn at the Shine Altar) |
| `POI_SunwoundRingOfGlass` | The Scorch's near edge, west of the rim | A duel ground 40 m across with gilt marker posts | `Quest_SW_ImraDuel` |
| `POI_SunwoundHathrelsFall` | On the Scorch | The crater where Hathrel the Lean fell | The Crumbling |
| `POI_SunwoundScorchSandbar` | The Scorch's sandbars, downwind of Vesk | Kept grinding polishing sand; glass fingers in the drifts | `Quest_SW_ShineSand` |
| `POI_SunwoundGlassDrakeNest` | Rock overhangs on the Scorch | The Glass Drake's nest (the overhangs' shade matters: it cannot beam in shade) | `Quest_SW_GlassDrake` |
| `POI_SunwoundScorchRoad` | The road across the Scorch's edge, from the Cloud-Wells to the Lower Gate | The caravan's road | `Quest_SW_CaravanRaid` |
| `POI_SunwoundCloudWells` | The Tiers | The cloud-well towers where the water caravan starts | `Quest_SW_CaravanEscort` |
| `POI_SunwoundVesk` | The Scorch's far edge | The Melted City's streets of slumped glass | `Quest_SW_VeskGlassed` |
| `POI_SunwoundVeskThrone` | The heart of Vesk | The glass throne-hall and the last king's tablet | `Quest_SW_VeskTablet` |
| `POI_SunwoundUnkeptHills` | The hills south-west of Gildmaw, by the Lower Gate's road | The Unkept camp and its hidden landing | `Quest_SW_UnkeptScout`, `Quest_SW_UnkeptHunters`, `Quest_SW_UnkeptFreed` |
| `POI_SunwoundOssivethEyrie` | Ossiveth's mesa in the Eyries | Her eyrie and the barracks of her unlicensed Kindled | `Quest_SW_OssivethsDrops`, `Quest_SW_DropsConfronted` |
| `POI_SunwoundEyries` | A Kindled house in the Eyries | Its courtyard | `Quest_Drs_SecondDrop` |
| `POI_SunwoundEyrieBeacon` | The Eyrie Landing, a mesa-top platform up a stair (the wind pushes uphill) | The Outflow beacon, a gilt mirror-brazier | `Quest_SW_OutflowBeaconLit` |

`POI_GaleportLanes` (the long-lane berth at Galeport's Grand Pier) is the scenter's
`FerryDestinationID`; it belongs to Galeport's site (P0-E).

## NPC spots (`Roster.csv`)

| SpotID | Who (row) | POI | Where exactly |
|---|---|---|---|
| `Spot_Gildmaw_Scenter` | Ninety-Third-of-the-Left-Flank (`Gildmaw_Scenter`, Ferry: passage to Galeport) | `POI_GildmawSupplicantsLedge` | Between the two mooring towers, where arrivals step off, facing the ships |
| `Spot_Gildmaw_Herald` | Herald Oriel of the Fifth Drop | `POI_GildmawSupplicantsLedge` | On his gilt announcing-block 10 m up the Ledge from the scenter |
| `Spot_Gildmaw_Crier` | Tribute-Crier Amos Dray | `POI_GildmawTributeStair` | On his block before the petition board, facing the Ledge |
| `Spot_Gildmaw_ShineAltar` | The Shine Altar (Shrine; respawn `POI_GildmawShineAltar`) | `POI_GildmawShineAltar` | The gilt basin at the landing's up-slope side; the respawn point by the bench, off the stair's line |
| `Spot_Gildmaw_KeptMatron` | Goodwife Merel Ashby | `POI_GildmawKeptTerraces` | In her street, by the ladder at the gilded back of her house |
| `Spot_Gildmaw_TitheMerchant` | Tobit Larkspur (Vendor, `Shop_Gildmaw_TitheMarket`) | `POI_GildmawTitheMarket` | Behind his long counter under an awning, a few metres from the Tooth Post |
| `Spot_Gildmaw_SloughSmith` | Seventh-of-the-Brow (Vendor, `Shop_Gildmaw_Scaleforge`) | `POI_GildmawSloughWarrens` | At the Scaleforge's anvil in its forge gallery |
| `Spot_Gildmaw_OrphanSlough` | Eleventh-of-the-Wing | `POI_GildmawSloughWarrens` | Sitting very still in the basking halls, 10 m or more along the galleries from the Scaleforge |
| `Spot_Gildmaw_BloodAlchemist` | Doctor Sev of the Third Drop (Vendor, `Shop_Gildmaw_Apothecary`) | `POI_GildmawStrangersTerrace` | At the counter of his apothecary |
| `Spot_Gildmaw_TidemarchAmbassador` | Ambassador Hollen Merrin | `POI_GildmawStrangersTerrace` | At his desk in the Tidemarch embassy under the saffron pennant, 15 m from Sev |
| `Spot_Gildmaw_DwarfMercenary` | Durrik Without | `POI_GildmawLowerGate` | At the guard post in the gatehouse, facing the city side |
| `Spot_Gildmaw_UnkeptCistern` | Joss Harrow (hidden once `Event_SW_UnkeptBetrayed` is set) | `POI_GildmawUnkeptCistern` | In the cistern, by the drain the player climbs down through |
| `Spot_Gildmaw_Steward` | Steward Caddoc of the Twentieth Drop | `POI_GildmawGiltCourt` | In the Gilt Court's forecourt before the malachite doors, facing the top of the Tribute Stair |
| `Spot_Gildmaw_StewardVaults` | Steward Caddoc again (a second row, always shown): `Quest_SW_HoardRiddle` and `Quest_SW_EmbassyWitness` are handed in to him at the Hoard-Vaults | `POI_GildmawHoardVaults` | At the riddle-vault's door on the vault terrace |
| `Spot_Gildmaw_DropMistress` | Lady Imra of the Twelfth Drop | `POI_GildmawHallOfDrops` | Beside the Font of Drops, at the edge of her sand floor |
| `Spot_Gildmaw_Arkhmuth` | Arkhmuth (Fixture: the bargain; `Gildmaw_Arkhmuth` until `Event_SW_RefusalRecorded`, `Gildmaw_ArkhmuthYielded` once `Event_SW_BargainRefused` is set) | `POI_GildmawCrownOfTeeth` | The forward edge of the gilt central ring, where a visitor stands to be scented, facing the Throat's mouth; the boss art actor's head rests among the lip columns about 25 m beyond it, eyes level with a standing visitor at 6 m |
| `Spot_Gildmaw_HoardLockGold` | A gold ingot the size of a child (decoy) | `POI_GildmawHoardVaults` | First of five pedestals in a row inside the riddle-vault, 3 m apart, in this order: Gold, Egg, Link, Register, Crown |
| `Spot_Gildmaw_HoardLockEgg` | An unhatched Brood egg (decoy) | `POI_GildmawHoardVaults` | Second pedestal |
| `Spot_Gildmaw_HoardLockLink` | The Last Link (the answer) | `POI_GildmawHoardVaults` | Third pedestal |
| `Spot_Gildmaw_HoardLockRegister` | A volume of the Register of the Kept (decoy) | `POI_GildmawHoardVaults` | Fourth pedestal |
| `Spot_Gildmaw_HoardLockCrown` | The melted crown of Vesk (decoy) | `POI_GildmawHoardVaults` | Fifth pedestal |
| `Spot_Gildmaw_DrainedBody` | The drained Kindled (Fixture) | `POI_GildmawHoardVaults` | Under a gilt cloth in an alcove of the vault terrace, outside the riddle-vault |
| `Spot_Sunwound_Yrrhane` | Yrrhane the Bright (a 40 m dragon; the spot is where the player talks to him) | `POI_SunwoundMoltingsMouth` | At the Moltings' mouth, outside the caves |
| `Spot_Sunwound_UnkeptHills` | Joss Harrow at the camp (only once `Event_SW_UnkeptCampFound` is set; hidden once `Event_SW_UnkeptBetrayed` is) | `POI_SunwoundUnkeptHills` | In the Unkept camp, by the path down to the hidden landing |
| `Spot_Sunwound_Ossiveth` | Ossiveth the Patient (a 70 m dragon; the spot is where the player talks to her) | `POI_SunwoundOssivethEyrie` | On her eyrie at the mesa's edge, past her barracks |
| `Spot_Sunwound_VeskTablet` | The last king's tablet (Fixture) | `POI_SunwoundVeskThrone` | On the glass throne in the throne-hall |
| `Spot_Sunwound_EyrieBeacon` | The Outflow beacon (Fixture) | `POI_SunwoundEyrieBeacon` | The mirror-brazier at the top of the Eyrie Landing's stair |

## Encounter spots (`Encounters.csv`)

| SpotID | Encounter (enemies) | POI | Where exactly |
|---|---|---|---|
| `Spot_Sunwound_MoltingsGalleries` | `Encounter_SW_MoltingsFerals`: 4 `Enemy_Slough` (ambient, not counted) | `POI_SunwoundMoltings` | In the drifted-scale galleries between the mouth and the Slough Hall's threshold, 15 m or more from Yrrhane |
| `Spot_Sunwound_SloughHall` | `Enemy_GreatSlough` (the Trial of Teeth's boss) | `POI_SunwoundGreatSlough` | Draped over the spine of rock at the hall's far end, 20 m or more inside the threshold so `Quest_SW_Moltings` completes before it wakes |
| `Spot_Gildmaw_KingsBite` | `Enemy_ArkhmuthCrowned` (the King's Bite; yields at 60%, set in its class), only between `Event_SW_RefusalRecorded` and `Event_SW_BargainRefused` | `POI_GildmawCrownOfTeeth` | At the lip, in the gap between the two middle lip columns, facing the central ring. Outside that window no foe stands on the Crown of Teeth, where the audience is held |
| `Spot_Sunwound_UnkeptCamp` | `Encounter_SW_RunawayHunters`: 3 `Enemy_KindledGuard` (counted: 3), only once `Event_SW_UnkeptCampFound` is set and until `Event_SW_UnkeptBetrayed` | `POI_SunwoundUnkeptHills` | On the hills road 15-20 m short of the camp, so the scout reaches the camp before they close in |
| `Spot_Sunwound_HathrelsFall` | `Encounter_SW_FeralSloughs`: 4 `Enemy_Slough` (counted: 4) | `POI_SunwoundHathrelsFall` | Round the crater's floor, 15 m from where Hathrel's last scale lies |
| `Spot_Sunwound_GlassDrakeNest` | `Enemy_GlassDrake` (the bounty) | `POI_SunwoundGlassDrakeNest` | In the open before the overhangs, with shade within reach of the player |
| `Spot_Sunwound_OssivethBarracks` | `Encounter_SW_OssivethsDrops`: 4 `Enemy_KindledGuard` (counted: 4) | `POI_SunwoundOssivethEyrie` | Before her barracks on the mesa, 15 m or more from her NPC spot |
| `Spot_Sunwound_RingOfGlass` | `Enemy_KindledDuelist` (Lady Imra; yields at 25%), only between `Event_SW_ImraChallenged` and `Event_SW_ImraYielded` | `POI_SunwoundRingOfGlass` | The centre of the Ring of Glass |
| `Spot_Sunwound_ScorchRoad` | `Encounter_SW_CaravanRaid`: 4 `Enemy_Slough` (counted: 4) | `POI_SunwoundScorchRoad` | Beside the road halfway between the Cloud-Wells and the Lower Gate, 30 m or more from both |
| `Spot_Sunwound_Vesk` | `Encounter_SW_Vesk`: 4 `Enemy_Glassed` (counted: 4) | `POI_SunwoundVesk` | In the melted streets on the way to the throne-hall, 15 m or more from the tablet |
| `Spot_Sunwound_WithheldTribute` | `Encounter_SW_WithheldTribute`: 3 `Enemy_KindledGuard` (counted: 3), only once `Event_SW_BargainSworn` is set (the Due is the Dragon-sworn's to collect) | `POI_SunwoundEyries` | In the Kindled house's courtyard |

## Also needed on the site (not data in this folder)

- **The mooring**: `POI_GildmawSupplicantsLedge` registered as a mooring kept by
  `npc_sunwound_scenter` (P0-E's voyages and lanes; `DT_Lanes`' Inflow, Outflow and Rim Lane).
- **Looks** (`ShadowGodsLooks_Sunwound.cpp`): every `ArtLook` in `Roster.csv`, `Npc_Gildmaw_<Role>`.
  The Sloughs are small (the scenter 1.1 m); Ossiveth (70 m) and Yrrhane (40 m) are dragons, which a
  mannequin look cannot show: give them a dragon stand-in or level art. Arkhmuth's rows are
  Fixtures with no look: the bespoke boss art actor (P1-B) shows him. The shrine and the other
  fixtures have none.
- **Enemy classes**: `ShadowGodsEnemy_Slough`, `_KindledGuard`, `_GlassDrake`, `_Glassed`,
  `_KindledDuelist` (yields at 25%), `_GreatSlough` and `_ArkhmuthCrowned` (yields at 60%:
  `YieldHealthFraction` in its constructor), from `bestiary.md`, "The Sunwound's foes".
- **Transfers** (P0-E): an ox-road or the Lower Gate's road out to the Tiers, the Scorch and the
  Unkept Hills, if they are not walked.
