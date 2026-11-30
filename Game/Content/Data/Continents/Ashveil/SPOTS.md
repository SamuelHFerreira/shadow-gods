# Ashveil: spots and points of interest (contract for the site builder)

What `FShadowGodsSite_Ashveil` must place so that this folder's `Roster.csv`, `Encounters.csv` and
`Quests.csv` work. Sources: `GDD/continents/continent-03-ashveil.md` ("Plan and street structure",
"Districts and landmarks", "Other places worth visiting", "People of Ballast") and
`GDD/data-dictionary.md`, "Ashveil Peaks".

**Conventions** (as `ShadowGodsSite_Proving.cpp` does):
- A **point of interest** is a `Plan.Places` point: a quest waypoint (`ObjectiveLocationID`), a
  respawn point or a landing. A **spot** is a `Plan.Spots` transform that a roster or encounter row
  stands on (`IShadowGodsContinentSite::FindSpot`).
- An NPC stands on its spot facing the spot's forward direction, which points to where players walk
  up from. Put the spot within about 5 m of the point of interest its quests name, on the same tier:
  quest locations are 3D (`|dz| < 400 cm`), and Ballast's tiers are 60 m apart.
- An encounter's enemies stand at their `Offset` in the spot's space (+X is the spot's forward, the
  side the player comes from) within 4.5 m of the spot: keep a flat, clear circle of 6 m round it.
- `Tools/validate_data.py` checks that every `SpotID` the rows use is built (a `TEXT("Spot_...")` in
  `Source/`) or listed here, which makes it pending. Add a spot here before a row uses it.
- Levels below are the GDD's, from the rim walk (0 m) down the shaft. Per the cut plan (section 6),
  the Counterpoise is static in v1, docked at the Guild Tier, and the tier-lifts are `Transfer`s.

## Points of interest

| POI | District (level) | Landmark | Used by |
|---|---|---|---|
| `POI_BallastMouthPiers` | The rim, the cone's outer lee side (0 m) | Three iron trestles 64 m long; Dovrik's tally-office at their root | **Landing and mooring** (keeper `npc_ashveil_railmaster`); Ash-Blind and the Counterpoise Jams |
| `POI_BallastWeighGate` | The rim (0 m) | The Weigh-Gate: gatehouse 14 m wide, its floor a 6 x 6 m scale | `Quest_AV_Weighed` |
| `POI_BallastLiftBrakes` | Under the Weigh-Gate | The Brake Gallery, a low vault 24 x 6 m with the five levers | The brake puzzle (the waypoint is the gallery, never a lever) |
| `POI_BallastBellowsTier` | Bellows Tier (-60 m) | The gantry of the Fourth Engine (Torsk); Nesso's stall by the vent-salt racks | Torsk's Voice and Shift report; selling the veinglass |
| `POI_BallastEngineHall` | Bellows Tier (-60 m) | The Fourth Engine hall, 40 x 18 x 14 m, flywheel pits 3 m deep | The shift-roster; the Shift-Caller fight |
| `POI_BallastProvingYard` | Bellows Tier (-60 m) | The proving yard where constructs are tested | `Quest_Run_FirstRune` |
| `POI_BallastAssayHall` | Guild Tier (-120 m), north | The Assay Hall, 30 x 20 m: coin-scales behind a cobalt-glass screen, the bounty pan | Halga's Voice, the Slag Wyrm bounty, the embargo |
| `POI_BallastAssayAnnex` | Guild Tier (-120 m), north | A rented counting-room in the Assay Hall's annex | `Quest_AV_ShacklesFactor` |
| `POI_BallastScaleMarket` | Guild Tier (-120 m), west arc | The Scale-Market arcade, 120 m long, stalls in 4 m bays; the Smelters' forge-fronts | Ulfa and Bodra; the Pan wager; the shackles order |
| `POI_BallastPan` | Guild Tier (-120 m), a corbelled platform over the void | The Pan: an iron scale-pan 14 m across on four chains | `Quest_AV_PanFight` |
| `POI_BallastCounterpoise` | The Counterpoise, docked at the Guild Tier (-120 m) in v1 | The ring-hall (28 m across) round the Nail; the Unguilded Seat and the Great Scale upstairs | The Scalekeeper: the letter, the Weighing, the lift jam |
| `POI_BallastLongTable` | Hearth Tier (-180 m) | The Long Table's hall, 60 x 14 m; the head of the 52 m table | Ulka's Voice; the Soup Rail |
| `POI_BallastHallOfHours` | Hearth Tier (-180 m) | The Hall of Hours, a vault 36 x 24 m walled with iron tags | **Rest point and respawn** (`npc_ashveil_shrine`; `DT_Continents.DefaultRespawnID`); Unloading |
| `POI_BallastSump` | The Sump (-300 m) | The Vent-Wardens' gauge wall and the gauge that rests on the Nail | Brakka; `Quest_AV_HummingNail` |
| `POI_BallastPatternVault` | The Sump (-300 m), west wall | The Runecut's vault behind a round door 4 m across | Gessa: veinglass, the Runesmith's road |
| `POI_BallastSprings` | The Sump (-300 m) | The hot springs | `Quest_AV_BrewEggs` |
| `POI_BallastSlagside` | Outside: the Kettle's south flank | Slag terraces: Mirrun's brew-shed (third terrace), Nim's shanty, the soup-rail terminus | Mirrun, Nim; the Soup Rail |
| `POI_AshveilSlagChannel` | The Slagfalls, below Slagside | The slag channels along the rail switchbacks | `Quest_AV_SlagWyrm` |
| `POI_AshveilVentHalls` | The Lungs: the Second Lung's flank | Brick-lined pressure galleries, 6 m high, bleed-valves hissing | `Quest_AV_ShiftVentHalls` |
| `POI_AshveilBleedingGallery` | The Lungs, deeper | The gallery where veinglass weeps through the rock | `Quest_AV_VeinglassGallery` |
| `POI_AshveilDeepVein` | The Lungs, past the Bleeding Gallery | The Deep Vein | `Quest_Run_Veinglass` |
| `POI_AshveilCollapsedGallery` | Under the Second Lung | The collapsed gallery: Kettil Vent's body under a fallen valve | `Quest_AV_UnloadingGallery` |
| `POI_AshveilBench` | The Bench plateau | The approach past the gilt shells of the Forge-Princes' halls | The Bench approach encounter |
| `POI_AshveilBenchForge` | The Bench's east end | The Foreman's anvil, 60 x 40 m, under an open ash-sky | `Quest_AV_ForemansHand` (boss arena) |
| `POI_AshveilRailCamp` | The Ashfields, end of the line | The rail camp; crew Nine's stranded ore-car on the track | `Quest_AV_AshBlind` |
| `POI_AshveilPumiceQuay` | The Cinder Coast | Lava moles; the factor's crates stencilled "THE QUIET FLEET - MOONHYTHE" | `Quest_AV_ShacklesQuay` |

The cut plan keeps Ballast, Slagside and its slag channels, one cave set for the Lungs and the Bench
Forge in Tier A; the Ashfields (the rail camp) and Pumice Quay are Tier B candidates, and cutting
either cuts Ash-Blind or A Factor's Shackles with it.

## NPC spots (`Roster.csv`)

| SpotID | Who (row) | POI | Where exactly |
|---|---|---|---|
| `Spot_Ballast_Railmaster` | Railmaster Dovrik Rail (`Ballast_Railmaster`, Ferry) | `POI_BallastMouthPiers` | At the tally-office door at the root of the piers, facing the rim walk |
| `Spot_Ballast_WeighClerk` | Clerk Tibb Assay | `POI_BallastWeighGate` | At his lectern beside the scale platform, facing the pier side |
| `Spot_Ballast_BrakeLever_Mouth` | Brake lever, the Mouth (decoy) | `POI_BallastLiftBrakes` | First of five levers along the gallery's back wall, in stop order: Mouth, Bellows, Guild, Hearth, Sump |
| `Spot_Ballast_BrakeLever_Bellows` | Brake lever, the Bellows Tier (third to pull) | `POI_BallastLiftBrakes` | Second lever, 3 m from the first |
| `Spot_Ballast_BrakeLever_Guild` | Brake lever, the Guild Tier (second to pull) | `POI_BallastLiftBrakes` | Third lever |
| `Spot_Ballast_BrakeLever_Hearth` | Brake lever, the Hearth Tier (first to pull) | `POI_BallastLiftBrakes` | Fourth lever |
| `Spot_Ballast_BrakeLever_Sump` | Brake lever, the Sump (decoy) | `POI_BallastLiftBrakes` | Fifth lever |
| `Spot_Ballast_Forgemaster` | Forgemaster Torsk Bellows | `POI_BallastBellowsTier` | On the Fourth Engine's gantry, where it overlooks the tier's gallery |
| `Spot_Ballast_Alchemist` | Nesso Ivaine (Vendor, `Shop_Ballast_Alchemy`) | `POI_BallastBellowsTier` | Her stall by the vent-salt drying racks, a few metres along the gallery from Torsk |
| `Spot_Ballast_ChiefEngineer` | Chief Engineer Osk Bellows (hidden once `Event_AV_ShiftRosterRead` is set) | `POI_BallastEngineHall` | Inside the Fourth Engine hall by the flywheel, not in the doorway |
| `Spot_Ballast_ShiftRoster` | The shift-roster board (Fixture) | `POI_BallastEngineHall` | On the hall's wall near the door |
| `Spot_Ballast_AssayMistress` | Guild-mistress Halga Assay | `POI_BallastAssayHall` | At the coin-scales behind the cobalt-glass screen |
| `Spot_Ballast_TidemarchFactor` | Factor Joris Quill | `POI_BallastAssayAnnex` | At the table of his counting-room in the annex |
| `Spot_Ballast_Weaponsmith` | Ulfa Smelt (Vendor, `Shop_Ballast_Arms`) | `POI_BallastScaleMarket` | The Smelters' forge-front, under a scale-pan sign |
| `Spot_Ballast_Armourer` | Bodra Smelt (Vendor, `Shop_Ballast_Armour`) | `POI_BallastScaleMarket` | The next 4 m bay along from Ulfa |
| `Spot_Ballast_Scalekeeper` | Scalekeeper Oddny Plumb | `POI_BallastCounterpoise` | On her stool beside the empty Unguilded Seat, facing the hall's door from the docking bridge |
| `Spot_Ballast_HearthMother` | Ulka Hearth | `POI_BallastLongTable` | At the head of the Long Table |
| `Spot_Ballast_Shrine` | The Hall of Hours (Shrine) | `POI_BallastHallOfHours` | Before the Wall of Debts, the respawn point a few metres in front of it |
| `Spot_Ballast_VentWarden` | Vent-Warden Brakka Vent | `POI_BallastSump` | At the gauge wall |
| `Spot_Ballast_NailGauge` | The Nail gauge (Fixture) | `POI_BallastSump` | The frosted brass plunger against the Nail's flank, beside the gauge wall |
| `Spot_Ballast_RuneMistress` | Runemistress Gessa Runecut | `POI_BallastPatternVault` | Inside the round door, at the iron shelves |
| `Spot_Ballast_DeposedKing` | Mirrun, once-King | `POI_BallastSlagside` | At his brew-shed on Slagside's third terrace |
| `Spot_Ballast_SlagSpeaker` | Nim Without; the same spot holds both variant rows (Nim Without while Ulka is only backed, Nim Hearth once she is weighed) | `POI_BallastSlagside` | Under the hand-painted "LIGHT LOAD" sign of a stilted shanty |
| `Spot_Ballast_SoupCook` | Pim Hearth (authored lines only) | `POI_BallastSlagside` | By the soup-car at the soup-rail terminus (the Escort fallback: Pim waits at the car) |

## Encounter spots (`Encounters.csv`)

| SpotID | Encounter (enemies) | POI | Where exactly |
|---|---|---|---|
| `Spot_Ashveil_VentHalls` | `Encounter_AV_ClockedShift`: 3 `Enemy_ClockedZealot` (counted: 3) | `POI_AshveilVentHalls` | At an opened bleed-valve inside the halls |
| `Spot_Ballast_EngineHallFight` | `Encounter_AV_ShiftCaller`: 1 `Enemy_ShiftCaller` (Osk) and 2 zealots in front of him (counted: 3), shown once `Event_AV_ShiftRosterRead` is set | `POI_BallastEngineHall` | The hall's floor between the flywheel pits, away from Osk's NPC spot |
| `Spot_Ashveil_RailCamp` | `Encounter_AV_AshBlind`: 4 `Enemy_Ashcrawler` (counted: 4) | `POI_AshveilRailCamp` | In the ash drifts beside crew Nine's ore-car, off the rail ties (they can't burrow on the ties) |
| `Spot_Ballast_SoupRailAmbush` | `Encounter_AV_SoupRail`: 3 `Enemy_ClockedZealot` (counted: 3) | `POI_BallastSlagside` | On the soup-rail terminus's platform, 10-15 m up the line from Pim's car |
| `Spot_Ballast_ProvingYard` | `Encounter_AV_RuneTrial`: 2 `Enemy_BellowsGolem` (counted: 2) | `POI_BallastProvingYard` | The yard's floor |
| `Spot_Ballast_Pan` | `Enemy_PanChampion` (Durrow "the Anvil" Smelt, `Quest_AV_PanFight`) | `POI_BallastPan` | The centre of the Pan |
| `Spot_Ashveil_SlagChannel` | `Enemy_SlagWyrm` (`Quest_AV_SlagWyrm`) | `POI_AshveilSlagChannel` | In the widest slag channel |
| `Spot_Ashveil_BleedingGalleryWay` | 2 `Enemy_BellowsGolem`, no encounter ID (not counted) | `POI_AshveilBleedingGallery` | On the way into the Bleeding Gallery, before the vein |
| `Spot_Ashveil_BenchApproach` | `Encounter_AV_BenchShift`: 4 zealots and a Shift-Caller behind them (not counted) | `POI_AshveilBench` | On the walk across the plateau, among the gilt shells, before the anvil |
| `Spot_Ashveil_BenchForge` | `Enemy_ForemansHand` (the boss, `Quest_AV_ForemansHand`) | `POI_AshveilBenchForge` | On the anvil-top, by the stolen patterns |
| `Spot_Ballast_TappedGolems` | `Encounter_AV_Tapped`: 2 `Enemy_BellowsGolem` (not counted), only with `Event_AV_KingTorsk` and `Event_AV_FettersRekeyable` and without `Event_AV_ClockedExposed` | `POI_BallastBellowsTier` | On the Bellows Tier's gallery, clear of Torsk's and Nesso's spots |

## Also needed on the site (not data in this folder)

- **The mooring**: `POI_BallastMouthPiers` registered as a mooring kept by `npc_ashveil_railmaster`
  (P0-E's voyages and lanes).
- **Looks** (`ShadowGodsLooks_Ashveil.cpp`): every `ArtLook` in `Roster.csv`, `Npc_Ballast_<Role>`;
  fixtures and the shrine have none.
- **Enemy classes**: `ShadowGodsEnemy_ClockedZealot`, `_ShiftCaller`, `_Ashcrawler`, `_BellowsGolem`,
  `_SlagWyrm`, `_PanChampion` (should yield: `needs: Yield`) and `_ForemansHand`, from `bestiary.md`.
- **Transfers** (deferred until P0-E adds the role): the tier-lifts and the Great Lift; the rail
  from Slagside to the Slagfalls and the Lungs; the Torsk rail-car shortcut from the Bellows Tier to
  the Vent Halls once Torsk is weighed.
