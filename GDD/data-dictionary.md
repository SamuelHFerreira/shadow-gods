# Shadow Gods — Data Dictionary (canonical IDs)

Source of truth for the IDs used in the UE5 DataTables (`Game/Content/Data/*.csv`), the `/GDD` documents, and the Control Plane's NPC `loreTags`. Any new content (race, class, talent, item, continent) must get an entry here first.

World: the planet is called **Tera** (kept from the original tabletop cosmology: a devoured world/being, now anchored by a titan-built shield). King Eric's mortal realm sits on the one playable continent in this phase.

Note on language: this game's source lore material (in `.sources/`) is written in Brazilian Portuguese by the project owner. All repo documentation, code, comments and IDs are in English per project convention; in-game text/dialogue language (pt-BR, English, or both) is a separate, later product decision and is out of scope for this phase.

## Races (`RaceID`)
| RaceID | Name | Mechanical trait |
|---|---|---|
| `Race_Human` | Human | Balanced, no racial bonus/penalty (lore: the one race with no divine patron, historically hunted by the gods) |
| `Race_Dwarf` | Dwarf | +Poise / -Move speed, sturdier capsule |
| `Race_Halfling` | Halfling | +Move speed / -Max health, smaller capsule |
| `Race_Elf` | Elf | +Max mana / -Poise |

## Classes (`ClassID`)
| ClassID | Name | Status this phase |
|---|---|---|
| `Class_Warrior` | Warrior/Knight | Fully playable |
| `Class_Cleric` | Cleric | Fully playable |
| `Class_Sorcerer` | Sorcerer | Full data rows + 1 stub ability |
| `Class_Rogue` | Rogue | Full data rows + 1 stub ability |
| `Class_Sailor` | Sailor | Fully playable (`Tree_Sailor`) |
| `Class_Captain` | Captain | Promotion of `Class_Sailor` (`PromotedFromClassID`); never a starting class (`Tree_Sailor`, `Tree_Captain`) |

(Blacksmith/artificer crafting and other advanced classes are documented in `classes-and-talents.md` as future expansion, with no data row this phase.)

## Talent trees and talents (`TalentID`)
Tier mirrors the original talent system's levels 01–05. Talents with no `UnlockConditionID` are available as soon as their tier/prerequisite is met; those marked "gated" require completing a quest/event.

### `Tree_Warrior`
| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_War_HeavySlash` | 1 | — | — | Heavy strike, bonus damage vs. poise |
| `Talent_War_ShieldBlock` | 1 | — | — | Shield block (every class can guard; the shield blocks best) |
| `Talent_War_ShieldBash` | 2 | ShieldBlock | — | Staggering shield charge |
| `Talent_War_Acceleration` | 2 | — | — | +Dodge/initiative/move speed (source lore: "Aceleração") |
| `Talent_War_AuraOfFire` | 3 | — | — | Combat aura: bonus damage on own attacks for N turns |
| `Talent_War_SpecialWeapon` | 3 | HeavySlash | — | Grants a special weapon with scaling damage |
| `Talent_War_Unstoppable` | 4 | ShieldBash | — | Reduces stagger taken |
| `Talent_War_BeastformShift` | 5 | Unstoppable | `UC_BeastHunt_Complete` | Temporary beast form (source lore: "modo god mallar") |

### `Tree_Cleric`
| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Cle_LayOnHands` | 1 | — | — | Direct heal |
| `Talent_Cle_SmiteEcho` | 1 | — | — | Melee radiant damage |
| `Talent_Cle_AuraOfWater` | 2 | — | — | Continuous regeneration aura |
| `Talent_Cle_Wings` | 3 | LayOnHands | `UC_FaithTrial_Complete` | Temporary flight (source lore: "Asas") |
| `Talent_Cle_DivineIntervention` | 4 | SmiteEcho | — | Area damage shield |
| `Talent_Cle_InvokeDeva` | 5 | DivineIntervention | `UC_EricAudience_Complete` | Summons a temporary divine ally |

### `Tree_Sorcerer`
| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Sor_ArcaneBolt` | 1 | — | — | Basic arcane bolt (the only one fully implemented) |
| `Talent_Sor_Vortex` | 3 | ArcaneBolt | `UC_ArcaneCircleTier3_Reached` | Paralyzing vortex (source lore: "Magias proibidas") — data only |
| `Talent_Sor_Frenzy` | 3 | ArcaneBolt | `UC_ArcaneCircleTier3_Reached` | Enrages targets in an area — data only |
| `Talent_Sor_ForgottenArmor` | 4 | Vortex | — | Crystal armor, damage reduction — data only |
| `Talent_Sor_Inferno` | 5 | ForgottenArmor | `UC_ForbiddenTome_Found` | Max-level forbidden spell — data only |
| `Talent_Sor_MeteorOfAslir` | 5 | ForgottenArmor | `UC_ForbiddenTome_Found` | Area impact meteor — data only |

### `Tree_Rogue`
| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Rog_TwinFang` | 1 | — | — | Quick paired dagger strikes (the Rogue's basic attack) |
| `Talent_Rog_ShadowStep` | 1 | — | — | Short dash with brief stealth |
| `Talent_Rog_Backstab` | 2 | ShadowStep | — | Melee strikes from behind deal +75% damage |
| `Talent_Rog_PoisonBlade` | 3 | Backstab | — | Melee hits poison (3 dmg/s for 4 s, up to 3 stacks) |

### `Tree_ShadowPath` (shared talent, outside the class trees)
| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Shared_ShadowMantle` | Special | — | `UC_EricAudience_Complete` | Marks the player as a candidate to succeed the Shadow God; grants a light passive resistance to darkness damage. Available to any class — the mechanical hook for the main golden path. |

## Unlock conditions (`UnlockConditionID`)
| UnlockConditionID | Type | Target | Description |
|---|---|---|---|
| `UC_BeastHunt_Complete` | QuestComplete | `Quest_BeastHunt` | Complete the beast-hunt quest |
| `UC_FaithTrial_Complete` | QuestComplete | `Quest_FaithTrial` | Complete the Cleric's trial of faith |
| `UC_ArcaneCircleTier3_Reached` | LevelReached | — (RequiredLevel=10) | Reach character level 10 |
| `UC_ForbiddenTome_Found` | WorldEventComplete | `Event_ForbiddenTomeFound` | Find the forbidden-magic tome in the world |
| `UC_EricAudience_Complete` | QuestComplete | `Quest_EricAudience` | Gain an audience with King Eric and learn of his curse |
| `UC_SailorsTrial_Complete` | QuestComplete | `Quest_Sai_Trial` | Pass the Sailors' Guild's trial |
| `UC_GaleportDefended` | QuestComplete | `Quest_GP_Defended` | Defend Galeport against Captain Vex |

## Starting items (`ItemID`) and shop (`Shop_Vale_General`)
| ItemID | Type | Restricted to | Price |
|---|---|---|---|
| `Item_ShortSword` | Weapon | — | 25 |
| `Item_Longsword` | Weapon | `Class_Warrior` | 60 |
| `Item_KiteShield` | Weapon (offhand) | `Class_Warrior` | 50 |
| `Item_Buckler` | Weapon (offhand) | `Class_Cleric` | 30 |
| `Item_ClericMace` | Weapon | `Class_Cleric` | 55 |
| `Item_HolySymbol` | Armor (accessory) | `Class_Cleric` | 40 |
| `Item_ApprenticeStaff` | Weapon | `Class_Sorcerer` | 55 |
| `Item_SpellbookTome` | Armor (accessory) | `Class_Sorcerer` | 45 |
| `Item_RogueDaggers` | Weapon | `Class_Rogue` | 45 |
| `Item_LeatherArmor` | Armor | — | 30 |
| `Item_ChainmailArmor` | Armor | `Class_Warrior`,`Class_Cleric` | 70 |
| `Item_ClothArmor` | Armor | `Class_Sorcerer`,`Class_Rogue` | 25 |
| `Item_HealingPotion` | Consumable | — | 10 |
| `Item_StaminaTonic` | Consumable | — | 8 |
| `Item_Cutlass` | Weapon | `Class_Sailor`,`Class_Captain` | 50 |
| `Item_FlintlockPistol` | Weapon (offhand) | `Class_Sailor`,`Class_Captain` | 45 |
| `Item_SailorsJacket` | Armor | `Class_Sailor`,`Class_Captain` | 35 |
| `Item_CaptainsGreatcoat` | Armor | `Class_Captain` | (promotion) |
| `Item_AetherCharm` | Armor (accessory) | — | 60 (`Shop_Galeport_Chandlery`) |

Galeport's chandlery (`Shop_Galeport_Chandlery`) sells potions, tonics, the Sailor's kit, aether charms, leather armour and short swords.

### Item effect and shop columns (`DT_Items.csv`, `DT_Shop_Starting.csv`)
New gear and consumables are data rows, not one native effect class per item
(`Source/ShadowGods/Public/Items/ShadowGodsItemEffects.h`):

| Column | Values | Meaning |
|---|---|---|
| `EquipStats` | `Stat=Value;Stat=Value` | Bonuses while the item is worn, applied through the one generic effect `UGE_Item_Stats`. Stats are spelled as the attribute set's (case matters): `MaxHealth`, `MaxStamina`, `MaxPoise`, `MaxMana`, `AttackPower`, `Defense`, `MoveSpeedMultiplier`. Example: `AttackPower=4;MaxPoise=5`. A wearable needs an `EquipEffect` or `EquipStats`; an item with both gets both. Empty for everything else. |
| `UseEffect` | `None`, `Heal`, `Restore`, `Buff`, `HealOverTime` | What using a `Consumable` from the consumable slot (C; V picks the next) does. `None` for every other item, and for `Item_HealingPotion` and `Item_StaminaTonic`, which keep their own keys (F, G). |
| `UseStats` | `Name=Value;...` | The use's numbers. `Heal`: `Health=<fraction of max>`, or empty for the difficulty's potion strength. `Restore`: fractions of the maximum of `Health`, `Stamina`, `Mana` and `Poise` (`Mana=0.4`). `Buff`: flat bonuses written like `EquipStats` (`MaxPoise=20;Defense=-2`). `HealOverTime`: `Health=<fraction of max>`, restored evenly once a second. Fractions are in (0, 1]. |
| `UseDurationSeconds` | number | How long a `Buff` or `HealOverTime` lasts; `0` for every other row. |
| `RequiredWorldEvent` (shops) | a world event tag, or empty | The row is sold only while that world event is set (`AShadowGodsGameState::WorldStateTags`); empty means always. |

The proposed kingdom consumables (`items-and-economy.md`) as rows:

| ItemID | `UseEffect` | `UseStats` | `UseDurationSeconds` |
|---|---|---|---|
| `Item_VentSalts` | `Buff` | `MaxPoise=20` | 30 |
| `Item_Slagcake` | `HealOverTime` | `Health=0.15` | 10 |
| `Item_DreamTea` | `Restore` | `Mana=0.4` | 0 (its halved Dreamwrack drain is `NewEffect`'s advanced part) |
| `Item_RainTea`, `Item_SaltwortPoultice` | `HealOverTime` | `Health=0.3` | 10 |
| `Item_ReckoningGin` | `Buff` | `MaxPoise=20;Defense=-2` | 60 |
| `Item_EmberDraught` | `Buff` | `AttackPower=3` | 30 |
| `Item_DilutedDrop` | `Buff` | `MaxHealth=25` | 120 |

`ShadowGods.Data.CrossReferencesExist` checks every cell: stats spelled right and given once,
`EquipStats` only on wearables, use columns only on consumables, a duration exactly when the use
is timed, and registered tags in `RequiredWorldEvent`.

## Ships (`ItemType` `Vessel`) and the shipyard (`Shop_Galeport_Shipyard`)
| ItemID | Class | Restricted to | Price |
|---|---|---|---|
| `Vessel_Petrel` | Petrel-class Aether Skiff | — | 450 |
| `Vessel_Tern` | Tern-class Courier Cutter | — | 900 |
| `Vessel_Kittiwake` | Kittiwake-class Passenger Packet | — | 1500 |
| `Vessel_Cormorant` | Cormorant-class Merchant Lugger | — | 2400 |
| `Vessel_Skua` | Skua-class Frigate | `Class_Captain` | 3800 |
| `Vessel_Albatross` | Albatross-class Heavy Galleon | `Class_Captain` | 5500 |
| `Vessel_WrensLantern` | Wren's Lantern (a Tern-class cutter) | — | not sold; `Quest_Cap_FirstCommand`'s reward |

Captains pay 25% less for ships. Class facts (length, crew, lines, kit mesh `SM_Airship_<Class>`) are
in `Source/ShadowGods/Public/Items/ShadowGodsVessels.h`; see `items-and-economy.md`, "Ships".

## Moorings (landing points of interest, `UShadowGodsVoyageSubsystem`)
| Landing | Mooring | Keeper (`QuestNpcID`) |
|---|---|---|
| `POI_GaleportFerry` | Galeport's Grand Pier | `npc_ferry_galeport` (Ferrymistress Wren; ferry to `POI_FerryVale`) |
| `POI_FerryVale` | Millhaven's mooring mast | `npc_ferry_vale` (Ferrymaster Hob; ferry to `POI_GaleportFerry`) |
| `POI_DuskwatchMast` | the Duskwatch mast | `npc_dockhand_duskwatch` (Dockhand Tamsin Rook) |
| `POI_AshgraveMast` | the Ashgrave mast | `npc_dockhand_ashgrave` (Dockhand Ezra Fell) |

A player charts a mooring by talking to its keeper, arriving there or walking up to it
(`AShadowGodsPlayerState::DiscoveredMoorings`); a ship owner sails to the charted ones.

## Continents (`ContinentID`) — the world of Tera
| ContinentID | Name | Status | Summary |
|---|---|---|---|
| `Continent_Valcrest` | Valcrest Reach | **Playable (vertical slice)** | The last free human kingdom, King Eric's domain; playable region: Emberfall Vale, a rural borderland near the capital, Corvane Keep. |
| `Continent_Duskmere` | Duskmere | Stub | Haunted moors and swamps, an old domain tied to the Shadow God; undead. |
| `Continent_Ashveil` | Ashveil Peaks | Designed (not built) | The dwarven kingdom of the elective Anvil-Throne: volcanic peaks, forge-cities, the capital Ballast round the Nail of a chained god (`continents/continent-03-ashveil.md`). |
| `Continent_Thistlewind` | Thistlewind Isles | Designed (not built) | The elven kingdom of the Listener's Crown: a jungle archipelago and the capital Hush in the eye of a permanent storm; halflings by the Thistle Accord (`continents/continent-04-thistlewind.md`). |
| `Continent_Kharsad` | Kharsad Dunes | Stub | Deserts, Beastkin tribes, and forbidden-magic cultists. |
| `Continent_Tidemarch` | Tidemarch | Designed (not built) | The human kingdom that paid the gods: tidal flats and polders, the capital Moonhythe below the sea inside a ring-dyke (`continents/continent-06-tidemarch.md`). |
| `Continent_Sunwound` | The Sunwound | Designed (not built) | The Dragon kingdom of the god-dragon Arkhmuth, on the rim of the glowing wound that killed Tera; the capital Gildmaw (`continents/continent-07-sunwound.md`). |
| `Continent_Proving` | The Proving | Test site only (not on the travel map) | A small island far out, for site, voyage and far-from-origin tests (`Game/Docs/kingdoms-implementation-plan.md`, section 1). Respawn point `POI_ProvingShrine`. |

`DT_Continents.csv`'s rows also say where each continent's content lives and where it sits:

| ContinentID | `DataFolder` (parts in `Content/Data/Continents/<DataFolder>/`, tags in `Config/Tags/<DataFolder>.ini`) | `SiteOrigin` (km; UE +X north, +Y east) | `DefaultRespawnID` |
|---|---|---|---|
| `Continent_Valcrest` | `WorldThread` (Valcrest's own rows are the base CSVs; its folder holds the world thread) | (0, 0) | `POI_MillhavenShrine` |
| `Continent_Ashveil` | `Ashveil` | (+150, +150) | `POI_BallastHallOfHours` |
| `Continent_Tidemarch` | `Tidemarch` | (+40, −250) | `POI_MoonhytheSettlingBench` |
| `Continent_Thistlewind` | `Thistlewind` | (−150, −150) | `POI_HushEchoWell` |
| `Continent_Sunwound` | `Sunwound` | (0, +280) | `POI_GildmawShineAltar` |
| `Continent_Proving` | `Proving` | (−300, 0) | `POI_ProvingShrine` |

Duskmere and Kharsad have no folder and no site. The row order is the merge order of the parts,
so the quests play in the order Valcrest, the world thread, Ashveil, Tidemarch, Thistlewind, the
Sunwound (and the Proving site's test rows last).

## Sky-lanes (`LaneID`, `Content/Data/DT_Lanes.csv`)
One row per direction of a lane in `world-map.md`, "Sky-lanes". `MinVesselRank` is the smallest
vessel class that may fly it in the player's own ship (Petrel 0, Tern 1, Kittiwake 2, Cormorant 3,
Skua 4, Albatross 5; 99: none, only the key item); a passage needs no ship. The voyage menu reads
the table once continents are playable (`needs: ContinentVoyage`).

| LaneID | Lane | From → to | Passage | Opened by | Own ship |
|---|---|---|---|---|---|
| `Lane_Westering` | The Westering | `POI_GaleportLanes` → `POI_MoonhytheMooringMills` | the Dutiful | `Quest_WM_LongLanes` | Tern and larger |
| `Lane_TideLane` | The Tide Lane | `POI_MoonhytheMooringMills` → `POI_GaleportLanes` | the Dutiful | `Quest_WM_LongLanes` | Tern and larger |
| `Lane_AshRoad_ToBallast`, `Lane_AshRoad_ToGaleport` | The Ash Road | Galeport ⇄ `POI_BallastMouthPiers` | the Cinder Swift | `Quest_WM_LongLanes` | Tern and larger |
| `Lane_ThistleGales_ToHush`, `Lane_ThistleGales_ToGaleport` | The Thistle Gales | Galeport ⇄ `POI_HushStormwardQuay` | the Lantern Gale | `Quest_WM_LongLanes` | Kittiwake and larger, or `Item_WayfindersCharm` |
| `Lane_Inflow` | The Inflow | `POI_GaleportLanes` → `POI_GildmawSupplicantsLedge` | the Hesper | `Quest_WM_FourthLetter` | Skua and larger, or `Item_ToothToken` |
| `Lane_Outflow` | The Outflow | `POI_GildmawSupplicantsLedge` → `POI_GaleportLanes` | the Hesper | `Quest_WM_FourthLetter` | Skua and larger, or `Item_ToothToken` |
| `Lane_LongGale_ToHush`, `Lane_LongGale_ToMoonhythe` | The Long Gale | Moonhythe ⇄ Hush | — | both landings charted | Kittiwake and larger, or `Item_WayfindersCharm` |
| `Lane_RimLane_ToGildmaw`, `Lane_RimLane_ToBallast` | The Rim Lane | Ballast ⇄ Gildmaw | — | both landings charted | only with `Item_ToothToken` |

The Dry Lane to Kharsad is closed in this plan and has no row.

## Enemies (`EnemyID`, vertical-slice bestiary)
| EnemyID | Archetype | Continent | Lore note |
|---|---|---|---|
| `Enemy_Undead_Wight` | Undead, slow, high poise | Valcrest (incursion) | Remnants of the last war against the gods |
| `Enemy_Beastkin_Alpha` | Elite with phase transition (~50% HP) | Valcrest | In-fiction origin of the player's `Talent_War_BeastformShift` |
| `Enemy_Cultist_Warlock` | Ranged caster | Valcrest | Practitioner of forbidden magic (source: "Magias proibidas") |
| `Enemy_Barrow_Warden` | Boss: armoured Wight captain | Valcrest (Ashgrave Barrow) | The dead captain at the bottom of Ashgrave Barrow, still wearing Antiga Alexandria's sigil |
| `Enemy_SkyPirate`, `Enemy_PirateGunner`, `Enemy_Smuggler`, `Enemy_AetherWraith`, `Enemy_Duelist`, `Enemy_PirateLord` | See `bestiary.md`, "Galeport's foes" | Valcrest (Galeport) | Captain Vex's raiders, their smugglers, the spoiled aether, the tavern's champion |

**Yield** (`needs: Yield`). An archetype with `YieldHealthFraction` above 0 (e.g. 0.6 for
`Enemy_ArkhmuthCrowned`, 0.25 for `Enemy_KindledDuelist`) stops at that fraction of its health
instead of dying: it says its `YieldLine`, turns neutral (tag `State.Yielded`), walks home and
counts as killed for experience, gold and `KillEnemyType` / `KillEncounter` quests. A player's
death leaves a yielded enemy as it is; one that has not yielded resets as usual. The boss bar
shows a gold notch at the yield point.

## Quests (`QuestID`, `Content/Data/DT_Quests.csv`)
Every QuestID is also a registered gameplay tag (`Config/DefaultGameplayTags.ini` for Valcrest,
`Config/Tags/<DataFolder>.ini` for a continent's part), so `QuestComplete` unlock conditions can
test it. Valcrest's quests are in `DT_Quests.csv`; every other continent's are in its part,
`Content/Data/Continents/<DataFolder>/Quests.csv`, merged after them in `DT_Continents` order.

Columns beyond one objective per row (`FST_QuestDefinition`):

| Column | Meaning |
|---|---|
| `PrerequisiteQuestIDs` | All of these must be complete |
| `AnyPrerequisiteQuestIDs` | AnyOf: when not empty, at least one of these must be complete too (`Quest_WM_FourCrowns`: sworn or bitten) |
| `ExclusiveWithQuestIDs` | Choice: completing this quest closes these, and completing any of them closes this one. Written on every member of the group (symmetric) |
| `ClosesQuestIDs` | One-way: completing this quest closes these, but completing them closes nothing (`Quest_AV_Weighing` closes the Voice rows the player never took) |
| `ObjectiveTimeLimitSeconds` | Timer: seconds to finish once active, 0 for none. Reserved: not enforced until P1-F (`needs: Timer`) |

A closed quest (`EShadowGodsQuestState::Closed`) never activates and is never tracked; it counts
as done for "every required quest is complete", but not as a prerequisite, so a locked quest that
needs it (or whose any-of list is all closed) closes too: the branch behind the choice not taken.
Choices are per player; the world events they set are global, so in co-op the first player's
choice decides a world variant. Two exclusive quests handed in to the same NPC cannot be chosen
between (talking completes the first in table order): give each option its own NPC or fixture.
`ObjectiveType` `EscortNpc` exists in code but is reserved for P1-F (`needs: Escort`); no row may
use it yet.

| QuestID | Objective | Requires | Notes |
|---|---|---|---|
| `Quest_HeraldSummons` | Talk to `npc_eric_herald` | — | Opening quest |
| `Quest_SunkenField` | Kill the 3 Wights of `Encounter_SunkenField` | HeraldSummons | |
| `Quest_BeastHunt` | Kill `Enemy_Beastkin_Alpha` | HeraldSummons | Opens `UC_BeastHunt_Complete` |
| `Quest_AshgraveBarrow` | Kill `Enemy_Barrow_Warden` | SunkenField | |
| `Quest_DuskwatchTower` | Kill the 2 cultists of `Encounter_Duskwatch` | HeraldSummons | Side quest; sets `Event_ForbiddenTomeFound` |
| `Quest_FaithTrial` | Pray at `npc_millhaven_shrine` | SunkenField | Side quest, Cleric only; opens `UC_FaithTrial_Complete` |
| `Quest_EricAudience` | Talk to `npc_eric_herald` | BeastHunt, AshgraveBarrow | Ends the vertical slice; grants `Talent_Shared_ShadowMantle`, sets `World.Eric.Cursed` |
| `Quest_GaleportPassage`, `Quest_GaleportWelcome` | Take the ferry (`npc_ferry_vale`); meet the mayor | HeraldSummons | Open Galeport's side storylines |
| `Quest_GP_*` (24 quests) | Galeport's twelve side storylines | GaleportWelcome | See `continents/continent-01-valcrest.md`; `Quest_GP_BeaconLens` sets `Event_GaleportBeaconLit`, `Quest_GP_Defended` sets `Event_GaleportDefended` |
| `Quest_Sai_SignOn` … `Quest_Sai_Commission` | The Sailors' Guild's chain | GaleportPassage | `Class_Sailor` only; the commission's `RewardClassID` promotes to `Class_Captain` |
| `Quest_Cap_FirstCommand` | Talk to `npc_galeport_shipwright` | Sai_Commission | `Class_Captain` only; grants `Talent_Cap_CaptainsPresence` and the ship `Vessel_WrensLantern`, sets `Event_FirstCommand` |

Kill objectives also count kills made before the quest opened (`AShadowGodsPlayerState::KillCredits`): enemies never respawn, so the Sailor's hunt for Vex completes at once if she already fell to the side storyline.

## Time of day and weather (`EShadowGodsDayPhase`, `EShadowGodsWeather`)
Runtime world state, not DataTable rows: the server's `AShadowGodsGameState` owns the clock and the weather (`Game/Docs/playing-and-testing.md`, "Time of day and weather"). The names below are what the HUD shows and what `-SGWeather=` and `sg.Weather` accept.

| Day phase | Hours |
|---|---|
| `Dawn` | 05:30-07:30 (sunrise 06:30) |
| `Morning` | 07:30-11:30 |
| `Noon` | 11:30-13:30 (the sun culminates at 12:30) |
| `Afternoon` | 13:30-17:30 |
| `Dusk` | 17:30-19:30 (sunset 18:30) |
| `Night` | 19:30-05:30 |

| Weather | Look |
|---|---|
| `Clear` | Scattered fair-weather clouds |
| `Cloudy` | Broken cumulus |
| `Overcast` | Low grey cover, the sun hidden |
| `Fog` | Ground fog, likeliest around dawn |
| `Rain` | Overcast, rain, wet surfaces |
| `Storm` | Dark towering cloud, heavy wind-driven rain, lightning |

## LLM-driven NPCs (Control Plane, `npcs.origin='authored'`)
| NPC id | Name | Role |
|---|---|---|
| `npc_eric_herald` | Eric's Herald | Authored NPC in the playable region; entry point to the main plot, references Eric's curse and the eclipse without revealing everything at once; used to validate the end-to-end LLM pipeline. |
| `npc_millhaven_trader` | Millhaven Trader | Millhaven's vendor (`Shop_Vale_General`); trades rumours about the Sunken Field, Thornhollow Wood, Duskwatch Tower and Ashgrave Barrow, but knows nothing certain about the king or the eclipse. Never quotes prices (the shop UI does). |
| `npc_galeport_mayor` | Mayor Ottilie Vane | Galeport's mayor at the Wind Hall; hires strangers against the pirates and smugglers. |
| `npc_galeport_harbormaster` | Harbormaster Brannoc Thale | Runs the piers; trains the Guild's new hands. |
| `npc_galeport_commodore` | Commodore Isra Calloway | The Sailors' Guild; the Sailor's road to Captain. |
| `npc_galeport_alchemist` | Master Alchemist Fen Aurel | The Aether Works; speaks of aether's effects, never its recipes. |
| `npc_galeport_chandler` | Chandler Lisbet Mott | Galeport's vendor (`Shop_Galeport_Chandlery`); never quotes prices. |
| `npc_galeport_shipbroker` | Shipbroker Oswin Larke | Sells ships at the shipyard (`Shop_Galeport_Shipyard`), across the lane from Shipwright Kael; knows each class's patter; never quotes prices. |

Galeport's other people (ferry masters, shipwright, lamplighter, cartographer, innkeeper, tollwarden) and the dockhands at the Vale's masts (`npc_dockhand_duskwatch`, `npc_dockhand_ashgrave`) speak authored lines only.

The four kingdoms' people (`npc_ashveil_*`, `npc_thistlewind_*`, `npc_tidemarch_*`, `npc_sunwound_*`) each have a persona paragraph in their kingdom's page, written to the shape of the Galeport seeds in `ControlPlane/src/services/db/index.ts` (a shared `<CAPITAL>_SETTING` block per capital), ready to seed as `authored` NPCs when the kingdom is built. Their IDs are listed under "Proposed IDs" below.

## Proposed IDs: the four kingdoms (design phase)

The IDs below are introduced by `world-map.md` and the four kingdom pages. Apart from the
continents' and lanes' rows above, none has a DataTable row, gameplay tag or Control Plane seed
yet; they are recorded here first, as this dictionary requires, so implementation can start from
one list (`Tools/validate_data.py` reports a reference to one of them as "pending" rather than as an
error until it is built). When a quest is built, it goes in its continent's
`Content/Data/Continents/<DataFolder>/Quests.csv` and its QuestID becomes a gameplay tag in
`Config/Tags/<DataFolder>.ini`. Rows marked `needs:` depend on a feature listed in `world-map.md`,
"Features the plan needs".

### The world thread and Galeport's long lanes (`world-map.md`)

| ID | Kind | Notes |
|---|---|---|
| `Continent_Tidemarch` | ContinentID | Travel map (0.08, 0.40); `DT_Continents` row |
| `Continent_Sunwound` | ContinentID | Travel map (0.94, 0.45); `DT_Continents` row |
| `npc_galeport_lanesmaster` | NPC (Ferry) | Lanesmaster Imre Dask at the head of Galeport's Grand Pier; offers passage to the other continents (`needs: ContinentVoyage`); authored lines only |
| `POI_GaleportLanes` | Point of interest, landing | The long-lane berth at the Grand Pier's head |
| `Event_WM_FourCrownsAnswered` | World event | Set by `Quest_WM_FourCrowns`; opens the road to Duskmere (future) |

| QuestID | Objective | Requires | Notes |
|---|---|---|---|
| `Quest_WM_KingsLetters` | Talk to `npc_eric_herald` | `Quest_EricAudience` | Eric's four letters |
| `Quest_WM_LongLanes` | Talk to `npc_galeport_lanesmaster` | `Quest_WM_KingsLetters` | Opens passage to Ashveil, Tidemarch and Thistlewind |
| `Quest_WM_FourthLetter` | Talk to `npc_eric_herald` | `Quest_AV_Weighing`, `Quest_TW_NinthVoice`, `Quest_TM_TheClause` | Opens passage to the Sunwound |
| `Quest_WM_FourCrowns` | Talk to `npc_eric_herald` | `Quest_SW_Sworn` or `Quest_SW_KingsBite` (`needs: AnyOf`) | Sets `Event_WM_FourCrownsAnswered` |

Landings, one per kingdom (keepers with `EShadowGodsNpcRole::Ferry`): `POI_BallastMouthPiers`
(`npc_ashveil_railmaster`), `POI_HushStormwardQuay` (`npc_thistlewind_quaymistress`),
`POI_MoonhytheMooringMills` (`npc_tidemarch_lockmaster`), `POI_GildmawSupplicantsLedge`
(`npc_sunwound_scenter`). The Guild's packets (the Cinder Swift, the Dutiful, the Lantern Gale,
the Hesper) are names on the Lanesmaster's menu, not items.

Art blueprint keys (proposals for `Game/Tools/shadow-god-design-engine/blueprint/`, sketched in
each kingdom's "Art direction"): regions `ballast`, `ashveil_wilds`, `hush`,
`thistlewind_wilds`, `moonhythe`, `tidemarch_flats`, `gildmaw`, `sunwound_wilds`; lighting moods
`forge`, `storm_eye`, `many_moons`, `underlit`.

Shared talents and trees (detail in `classes-and-talents.md`, "The four kingdoms"):
`Talent_Shared_FetterKey`, `Talent_Shared_UmbralSight`, `Talent_Shared_ArbitersDue`,
`Talent_Shared_Unbowed` (all `Tree_ShadowPath` except Unbowed, which stands alone), and
`Tree_Dragonsworn`.

### Ashveil Peaks (`Continent_Ashveil`)

The dwarven kingdom (`continents/continent-03-ashveil.md`). Status: designed, not built. None of
these IDs is in the DataTables yet. Quest prefix `Quest_AV_` (Runesmith chain `Quest_Run_`),
encounters `Encounter_AV_`, events `Event_AV_`, conditions `UC_AV_`, shops `Shop_Ballast_`.

#### Points of interest and moorings

| POI | Place | Notes |
|---|---|---|
| `POI_BallastMouthPiers` | The Mouth Piers on the Kettle's outer rim | **Mooring** (landing for passage and own ships); keeper `npc_ashveil_railmaster` (Ferry role; `needs: ContinentVoyage`) |
| `POI_BallastWeighGate` | The Weigh-Gate | Arrival; `Quest_AV_Weighed` |
| `POI_BallastLiftBrakes` | The Brake Gallery under the Weigh-Gate | Puzzle room |
| `POI_BallastBellowsTier` | Bellows Tier (-60 m) | Torsk's gantry; Nesso's stall |
| `POI_BallastEngineHall` | The Fourth Engine, Bellows Tier | Osk's hall; the shift-roster |
| `POI_BallastProvingYard` | The proving yard, Bellows Tier | Runesmith trial |
| `POI_BallastAssayHall` | The Assay Hall, Guild Tier (-120 m) | Halga; bounties |
| `POI_BallastAssayAnnex` | The Assay Hall's annex | The Tidemarch factor's counting-room |
| `POI_BallastScaleMarket` | The Scale-Market, Guild Tier | Ulfa's and Bodra's shops |
| `POI_BallastPan` | The Pan, Guild Tier | Duelling ground |
| `POI_BallastCounterpoise` | The Counterpoise (rides the Nail) | Throne-hall; the Scalekeeper |
| `POI_BallastLongTable` | The Long Table, Hearth Tier (-180 m) | Ulka |
| `POI_BallastHallOfHours` | The Hall of Hours, Hearth Tier | **Rest point and respawn** (`npc_ashveil_shrine`) |
| `POI_BallastSump` | The Sump's gauge wall (-300 m) | Brakka; the Nail gauge |
| `POI_BallastPatternVault` | The Pattern Vault, the Sump | Gessa |
| `POI_BallastSprings` | The Sump's hot springs | Mirrun's eggs |
| `POI_BallastSlagside` | Slagside, the Kettle's south flank | Mirrun, Nim; soup-rail terminus |
| `POI_AshveilSlagChannel` | The slag channels below Slagside | Slag Wyrm arena |
| `POI_AshveilVentHalls` | The Vent Halls, the Second Lung | Clocked saboteurs |
| `POI_AshveilBleedingGallery` | The Bleeding Gallery, the Lungs | Veinglass fetch |
| `POI_AshveilDeepVein` | The Deep Vein, the Lungs | Runesmith's own glass |
| `POI_AshveilCollapsedGallery` | The collapsed gallery under the Second Lung | Kettil Vent's body |
| `POI_AshveilBench` | The Bench plateau | The approach to the forge |
| `POI_AshveilBenchForge` | The Foreman's anvil, the Bench | Boss arena (`Enemy_ForemansHand`) |
| `POI_AshveilRailCamp` | The Ashfields rail camp | Ash-Blind |
| `POI_AshveilPumiceQuay` | Pumice Quay, the Cinder Coast | Sea harbour (sea arrivals, not an airship mooring); the factor's crates |

#### NPCs

| NPC id | Name | NpcRole | Role |
|---|---|---|---|
| `npc_ashveil_scalekeeper` | Scalekeeper Oddny Plumb | Storyteller | Ruler during the interregnum; the Counterpoise |
| `npc_ashveil_assaymistress` | Guild-mistress Halga Assay | Storyteller | Candidate; Assay guild; bounties |
| `npc_ashveil_forgemaster` | Forgemaster Torsk Bellows | Storyteller | Candidate; Bellows guild |
| `npc_ashveil_deposedking` | Mirrun, once-King | Storyteller | The lightened king; Eric's friend |
| `npc_ashveil_runemistress` | Runemistress Gessa Runecut | Storyteller | Runesmith trainer; Pattern Vault |
| `npc_ashveil_ventwarden` | Vent-Warden Brakka Vent | Storyteller | Quest giver; the gauges |
| `npc_ashveil_railmaster` | Railmaster Dovrik Rail | Ferry | Harbour master; keeper of `POI_BallastMouthPiers` |
| `npc_ashveil_weaponsmith` | Ulfa Smelt | Vendor | `Shop_Ballast_Arms` |
| `npc_ashveil_armourer` | Bodra Smelt | Vendor | `Shop_Ballast_Armour`; the Pan wager |
| `npc_ashveil_alchemist` | Nesso Ivaine | Vendor | `Shop_Ballast_Alchemy`; elven exile, veinglass buyer |
| `npc_ashveil_hearthmother` | Ulka Hearth | Storyteller | Hearth guild; dark-horse candidate |
| `npc_ashveil_chiefengineer` | Chief Engineer Osk Bellows | Storyteller | Secretly the Clocked's Shift-Caller (replaced by `Encounter_AV_ShiftCaller` once `Event_AV_ShiftRosterRead` is set) |
| `npc_ashveil_slagspeaker` | Nim Without | Storyteller | The Light-Load |
| `npc_ashveil_weighclerk` | Clerk Tibb Assay | Storyteller | Arrival at the Weigh-Gate |
| `npc_ashveil_tidemarchfactor` | Factor Joris Quill | Storyteller | Tidemarch's Ledger factor |
| `npc_ashveil_soupcook` | Pim Hearth | Storyteller | Escorted cook (`needs: Escort`) |
| `npc_ashveil_shrine` | The Hall of Hours | Shrine | Rest point (`POI_BallastHallOfHours`) |
| `npc_ashveil_nailgauge` | The Nail gauge | Fixture | `Quest_AV_HummingNail` |
| `npc_ashveil_shiftroster` | The Fourth Engine's shift-roster | Fixture | `Quest_AV_ShiftRoster` |
| `npc_ashveil_brakelever_hearth`, `npc_ashveil_brakelever_guild`, `npc_ashveil_brakelever_bellows` | Brake levers | Fixture | The puzzle's real levers |
| `npc_ashveil_brakelever_mouth`, `npc_ashveil_brakelever_sump` | Brake levers | Fixture | Decoys (no quest targets them) |

LLM personas for the fifteen named NPCs are in the continent document ("People of Ballast",
`BALLAST_SETTING`); the escort cook and the fixtures speak authored lines only.

#### Quests

Main thread: `Quest_AV_Weighed` to `Quest_AV_Weighing` (`bOptional=False`); everything else is side
content (`bOptional=True`).

| QuestID | Objective | Requires | Notes |
|---|---|---|---|
| `Quest_AV_Weighed` | Talk to `npc_ashveil_weighclerk` (`POI_BallastWeighGate`) | `Quest_WM_LongLanes` | Main 1; opens Ashveil |
| `Quest_AV_LetterToTheScale` | Talk to `npc_ashveil_scalekeeper` (`POI_BallastCounterpoise`) | `Quest_AV_Weighed` | Main 2; Eric's letter |
| `Quest_AV_LightenedKing` | Talk to `npc_ashveil_deposedking` (`POI_BallastSlagside`) | `Quest_AV_LetterToTheScale` | Main 3; the blood-quench |
| `Quest_AV_HummingNail` | Talk to `npc_ashveil_nailgauge` (`POI_BallastSump`) | `Quest_AV_LightenedKing` | Main 4 |
| `Quest_AV_ForemansHand` | Kill `Enemy_ForemansHand` (`POI_AshveilBenchForge`) | `Quest_AV_HummingNail` | Main 5; boss |
| `Quest_AV_Weighing` | Talk to `npc_ashveil_scalekeeper` (`POI_BallastCounterpoise`) | `Quest_AV_ForemansHand` | Main 6; grants `Talent_Shared_FetterKey`; sets `Event_AV_FettersRekeyable`; monarch line `needs: WorldVariant` |
| `Quest_AV_VoiceHalga` | Talk to `npc_ashveil_assaymistress` (`POI_BallastAssayHall`) | `Quest_AV_LetterToTheScale` | Faction choice, `needs: Choice`; sets `Event_AV_KingHalga` |
| `Quest_AV_VoiceTorsk` | Talk to `npc_ashveil_forgemaster` (`POI_BallastBellowsTier`) | `Quest_AV_LetterToTheScale` | Faction choice, `needs: Choice`; sets `Event_AV_KingTorsk` |
| `Quest_AV_VoiceUlka` | Talk to `npc_ashveil_hearthmother` (`POI_BallastLongTable`) | `Quest_AV_LetterToTheScale` | Faction choice, `needs: Choice`; sets `Event_AV_KingUlka` |
| `Quest_AV_ShiftTags` | Talk to `npc_ashveil_ventwarden` (`POI_BallastSump`) | `Quest_AV_LetterToTheScale` |  |
| `Quest_AV_ShiftVentHalls` | Kill the 3 of `Encounter_AV_ClockedShift` (`POI_AshveilVentHalls`) | `Quest_AV_ShiftTags` |  |
| `Quest_AV_ShiftRoster` | Talk to `npc_ashveil_shiftroster` (`POI_BallastEngineHall`) | `Quest_AV_ShiftVentHalls` | Sets `Event_AV_ShiftRosterRead` |
| `Quest_AV_ShiftCaller` | Kill the 3 of `Encounter_AV_ShiftCaller` (`POI_BallastEngineHall`) | `Quest_AV_ShiftRoster` | Osk fights as the Shift-Caller (`needs: WorldVariant`); counts the encounter, so the Bench's Shift-Caller never stands in for him |
| `Quest_AV_ShiftReport` | Talk to `npc_ashveil_forgemaster` (`POI_BallastBellowsTier`) | `Quest_AV_ShiftCaller` | Sets `Event_AV_ClockedExposed` |
| `Quest_AV_PanWager` | Talk to `npc_ashveil_armourer` (`POI_BallastScaleMarket`) | `Quest_AV_Weighed` |  |
| `Quest_AV_PanFight` | Kill `Enemy_PanChampion` (`POI_BallastPan`) | `Quest_AV_PanWager` | Duel; `needs: Yield` (optional) |
| `Quest_AV_PanPrize` | Talk to `npc_ashveil_armourer` (`POI_BallastScaleMarket`) | `Quest_AV_PanFight` | Rewards `Item_AshMask` |
| `Quest_AV_VeinglassOrder` | Talk to `npc_ashveil_runemistress` (`POI_BallastPatternVault`) | `Quest_AV_Weighed` |  |
| `Quest_AV_VeinglassGallery` | Reach `POI_AshveilBleedingGallery` | `Quest_AV_VeinglassOrder` |  |
| `Quest_AV_VeinglassGessa` | Talk to `npc_ashveil_runemistress` (`POI_BallastPatternVault`) | `Quest_AV_VeinglassGallery` | `needs: Choice` with VeinglassNesso |
| `Quest_AV_VeinglassNesso` | Talk to `npc_ashveil_alchemist` (`POI_BallastBellowsTier`) | `Quest_AV_VeinglassGallery` | `needs: Choice` with VeinglassGessa |
| `Quest_AV_AshBlindCall` | Talk to `npc_ashveil_railmaster` (`POI_BallastMouthPiers`) | `Quest_AV_Weighed` |  |
| `Quest_AV_AshBlind` | Kill the 4 of `Encounter_AV_AshBlind` (`POI_AshveilRailCamp`) | `Quest_AV_AshBlindCall` |  |
| `Quest_AV_AshBlindHome` | Talk to `npc_ashveil_railmaster` (`POI_BallastMouthPiers`) | `Quest_AV_AshBlind` |  |
| `Quest_AV_SoupRail` | Talk to `npc_ashveil_hearthmother` (`POI_BallastLongTable`) | `Quest_AV_Weighed` |  |
| `Quest_AV_SoupRailRide` | Kill the 3 of `Encounter_AV_SoupRail` (`POI_BallastSlagside`) | `Quest_AV_SoupRail` | `needs: Escort` (Pim Hearth) |
| `Quest_AV_SoupRailServed` | Talk to `npc_ashveil_slagspeaker` (`POI_BallastSlagside`) | `Quest_AV_SoupRailRide` | Rewards `Item_Slagcake` x3 |
| `Quest_AV_WyrmBounty` | Talk to `npc_ashveil_assaymistress` (`POI_BallastAssayHall`) | `Quest_AV_Weighed` |  |
| `Quest_AV_SlagWyrm` | Kill `Enemy_SlagWyrm` (`POI_AshveilSlagChannel`) | `Quest_AV_WyrmBounty` | Bounty |
| `Quest_AV_WyrmClaim` | Talk to `npc_ashveil_assaymistress` (`POI_BallastAssayHall`) | `Quest_AV_SlagWyrm` |  |
| `Quest_AV_LiftJam` | Talk to `npc_ashveil_railmaster` (`POI_BallastMouthPiers`) | `Quest_AV_LetterToTheScale` |  |
| `Quest_AV_BrakeFirst` | Talk to `npc_ashveil_brakelever_hearth` (`POI_BallastLiftBrakes`) | `Quest_AV_LiftJam` | Puzzle (Hearth lever) |
| `Quest_AV_BrakeSecond` | Talk to `npc_ashveil_brakelever_guild` (`POI_BallastLiftBrakes`) | `Quest_AV_BrakeFirst` | Puzzle (Guild lever) |
| `Quest_AV_BrakeThird` | Talk to `npc_ashveil_brakelever_bellows` (`POI_BallastLiftBrakes`) | `Quest_AV_BrakeSecond` | Puzzle (Bellows lever) |
| `Quest_AV_LiftFreed` | Talk to `npc_ashveil_scalekeeper` (`POI_BallastCounterpoise`) | `Quest_AV_BrakeThird` |  |
| `Quest_AV_UnloadingHook` | Talk to `npc_ashveil_shrine` (`POI_BallastHallOfHours`) | `Quest_AV_Weighed` |  |
| `Quest_AV_UnloadingGallery` | Reach `POI_AshveilCollapsedGallery` | `Quest_AV_UnloadingHook` |  |
| `Quest_AV_UnloadingBrakka` | Talk to `npc_ashveil_ventwarden` (`POI_BallastSump`) | `Quest_AV_UnloadingGallery` |  |
| `Quest_AV_UnloadingDone` | Talk to `npc_ashveil_shrine` (`POI_BallastHallOfHours`) | `Quest_AV_UnloadingBrakka` |  |
| `Quest_AV_ShacklesOrder` | Talk to `npc_ashveil_weaponsmith` (`POI_BallastScaleMarket`) | `Quest_AV_Weighed` |  |
| `Quest_AV_ShacklesFactor` | Talk to `npc_ashveil_tidemarchfactor` (`POI_BallastAssayAnnex`) | `Quest_AV_ShacklesOrder` |  |
| `Quest_AV_ShacklesQuay` | Reach `POI_AshveilPumiceQuay` | `Quest_AV_ShacklesFactor` |  |
| `Quest_AV_ShacklesEmbargo` | Talk to `npc_ashveil_assaymistress` (`POI_BallastAssayHall`) | `Quest_AV_ShacklesQuay` | Sets `Event_AV_ShacklesEmbargoed` (cross-continent: Tidemarch's Drawn Lot) |
| `Quest_AV_BrewAsk` | Talk to `npc_ashveil_deposedking` (`POI_BallastSlagside`) | `Quest_AV_LightenedKing` |  |
| `Quest_AV_BrewEggs` | Reach `POI_BallastSprings` | `Quest_AV_BrewAsk` |  |
| `Quest_AV_BrewDone` | Talk to `npc_ashveil_deposedking` (`POI_BallastSlagside`) | `Quest_AV_BrewEggs` | Rewards `Item_VentSalts` x2 |
| `Quest_Run_Apprentice` | Talk to `npc_ashveil_runemistress` (`POI_BallastPatternVault`) | `Quest_AV_Weighed` | `Class_Warrior` only |
| `Quest_Run_Veinglass` | Reach `POI_AshveilDeepVein` | `Quest_Run_Apprentice` | `Class_Warrior` only |
| `Quest_Run_FirstRune` | Kill the 2 of `Encounter_AV_RuneTrial` (`POI_BallastProvingYard`) | `Quest_Run_Veinglass` | `Class_Warrior` only |
| `Quest_Run_Masterpiece` | Talk to `npc_ashveil_runemistress` (`POI_BallastPatternVault`) | `Quest_Run_FirstRune` | `Class_Warrior` only; `RewardClassID` `Class_Runesmith` |

#### Encounters

| EncounterID | Enemies | Where | Used by |
|---|---|---|---|
| `Encounter_AV_ClockedShift` | 3 `Enemy_ClockedZealot` | `POI_AshveilVentHalls` | `Quest_AV_ShiftVentHalls` |
| `Encounter_AV_AshBlind` | 4 `Enemy_Ashcrawler` | `POI_AshveilRailCamp` | `Quest_AV_AshBlind` |
| `Encounter_AV_SoupRail` | 3 `Enemy_ClockedZealot` | `POI_BallastSlagside` | `Quest_AV_SoupRailRide` |
| `Encounter_AV_RuneTrial` | 2 `Enemy_BellowsGolem` | `POI_BallastProvingYard` | `Quest_Run_FirstRune` |
| `Encounter_AV_ShiftCaller` | 1 `Enemy_ShiftCaller` (Osk Bellows), 2 `Enemy_ClockedZealot` | `POI_BallastEngineHall` | `Quest_AV_ShiftCaller`; only once `Event_AV_ShiftRosterRead` is set (`needs: WorldVariant`) |
| `Encounter_AV_BenchShift` | 4 `Enemy_ClockedZealot`, 1 `Enemy_ShiftCaller` | `POI_AshveilBench` | Approach to the boss; not counted |
| `Encounter_AV_Tapped` | 2 `Enemy_BellowsGolem` | `POI_BallastBellowsTier` | Only if `Event_AV_KingTorsk` is set and `Event_AV_ClockedExposed` is not (`needs: WorldVariant`) |

#### Enemies

| EnemyID | Archetype | Continent | Lore note |
|---|---|---|---|
| `Enemy_ClockedZealot` | Melee cultist; whistle-synced combos | Ashveil | Foreman cultists |
| `Enemy_ShiftCaller` | Elite support | Ashveil | The Clocked's foremen; Osk Bellows is one |
| `Enemy_Ashcrawler` | Burrowing pack beast | Ashveil (the Ashfields) | Ash that learned to work |
| `Enemy_BellowsGolem` | Steam construct; area denial | Ashveil (the Lungs) | Runaway load-carriers |
| `Enemy_SlagWyrm` | Bounty | Ashveil (the Slagfalls) | A slag eel that eats rail |
| `Enemy_PanChampion` | Duelist | Ashveil (the Pan) | Durrow "the Anvil" Smelt |
| `Enemy_ForemansHand` | Boss | Ashveil (the Bench) | The Foreman's work-glove, animated through his Nail |

#### Items and shops

| ItemID | Type | Restricted to | Price |
|---|---|---|---|
| `Item_RunedWarhammer` | Weapon | `Class_Warrior`, `Class_Runesmith` | 170 |
| `Item_AnvilShield` | Weapon (offhand) | `Class_Warrior`, `Class_Runesmith` | 160 |
| `Item_SmeltersMace` | Weapon | `Class_Cleric`, `Class_Veinwarden` | 160 |
| `Item_RunecutRod` | Weapon | `Class_Sorcerer` | 160 |
| `Item_RailhookKnives` | Weapon | `Class_Rogue`, `Class_Bailiff` | 155 |
| `Item_RivetPistol` | Weapon (offhand) | `Class_Sailor`, `Class_Captain` | 150 |
| `Item_GuildPlate` | Armor | `Class_Warrior`, `Class_Cleric`, `Class_Runesmith`, `Class_Veinwarden` | 180 |
| `Item_QuiltedAshcoat` | Armor | — | 150 |
| `Item_AshMask` | Armor (accessory) | — | 140 |
| `Item_VentSalts` | Consumable | — | 18 |
| `Item_Slagcake` | Consumable | — | 12 |
| `Item_VeinglassShard` | Material | — | not sold (value 40) |

Shops: `Shop_Ballast_Arms` (`npc_ashveil_weaponsmith`), `Shop_Ballast_Armour`
(`npc_ashveil_armourer`), `Shop_Ballast_Alchemy` (`npc_ashveil_alchemist`). Stock and prices:
`items-and-economy.md`, "Ashveil: Ballast".

#### World events and unlock conditions

| ID | Kind | Set by / target | Effect |
|---|---|---|---|
| `Event_AV_FettersRekeyable` | World event | `Quest_AV_Weighing` | The Runecut will re-key the Fetters to the candidate at the eclipse hour |
| `UC_AV_FettersRekeyable` | QuestComplete | `Quest_AV_Weighing` | Gates `Talent_Shared_FetterKey` and `Talent_Run_Quench` |
| `Event_AV_KingHalga` | World event | `Quest_AV_VoiceHalga` | Halga weighed monarch: +10% Assay tax in Ballast's shops |
| `Event_AV_KingTorsk` | World event | `Quest_AV_VoiceTorsk` | Torsk weighed monarch: the Lungs rail shortcut; the Nail tapped unless the Clocked were exposed |
| `Event_AV_KingUlka` | World event | `Quest_AV_VoiceUlka` | Ulka weighed monarch: cheaper consumables; Slagside admitted to the Hearth |
| `Event_AV_ShiftRosterRead` | World event | `Quest_AV_ShiftRoster` | Osk's name is on the roster: his NPC gives way to `Encounter_AV_ShiftCaller` in the Fourth Engine |
| `Event_AV_ClockedExposed` | World event | `Quest_AV_ShiftReport` | Osk unmasked; Torsk will not tap the Nail |
| `Event_AV_ShacklesEmbargoed` | World event | `Quest_AV_ShacklesEmbargo` | Tidemarch's Quiet Fleet loses its manacles: fewer guards in "The Drawn Lot" |

#### Classes, trees and talents (proposals)

| ID | Kind | Notes |
|---|---|---|
| `Class_Runesmith` | Class (promotion) | `PromotedFromClassID` `Class_Warrior`; `GE_Promotion_Runesmith` |
| `Tree_Runesmith` | Talent tree | `Talent_Run_RuneOfWeight` (T3, on promotion), `Talent_Run_BulwarkRune` (T4), `Talent_Run_Quench` (T5, `UC_AV_FettersRekeyable`) |
| `GE_Promotion_Runesmith` | Gameplay effect | +20 Max Health, +20 Max Poise, +2 Attack Power, +2 Defense |
| `Talent_Shared_FetterKey` | Shadow Path talent (`Tree_ShadowPath`) | Requires `Talent_Shared_ShadowMantle`; gated by `UC_AV_FettersRekeyable` |

### Thistlewind Isles (`Continent_Thistlewind`)

Design: `continents/continent-04-thistlewind.md`. None of these IDs is in the DataTables yet.

#### Points of interest and moorings

| ID | Where | Notes |
|---|---|---|
| `POI_HushStormwardQuay` | Stormward Quay, Outer Ring's western arc | Continent mooring; keeper `npc_thistlewind_quaymistress` (Ferry: passage to Galeport, voyage menu for owners) |
| `POI_HushChoirSpire` | The Seat Hall of the Choir-Spire, on the Veinreef | The Listening Seat; Aumery's antechamber |
| `POI_HushNightChoir` | The Choir-Spire's lower halls | The Night Choir |
| `POI_HushVeinreef` | The open reef round the Choir-Spire | Veinwarden chain |
| `POI_HushHushway` | Mid-span on the Hushway | Ithane's duel |
| `POI_HushEchoWell` | The Echo Well at the Hushway's landing, Inner Ring | Shrine and respawn point |
| `POI_HushAumeryCabinet` | Glass cabinet in the antechamber's garden | The Echo Well Thief |
| `POI_HushTerraces` | Third terrace, Prince Tamsael's lantern garden | |
| `POI_HushGlassworks` | The Glassworks, Middle Ring (south) | |
| `POI_HushLowtide` | The Lowtide Quarter: the Accord House, Fenna's raft, Birdie's porch | |
| `POI_HushTeahouse` | Quince's tea-house, Lowtide Quarter | |
| `POI_HushWardensRing` | The Wardens' Ring, foot of the Gate-spire | |
| `POI_HushGateSpire` | The Gate-spire's crown | Veinwarden chain; `Encounter_TW_GateHold` |
| `POI_ThistlewindSleepersShoal` | The Sleepers' Shoal beach, east of the rings | |
| `POI_ThistlewindShoalInfirmary` | Ysvar's infirmary on the Shoal | |
| `POI_ThistlewindDrownedChoir` | The Drowned Choir's galleries | Dungeon |
| `POI_ThistlewindDreamside` | The Drowned Choir's dream-side | Boss arena; reached through `npc_thistlewind_drownedseat` |
| `POI_ThistlewindGlassSands` | The third row of lightning-rods, the Glass Sands | |
| `POI_ThistlewindSeamarkReef` | The reef drop, the Eye's western flats | Wayfinder's Knot, mark 1 |
| `POI_ThistlewindSeamarkSpire` | The Needle, a sea-stack in the Wheel's lee | Mark 2 |
| `POI_ThistlewindSeamarkUnderwheel` | The Underwheel's mouth | Mark 3 |
| `POI_ThistlewindThornwood` | The Thorn-Mother's hollow, Thornwood, Tern Isle | |
| `POI_ThistlewindWhiteThistle` | A white thistle-bloom in the Thornwood | The Tea of Forgetting |
| `POI_ThistlewindVeinThiefCamp` | The dig on Tern Isle's western reef-cliff | |
| `POI_ThistlewindSpiritPosts` | Lowbough's spirit grove | Rain for the Keepers |

#### NPCs

| NPC id | Name | NpcRole | Role |
|---|---|---|---|
| `npc_thistlewind_queen` | Queen Oselle, Fortieth Voice of the Chorus | Storyteller | Ruler |
| `npc_thistlewind_prince` | Prince Tamsael | Storyteller | Heir; the Chorus Whole |
| `npc_thistlewind_wardencaptain` | Warden-Captain Vessa | Storyteller | Veinwardens; trainer (`Class_Veinwarden`); the Chorus Released |
| `npc_thistlewind_chancellor` | Chancellor Aumery | Storyteller | Adviser; secretly opposed |
| `npc_thistlewind_wayfindergeneral` | Wayfinder-General Tolly Keelmouse | Storyteller | Halfling council seat; the Stranger's Stone; bounty |
| `npc_thistlewind_wayfinder` | Kib Outrigger | Storyteller | Arrival guide; the Wayfinder's Knot |
| `npc_thistlewind_quaymistress` | Quaymistress Juniper Bailer | Ferry | Harbour master and shipwright; mooring keeper of `POI_HushStormwardQuay` |
| `npc_thistlewind_glasswright` | Glasswright Neriss | Vendor | `Shop_Hush_Glassworks` |
| `npc_thistlewind_lowtidetrader` | Fenna Underleaf | Vendor | `Shop_Hush_Lowtide` |
| `npc_thistlewind_teamistress` | Quince Paddlewright | Vendor | `Shop_Hush_Teahouse` |
| `npc_thistlewind_dreamhealer` | Dream-healer Ysvar | Storyteller | Quest giver |
| `npc_thistlewind_mootspeaker` | Moot-speaker Corran of Squall Point | Storyteller | The Moots |
| `npc_thistlewind_duelist` | Ithane the Silent | Storyteller | Duel (fights as `Enemy_WardenDuelist`) |
| `npc_thistlewind_precentor` | Precentor Myrr | Storyteller | The Night Choir; secretly compromised |
| `npc_thistlewind_grandmother` | Grandmother Birdie Squall | Storyteller | Townsfolk; quest giver |
| `npc_thistlewind_lark` | Lark Underleaf | Storyteller | Escort (`needs: Escort`) |
| `npc_thistlewind_shrine` | The Echo Well | Shrine | `POI_HushEchoWell` |
| `npc_thistlewind_drownedseat` | The drowned Listening Seat | Fixture | Ferry move to and from `POI_ThistlewindDreamside` |
| `npc_thistlewind_choirmat` | A Night Choir mat | Fixture | Enters the Choir's dream |
| `npc_thistlewind_spiritpost_watcher`, `npc_thistlewind_spiritpost_listener`, `npc_thistlewind_spiritpost_sleeper` | Spirit-posts (eye, ear, closed eye) | Fixture | Puzzle targets |
| `npc_thistlewind_spiritpost_mouth`, `npc_thistlewind_spiritpost_hand`, `npc_thistlewind_spiritpost_fish` | Spirit-posts (decoys) | Fixture | Puzzle decoys |

All fifteen people have Control Plane personas (`npcs.origin='authored'`) in the continent document.

#### Quests

Main thread (`bOptional=False`):

| QuestID | Objective | Requires | Notes |
|---|---|---|---|
| `Quest_TW_Eyegate` | Talk to `npc_thistlewind_wayfinder` | `Quest_WM_LongLanes` | Arrival (`needs: ContinentVoyage`) |
| `Quest_TW_ListeningSeat` | Talk to `npc_thistlewind_queen` | TW_Eyegate | Eric's letter |
| `Quest_TW_Sleepwalkers` | Reach `POI_ThistlewindSleepersShoal` | TW_ListeningSeat | |
| `Quest_TW_DrownedChoir` | Kill `Encounter_TW_DrownedChoir` (5) | TW_Sleepwalkers | Dungeon |
| `Quest_TW_ChainedNightmare` | Kill `Enemy_ChainedNightmare` | TW_DrownedChoir | Boss |
| `Quest_TW_NinthVoice` | Talk to `npc_thistlewind_queen` | TW_ChainedNightmare | Grants `Talent_Shared_UmbralSight`; sets `Event_TW_NinthVoiceHeard`; a prerequisite of `Quest_WM_FourthLetter` |

Side storylines (`bOptional=True`):

| QuestID | Objective | Requires | Notes |
|---|---|---|---|
| `Quest_TW_StrangersStone` | Talk to `npc_thistlewind_wayfindergeneral` | TW_ListeningSeat | Opens the faction choice |
| `Quest_TW_ChorusWhole` | Talk to `npc_thistlewind_prince` | TW_StrangersStone, TW_NinthVoice | `needs: Choice`; sets `Event_TW_ChorusWhole` |
| `Quest_TW_ChorusReleased` | Talk to `npc_thistlewind_wardencaptain` | TW_StrangersStone, TW_NinthVoice | `needs: Choice`; sets `Event_TW_ChorusReleased` |
| `Quest_TW_MootsRestored` | Talk to `npc_thistlewind_mootspeaker` | TW_StrangersStone, TW_NinthVoice | `needs: Choice`; sets `Event_TW_MootsRestored` |
| `Quest_TW_GlassGardens` | Talk to `npc_thistlewind_glasswright` | TW_Eyegate | |
| `Quest_TW_GlassGardensHarvest` | Reach `POI_ThistlewindGlassSands` | TW_GlassGardens | |
| `Quest_TW_GlassGardensReturn` | Talk to `npc_thistlewind_glasswright` | TW_GlassGardensHarvest | |
| `Quest_TW_WayfindersKnot` | Talk to `npc_thistlewind_wayfinder` | TW_Eyegate | |
| `Quest_TW_SeamarkReef` | Reach `POI_ThistlewindSeamarkReef` | TW_WayfindersKnot | |
| `Quest_TW_SeamarkSpire` | Reach `POI_ThistlewindSeamarkSpire` | TW_SeamarkReef | |
| `Quest_TW_SeamarkUnderwheel` | Reach `POI_ThistlewindSeamarkUnderwheel` | TW_SeamarkSpire | |
| `Quest_TW_WayfindersKnotTied` | Talk to `npc_thistlewind_wayfinder` | TW_SeamarkUnderwheel | Gives `Item_WayfindersCharm`; sets `Event_TW_WayfinderCharm` |
| `Quest_TW_ThornMotherBounty` | Talk to `npc_thistlewind_wayfindergeneral` | TW_Eyegate | |
| `Quest_TW_ThornMother` | Kill `Enemy_ThornMother` | TW_ThornMotherBounty | Bounty |
| `Quest_TW_ThornMotherReport` | Talk to `npc_thistlewind_wayfindergeneral` | TW_ThornMother | |
| `Quest_TW_EchoThief` | Talk to `npc_thistlewind_prince` | TW_ListeningSeat | |
| `Quest_TW_EchoThiefWell` | Talk to `npc_thistlewind_shrine` | TW_EchoThief | |
| `Quest_TW_EchoThiefCabinet` | Reach `POI_HushAumeryCabinet` | TW_EchoThiefWell | |
| `Quest_TW_EchoThiefConfront` | Talk to `npc_thistlewind_chancellor` | TW_EchoThiefCabinet | Sets `Event_TW_AumeryExposed` |
| `Quest_TW_SleepwalkingChild` | Talk to `npc_thistlewind_dreamhealer` | TW_Sleepwalkers | |
| `Quest_TW_LarkHome` | Talk to `npc_thistlewind_lowtidetrader` | TW_SleepwalkingChild | `needs: Escort` (`npc_thistlewind_lark`); gives `Item_ReefPearlCharm` |
| `Quest_TW_SilentDuel` | Talk to `npc_thistlewind_duelist` | TW_ListeningSeat | |
| `Quest_TW_SilentDuelFight` | Kill `Enemy_WardenDuelist` | TW_SilentDuel | `needs: Yield` |
| `Quest_TW_SilentDuelBow` | Talk to `npc_thistlewind_wardencaptain` | TW_SilentDuelFight | |
| `Quest_TW_LowboughMissing` | Talk to `npc_thistlewind_grandmother` | TW_Eyegate | |
| `Quest_TW_LowboughRescue` | Kill `Encounter_TW_VeinThieves` (4) | TW_LowboughMissing | |
| `Quest_TW_LowboughReturn` | Talk to `npc_thistlewind_grandmother` | TW_LowboughRescue | Links to `npc_ashveil_alchemist` |
| `Quest_TW_KeepersRiddle` | Talk to `npc_thistlewind_grandmother` | TW_LowboughReturn | Puzzle |
| `Quest_TW_KeepersWatcher` | Talk to `npc_thistlewind_spiritpost_watcher` | TW_KeepersRiddle | |
| `Quest_TW_KeepersListener` | Talk to `npc_thistlewind_spiritpost_listener` | TW_KeepersWatcher | |
| `Quest_TW_KeepersSleeper` | Talk to `npc_thistlewind_spiritpost_sleeper` | TW_KeepersListener | |
| `Quest_TW_KeepersAnswered` | Talk to `npc_thistlewind_grandmother` | TW_KeepersSleeper | Gives `Item_RainTea` x3 |
| `Quest_TW_TeaOfForgetting` | Talk to `npc_thistlewind_teamistress` | TW_Sleepwalkers | |
| `Quest_TW_WhiteThistle` | Reach `POI_ThistlewindWhiteThistle` | TW_TeaOfForgetting | |
| `Quest_TW_TeaGiven` | Talk to `npc_thistlewind_teamistress` | TW_WhiteThistle | `needs: Choice` |
| `Quest_TW_TeaReported` | Talk to `npc_thistlewind_precentor` | TW_WhiteThistle | `needs: Choice`; sets `Event_TW_QuinceReported` |
| `Quest_TW_NightChoir` | Talk to `npc_thistlewind_precentor` | TW_DrownedChoir | |
| `Quest_TW_NightChoirSleep` | Talk to `npc_thistlewind_choirmat` | TW_NightChoir | |
| `Quest_TW_NightChoirDream` | Kill `Encounter_TW_NightChoir` (3) | TW_NightChoirSleep | |
| `Quest_TW_NightChoirWake` | Talk to `npc_thistlewind_dreamhealer` | TW_NightChoirDream | |

The Veinwarden's oath (`RestrictedToClassIDs` = `Class_Cleric`):

| QuestID | Objective | Requires | Notes |
|---|---|---|---|
| `Quest_Vwd_Oath` | Talk to `npc_thistlewind_wardencaptain` | TW_ListeningSeat | |
| `Quest_Vwd_Wheel` | Reach `POI_HushGateSpire` | Vwd_Oath | |
| `Quest_Vwd_Veinreef` | Reach `POI_HushVeinreef` | Vwd_Wheel | |
| `Quest_Vwd_HoldTheGate` | Kill `Encounter_TW_GateHold` (4) | Vwd_Veinreef | |
| `Quest_Vwd_Sworn` | Talk to `npc_thistlewind_wardencaptain` | Vwd_HoldTheGate | `RewardClassID` `Class_Veinwarden` |

#### Encounters

| EncounterID | Enemies | Where |
|---|---|---|
| `Encounter_TW_DrownedChoir` | 3 `Enemy_Dreamwalker`, 2 `Enemy_Dreamwrack` | `POI_ThistlewindDrownedChoir` |
| `Encounter_TW_VeinThieves` | 4 `Enemy_VeinThief` | `POI_ThistlewindVeinThiefCamp` |
| `Encounter_TW_NightChoir` | 3 `Enemy_Dreamwrack` | `POI_HushNightChoir` (the dream) |
| `Encounter_TW_GateHold` | 2 `Enemy_StormSkate`, 2 `Enemy_Dreamwalker` | `POI_HushGateSpire` |
| `Encounter_TW_GlassSands` | 2-4 `Enemy_StormSkate` (ambient, not counted by a quest) | `POI_ThistlewindGlassSands` |

#### Enemies

| EnemyID | Archetype | Lore note |
|---|---|---|
| `Enemy_Dreamwalker` | Sleepwalker; hunts by sound | Sleepers lost to the Chained's nightmares |
| `Enemy_Dreamwrack` | Drifting nightmare; stamina drain | Loose fragments of the Chained's dreams |
| `Enemy_StormSkate` | Flying ray; lightning dives | Follows the Wheel's strikes into the Eye |
| `Enemy_VeinThief` | Smuggler; pulling harpoon | Digs veinglass for "N.I., Ballast" |
| `Enemy_ThornMother` | Bounty beast; rolls | Thistle-boar sow of the Thornwood |
| `Enemy_WardenDuelist` | Duel; soundless glaive | Ithane the Silent; yields |
| `Enemy_ChainedNightmare` | Boss, three phases | The Chained's dreams round the Ninth Voice's pearl |

#### Items and shops

| ItemID | Type | Notes |
|---|---|---|
| `Item_StormglassGlaive` | Weapon (MainHand) | Warrior, Cleric, Veinwarden; 240 |
| `Item_GlassFangs` | Weapon (MainHand) | Rogue, Bailiff; 230 |
| `Item_StormwoodStaff` | Weapon (MainHand) | Sorcerer; 230 |
| `Item_CoralMail` | Armor (Body) | Warrior, Cleric, Veinwarden; 250 |
| `Item_OilclothJerkin` | Armor (Body) | Unrestricted; 220 |
| `Item_WardensMantle` | Armor (Body) | `Class_Veinwarden`'s starting item |
| `Item_ReefPearlCharm` | Armor (Accessory) | 180; also `Quest_TW_LarkHome`'s reward |
| `Item_DreamTea` | Consumable | 18 |
| `Item_RainTea` | Consumable | 14 |
| `Item_WayfindersCharm` | Armor (Accessory) | Not sold; lets an own ship fly the Thistle Gales |

| ShopID | Vendor | Sells |
|---|---|---|
| `Shop_Hush_Glassworks` | `npc_thistlewind_glasswright` | Storm-glass weapons |
| `Shop_Hush_Lowtide` | `npc_thistlewind_lowtidetrader` | Armour, charms, Galeport goods |
| `Shop_Hush_Teahouse` | `npc_thistlewind_teamistress` | Teas and potions |

#### World events and unlock conditions

| ID | Set by | Effect |
|---|---|---|
| `Event_TW_NinthVoiceHeard` | `Quest_TW_NinthVoice` | Thistlewind's answer; opens `UC_TW_NinthVoiceHeard` |
| `Event_TW_ChorusWhole` | `Quest_TW_ChorusWhole` | Wheel steadies; Moots close their quays (`needs: WorldVariant`) |
| `Event_TW_ChorusReleased` | `Quest_TW_ChorusReleased` | Partings every 3 hours; +1 TP at `Quest_Vwd_Sworn` (`needs: WorldVariant`) |
| `Event_TW_MootsRestored` | `Quest_TW_MootsRestored` | Lowtide shops -15%; more strikes inside the Eye (`needs: WorldVariant`) |
| `Event_TW_WayfinderCharm` | `Quest_TW_WayfindersKnotTied` | Kib's tattoo finished; the charm in hand |
| `Event_TW_AumeryExposed` | `Quest_TW_EchoThiefConfront` | Aumery dismissed, reappears in Lowtide (`needs: WorldVariant`) |
| `Event_TW_QuinceReported` | `Quest_TW_TeaReported` | `Shop_Hush_Teahouse` +20% (`needs: WorldVariant`) |
| `UC_TW_NinthVoiceHeard` | `WorldEventComplete`, `Event_TW_NinthVoiceHeard` | Gates `Talent_Shared_UmbralSight` and `Talent_Vwd_CallTheWheel` |

#### Classes, trees and talents

| ID | Kind | Notes |
|---|---|---|
| `Class_Veinwarden` | Class (promotion) | `PromotedFromClassID` = `Class_Cleric`; trees `Tree_Cleric`, `Tree_Veinwarden`; starting item `Item_WardensMantle`; effect `GE_Promotion_Veinwarden` |
| `Tree_Veinwarden` | Talent tree | |
| `GE_Promotion_Veinwarden` | Gameplay effect | +20 health, +30 mana, +10 poise, +1 attack, +1 defense |
| `Talent_Vwd_StillTheStorm` | Talent, tier 3 | Granted on promotion |
| `Talent_Vwd_DreamShore` | Talent, tier 4 | |
| `Talent_Vwd_CallTheWheel` | Talent, tier 5 | Gated `UC_TW_NinthVoiceHeard` |
| `Talent_Shared_UmbralSight` | Shadow Path talent, special | Gated `UC_TW_NinthVoiceHeard`; granted by `Quest_TW_NinthVoice` |

### Tidemarch (`Continent_Tidemarch`)

`continents/continent-06-tidemarch.md`. Status: designed, not built; none of these IDs is in the DataTables yet. `DT_Continents.csv` row to add: `Continent_Tidemarch`, DisplayName "Tidemarch", bPlayable false, GDDSummary "A kingdom of dykes and tidal flats that paid the gods; its crown is held in fee.", TravelMapPosition (X=0.08, Y=0.40).

#### Points of interest and moorings

| ID | Where | Notes |
|---|---|---|
| `POI_MoonhytheMooringMills` | The East Mill on the Ring-Dyke's crest | Landing and mooring (keeper `npc_tidemarch_lockmaster`); the notary's booth |
| `POI_MoonhytheTideHall` | The Tide Hall, the dyke's seaward face | The Queen's throne room |
| `POI_MoonhytheTreasury` | The Tide Hall's north wing | Lord Treasurer Merrin |
| `POI_MoonhytheSeaLocks` | Between the two sea-locks | Lockmaster's house, navy guardhouse |
| `POI_MoonhytheTallyhouse` | The Tallyhouse, at the Great Ledger | Archnotary Quire |
| `POI_MoonhytheSettlingBench` | The Tallyhouse porch | Shrine / respawn point (`npc_tidemarch_shrine`) |
| `POI_MoonhytheBailiffsCourt` | The Tallyhouse's south annex | Chief Bailiff Hask |
| `POI_MoonhytheAlmanac` | The Almanac's ground floor | Royal Almanacker Calder |
| `POI_MoonhytheOrreryRoom` | The Almanac's orrery room | The Moon-Tables puzzle |
| `POI_MoonhytheAlmanacTop` | The gallery round the Almanac's dome | `Quest_TM_BailiffMoon` |
| `POI_MoonhytheTitheDocks` | The inner basin's southern quay | The Quiet Fleet; Shipwright Tarr |
| `POI_MoonhytheLowBow` | The *Low Bow*'s deck, inner basin | The Admiral's Wager duel |
| `POI_MoonhytheLowTown` | Low Town, under the High Walk | Apothecary Marsh |
| `POI_MoonhytheDebtorsRow` | Debtors' Row, Outer Canal south | Old Gil Shrike |
| `POI_MoonhytheTornPagePress` | A disused pump-mill, Low Town west | Tess Halloran's press |
| `POI_MoonhytheStrangersHall` | The Strangers' Hall, North Spoke | Envoy Sarrow |
| `POI_MoonhytheNoticeSpoke` | Notice-board, foot of the North Spoke | The Torn Page |
| `POI_MoonhytheNoticeDyke` | Notice-board, dyke stair by the East Mill | The Torn Page |
| `POI_MoonhytheNoticeTideboard` | The Tallyhouse's tide-board, west door | The Torn Page |
| `POI_MoonhytheDykeBreach` | The Ring-Dyke's south-west revetment | The Dyke-Gnawer |
| `POI_MoonhytheSaltGate` | The Saltgate, the dyke's landward tunnel | End of the Saltwives' Crossing |
| `POI_TidemarchSaltgrave` | Saltgrave, the drowned Tithe-Isle | Main-thread encounter |
| `POI_TidemarchSaltgraveShrine` | The Counting-Tower's counting-floor | The Tallyman's Bailiff; the Compact |
| `POI_TidemarchSaltwortBeds` | Mud-banks beyond the Saltgate | Saltwort |
| `POI_TidemarchSallowmere` | Sallowmere Hard, the Saltpans | Saltwife Agna Dunmore |
| `POI_TidemarchShrikeStone` | The Shrike debt-stone, the High Heath | Debts of the Dead |
| `POI_TidemarchDebtrunnerMill` | A drowned pump-mill on the Polders | The Bailiff chain |

Mooring (`UShadowGodsVoyageSubsystem`, `needs: ContinentVoyage`): landing `POI_MoonhytheMooringMills`, Moonhythe's Mooring Mills, keeper `npc_tidemarch_lockmaster` (Lockmaster Hendrick Sallow; passage back to Galeport by the Tide Lane).

#### NPCs

| NPC id | Name | Role |
|---|---|---|
| `npc_tidemarch_queen` | Queen Maelis Ostrel, "the Unpaid" | Storyteller; ruler, the Tide Hall |
| `npc_tidemarch_treasurer` | Lord Treasurer Aldous Merrin | Storyteller; regent, Refinancer |
| `npc_tidemarch_archnotary` | Archnotary Severine Quire | Storyteller; regent, Settler, head of the Ledger |
| `npc_tidemarch_admiral` | Lord High Admiral Corentin Wake | Storyteller; regent, Defaulter |
| `npc_tidemarch_almanacker` | Royal Almanacker Thea Calder | Storyteller; the Almanac |
| `npc_tidemarch_lockmaster` | Lockmaster Hendrick Sallow | Ferry; harbour master and mooring keeper |
| `npc_tidemarch_shipwright` | Shipwright Annick Tarr | Storyteller; the Tithe Docks |
| `npc_tidemarch_gunwright` | Gunwright Odile Marrack | Vendor (`Shop_Moonhythe_Arms`) |
| `npc_tidemarch_clothier` | Master Clothier Jory Lisle | Vendor (`Shop_Moonhythe_Outfitter`) |
| `npc_tidemarch_apothecary` | Apothecary Wynn Marsh | Vendor (`Shop_Moonhythe_Apothecary`) |
| `npc_tidemarch_pamphleteer` | Tess Halloran | Storyteller; the Torn Page |
| `npc_tidemarch_debtor` | Old Gil Shrike | Storyteller; Debtors' Row |
| `npc_tidemarch_notary` | Notary Prudence Wyle | Storyteller; arrival, the East Mill |
| `npc_tidemarch_dragonenvoy` | Envoy Sarrow of the Seventh Drop | Storyteller; Arkhmuth's envoy |
| `npc_tidemarch_chiefbailiff` | Chief Bailiff Mortimer Hask | Storyteller; Bailiff trainer |
| `npc_tidemarch_saltwife` | Saltwife Agna Dunmore | Storyteller (authored lines only); escorted convoy leader |
| `npc_tidemarch_shrine` | The Settling Bench | Shrine |
| `npc_tidemarch_orrery_widow`, `npc_tidemarch_orrery_lantern`, `npc_tidemarch_orrery_bailiff` | The orrery's handles | Fixture; the Moon-Tables puzzle |
| `npc_tidemarch_orrery_mote`, `npc_tidemarch_orrery_cartwheel`, `npc_tidemarch_orrery_thimble`, `npc_tidemarch_orrery_glass` | The orrery's other handles | Fixture; decoys |
| `npc_tidemarch_compactlectern` | The Compact's lectern | Fixture; Saltgrave (not a quest target) |

#### Quests

| QuestID | Objective | Requires | Notes |
|---|---|---|---|
| `Quest_TM_EnteredInTheLedger` | Talk to `npc_tidemarch_notary` | `Quest_WM_LongLanes` | Main; arrival |
| `Quest_TM_UnpaidQueen` | Talk to `npc_tidemarch_queen` | EnteredInTheLedger | Main; Eric's letter |
| `Quest_TM_BailiffMoon` | Reach `POI_MoonhytheAlmanacTop` | UnpaidQueen | Main; the order of the seals |
| `Quest_TM_Saltgrave` | Kill the 4 Tithed of `Encounter_TM_Saltgrave` | BailiffMoon | Main |
| `Quest_TM_TallymansBailiff` | Kill `Enemy_TallymansBailiff` | Saltgrave | Main; boss |
| `Quest_TM_TheClause` | Talk to `npc_tidemarch_queen` | TallymansBailiff | Main; grants `Talent_Shared_ArbitersDue`, sets `Event_TM_ClauseRead`; a prerequisite of `Quest_WM_FourthLetter` |
| `Quest_TM_ArrearsPage` | Talk to `npc_tidemarch_archnotary` | BailiffMoon | The Arrears Page |
| `Quest_TM_PageTorn` | Talk to `npc_tidemarch_pamphleteer` | ArrearsPage | Choice; sets `Event_TM_PageTorn` |
| `Quest_TM_PageKept` | Talk to `npc_tidemarch_archnotary` | ArrearsPage | Choice; sets `Event_TM_PageKept` |
| `Quest_TM_DebtSold` | Talk to `npc_tidemarch_treasurer` | ArrearsPage | Choice; sets `Event_TM_DebtSold` (read in the Sunwound) |
| `Quest_TM_DrawnLot` | Talk to `npc_tidemarch_shipwright` | UnpaidQueen | The Drawn Lot |
| `Quest_TM_DrawnLotRescue` | Kill the 4 wardens of `Encounter_TM_TitheDocks` | DrawnLot | 3 with `Event_AV_ShacklesEmbargoed` |
| `Quest_TM_DrawnLotReturn` | Talk to `npc_tidemarch_admiral` | DrawnLotRescue | Sets `Event_TM_DrawnLotFreed` |
| `Quest_TM_TornPage` | Talk to `npc_tidemarch_pamphleteer` | EnteredInTheLedger | The Torn Page |
| `Quest_TM_TornPageSpoke` | Reach `POI_MoonhytheNoticeSpoke` | TornPage | |
| `Quest_TM_TornPageDyke` | Reach `POI_MoonhytheNoticeDyke` | TornPageSpoke | |
| `Quest_TM_TornPageTideboard` | Reach `POI_MoonhytheNoticeTideboard` | TornPageDyke | |
| `Quest_TM_TornPageReturn` | Talk to `npc_tidemarch_pamphleteer` | TornPageTideboard | |
| `Quest_TM_MoonTables` | Talk to `npc_tidemarch_almanacker` | BailiffMoon | Moon-Tables puzzle |
| `Quest_TM_OrreryWidow` | Talk to `npc_tidemarch_orrery_widow` | MoonTables | Fixture |
| `Quest_TM_OrreryLantern` | Talk to `npc_tidemarch_orrery_lantern` | OrreryWidow | Fixture |
| `Quest_TM_OrreryBailiff` | Talk to `npc_tidemarch_orrery_bailiff` | OrreryLantern | Fixture |
| `Quest_TM_MoonTablesReturn` | Talk to `npc_tidemarch_almanacker` | OrreryBailiff | Sets `Event_TM_OrreryMended` |
| `Quest_TM_DykeGnawer` | Talk to `npc_tidemarch_lockmaster` | EnteredInTheLedger | Bounty |
| `Quest_TM_DykeGnawerHunt` | Kill `Enemy_DykeGnawer` | DykeGnawer | |
| `Quest_TM_DykeHeld` | Talk to `npc_tidemarch_lockmaster` | DykeGnawerHunt | Sets `Event_TM_DykeHeld`; without it Netside floods after `Quest_TM_Saltgrave` |
| `Quest_TM_Forgeries` | Talk to `npc_tidemarch_chiefbailiff` | EnteredInTheLedger | The Notary's Forgeries |
| `Quest_TM_ForgeriesGil` | Talk to `npc_tidemarch_debtor` | Forgeries | |
| `Quest_TM_ForgeriesReported` | Talk to `npc_tidemarch_chiefbailiff` | ForgeriesGil | Choice; sets `Event_TM_NotaryReported` |
| `Quest_TM_ForgeriesProtected` | Talk to `npc_tidemarch_notary` | ForgeriesGil | Choice; gives `Item_NotarysBands` |
| `Quest_TM_AdmiralsWager` | Talk to `npc_tidemarch_admiral` | UnpaidQueen | Duel |
| `Quest_TM_WagerDuel` | Kill `Enemy_BoardingChampion` | AdmiralsWager | |
| `Quest_TM_WagerWon` | Talk to `npc_tidemarch_admiral` | WagerDuel | Gives `Item_BoardingAxe` |
| `Quest_TM_Saltwives` | Talk to `npc_tidemarch_lockmaster` | EnteredInTheLedger | Escort |
| `Quest_TM_SaltwivesMeet` | Talk to `npc_tidemarch_saltwife` | Saltwives | |
| `Quest_TM_SaltwivesCrossing` | Reach `POI_MoonhytheSaltGate` | SaltwivesMeet | `needs: Escort`, `needs: Timer` |
| `Quest_TM_Saltwort` | Talk to `npc_tidemarch_apothecary` | EnteredInTheLedger | Fetch |
| `Quest_TM_SaltwortBeds` | Reach `POI_TidemarchSaltwortBeds` | Saltwort | |
| `Quest_TM_SaltwortReturn` | Talk to `npc_tidemarch_apothecary` | SaltwortBeds | Gives `Item_SaltwortPoultice` x3 |
| `Quest_TM_DebtsOfTheDead` | Talk to `npc_tidemarch_debtor` | ForgeriesGil | Debts of the Dead |
| `Quest_TM_ShrikeStone` | Reach `POI_TidemarchShrikeStone` | DebtsOfTheDead | |
| `Quest_TM_ShrikeShade` | Kill the shade of `Encounter_TM_ShrikeShade` | ShrikeStone | |
| `Quest_TM_ShrikeClosed` | Talk to `npc_tidemarch_shrine` | ShrikeShade | |
| `Quest_TM_EnvoyTail` | Reach `POI_MoonhytheStrangersHall` | WagerWon | The Dragon's Envoy |
| `Quest_TM_EnvoyDraft` | Talk to `npc_tidemarch_dragonenvoy` | EnvoyTail | |
| `Quest_TM_EnvoyReport` | Talk to `npc_tidemarch_admiral` | EnvoyDraft | |
| `Quest_Bai_Writ` | Talk to `npc_tidemarch_chiefbailiff` | EnteredInTheLedger | `Class_Rogue` only |
| `Quest_Bai_Serve` | Reach `POI_TidemarchDebtrunnerMill` | Bai_Writ | `Class_Rogue` only |
| `Quest_Bai_Collect` | Kill the 4 of `Encounter_TM_Debtrunners` | Bai_Serve | `Class_Rogue` only |
| `Quest_Bai_Sworn` | Talk to `npc_tidemarch_chiefbailiff` | Bai_Collect | `Class_Rogue` only; `RewardClassID` = `Class_Bailiff` |

#### Encounters

| EncounterID | Enemies | Where |
|---|---|---|
| `Encounter_TM_Saltgrave` | 4 `Enemy_Tithed` | Saltgrave's tide-steps and lower floors |
| `Encounter_TM_TitheDocks` | 4 `Enemy_LedgerWarden` (3 with `Event_AV_ShacklesEmbargoed`) | The *Full Measure*'s gangway |
| `Encounter_TM_ShrikeShade` | 1 `Enemy_Tithed` (the Shrike shade) | The Shrike debt-stone |
| `Encounter_TM_Debtrunners` | 4 `Enemy_Debtrunner` | The drowned pump-mill |
| `Encounter_TM_SaltwivesAmbush` | 3 `Enemy_FlatsCrawler` | Midway on the Saltwives' Crossing (not counted) |
| `Encounter_TM_SaltwortBeds` | 3 `Enemy_FlatsCrawler` | The saltwort beds (ambient) |

#### Enemies

| EnemyID | Archetype | Continent | Lore note |
|---|---|---|---|
| `Enemy_Tithed` | Undead, slow, grabbing | Tidemarch | Drowned tithes preserved by salt and the Tallyman's claim |
| `Enemy_LedgerWarden` | Halberdier with flash lantern | Tidemarch | The Church of the Great Ledger's armed servants |
| `Enemy_FlatsCrawler` | Pack scavenger | Tidemarch | Come in with every moon-tide |
| `Enemy_DykeGnawer` | Bounty: giant lamprey | Tidemarch | Bores the Ring-Dyke at the night flood |
| `Enemy_Debtrunner` | Quick, nets in pairs | Tidemarch | Debtors who ran; the Bailiff chain's target |
| `Enemy_BoardingChampion` | Duel (Captain Morwen Hale) | Tidemarch | The navy's deck champion |
| `Enemy_TallymansBailiff` | Boss | Tidemarch (Saltgrave) | The Tallyman's servant, still keeping the books |

#### Items and shops

| ItemID | Type | Restricted to | Price |
|---|---|---|---|
| `Item_BoardingAxe` | Weapon (main hand) | `Class_Warrior`, `Class_Runesmith`, `Class_Sailor`, `Class_Captain` | 170 |
| `Item_TallyKnives` | Weapon (main hand) | `Class_Rogue`, `Class_Bailiff` | 150 |
| `Item_WheellockPistol` | Weapon (off hand) | `Class_Sailor`, `Class_Captain`, `Class_Bailiff` | 160 |
| `Item_DykeShield` | Weapon (off hand) | `Class_Warrior`, `Class_Runesmith` | 165 |
| `Item_PewterBuckler` | Weapon (off hand) | `Class_Cleric`, `Class_Veinwarden` | 140 |
| `Item_OilskinBrigandine` | Armor | — | 175 |
| `Item_NotarysCoat` | Armor | `Class_Sorcerer`, `Class_Rogue`, `Class_Bailiff`, `Class_Cleric`, `Class_Veinwarden` | 150 |
| `Item_NotarysBands` | Armor (accessory) | — | 140 |
| `Item_PocketLedger` | Armor (accessory) | `Class_Bailiff` | (promotion) |
| `Item_ReckoningGin` | Consumable | — | 22 |
| `Item_SaltwortPoultice` | Consumable | — | 18 |

Shops: `Shop_Moonhythe_Arms` (`npc_tidemarch_gunwright`), `Shop_Moonhythe_Outfitter` (`npc_tidemarch_clothier`), `Shop_Moonhythe_Apothecary` (`npc_tidemarch_apothecary`). Stock: `items-and-economy.md`, "Tidemarch: Moonhythe".

#### World events and unlock conditions

| ID | Type | Set by / Target | Effect |
|---|---|---|---|
| `Event_TM_ClauseRead` | World event | `Quest_TM_TheClause` | Tidemarch has answered Eric; the fleet is pledged |
| `UC_TM_ClauseRead` | QuestComplete | `Quest_TM_TheClause` | Gates `Talent_Shared_ArbitersDue`, `Talent_Bai_Lien` |
| `Event_TM_PageTorn` | World event | `Quest_TM_PageTorn` | The Tallyman's pull weakens; Ledger Wardens hostile in Low Town at night |
| `Event_TM_PageKept` | World event | `Quest_TM_PageKept` | The Church stays strong; the Tallyman's seal still fails first |
| `Event_TM_DebtSold` | World event | `Quest_TM_DebtSold` | Arkhmuth holds the debt; the Sunwound's dialogue and its Tidemarch Embassy storyline change |
| `Event_TM_DykeHeld` | World event | `Quest_TM_DykeHeld` | Without it, Netside floods after `Quest_TM_Saltgrave` |
| `Event_TM_DrawnLotFreed` | World event | `Quest_TM_DrawnLotReturn` | The nine debtors are home; the Archnotary weakened |
| `Event_TM_NotaryReported` | World event | `Quest_TM_ForgeriesReported` | Prudence Wyle replaced; the forty-one accounts reopened |
| `Event_TM_OrreryMended` | World event | `Quest_TM_MoonTablesReturn` | The Saltwives' Crossing timer is 8 minutes instead of 6 |

#### Classes, trees and talents (proposals)

| ID | Kind | Notes |
|---|---|---|
| `Class_Bailiff` | Class (promotion) | `PromotedFromClassID` = `Class_Rogue`; `StartingAttributesEffect` = `GE_Promotion_Bailiff`; starting talent `Talent_Bai_ServeWrit`; trees `Tree_Rogue`, `Tree_Bailiff`; starting item `Item_PocketLedger` |
| `Tree_Bailiff` | Talent tree | |
| `Talent_Bai_ServeWrit` | Talent, tier 3 | Granted on promotion |
| `Talent_Bai_Collect` | Talent, tier 4 | Prerequisite ServeWrit |
| `Talent_Bai_Lien` | Talent, tier 5 | Prerequisite Collect; gated `UC_TM_ClauseRead` |
| `GE_Promotion_Bailiff` | Gameplay effect | +15 health, +20 stamina, +10 poise, +2 attack, +1 defense |
| `Talent_Shared_ArbitersDue` | Talent, `Tree_ShadowPath`, Special | Gated `UC_TM_ClauseRead`; granted by `Quest_TM_TheClause` |

### The Sunwound (`Continent_Sunwound`)

`continents/continent-07-sunwound.md`. Travel-map position (0.94, 0.45); capital Gildmaw; opens after
`Quest_WM_FourthLetter`. Proposed: none of these IDs are in the DataTables yet.

#### Points of interest and moorings

| POI | Where | Notes |
|---|---|---|
| `POI_GildmawSupplicantsLedge` | Supplicants' Ledge, the outer cliffs below Gildmaw | **Mooring** (keeper `npc_sunwound_scenter`, Ferry role): passage on *the Hesper*; own Skua/Albatross, or any own ship with `Item_ToothToken` |
| `POI_GildmawTributeStair` | Foot of the Tribute Stair | The Tribute-Crier and the bounty board |
| `POI_GildmawShineAltar` | Mid-landing of the Tribute Stair | Rest point and respawn (`npc_sunwound_shrine`) |
| `POI_GildmawGiltCourt` | The Gilt Court on the crest | The Steward |
| `POI_GildmawHallOfDrops` | The Gilt Court's south wing | The Font of Drops; Lady Imra |
| `POI_GildmawHoardVaults` | Vault doors in the rim face | The Hoard Lock, the drained Kindled, the embassy's business |
| `POI_GildmawCrownOfTeeth` | The ledge beyond the Throat | Arkhmuth's audience; the King's Bite arena |
| `POI_GildmawKeptTerraces` | Terraces 4-6 | Goodwife Merel's street |
| `POI_GildmawTitheMarket` | The market terrace | Tobit Larkspur; the Tooth Post |
| `POI_GildmawSloughWarrens` | Under the terraces | The Scaleforge; the basking halls |
| `POI_GildmawStrangersTerrace` | The walled spur | Doctor Sev; the Tidemarch embassy |
| `POI_GildmawLowerGate` | Gatehouse to the Tiers road | Durrik Without's post |
| `POI_GildmawUnkeptCistern` | Old cistern under terrace 5 | Joss Harrow in the city |
| `POI_SunwoundMoltings` | Threshold of the Slough Hall | `Quest_SW_Moltings` |
| `POI_SunwoundMoltingsMouth` | Cave mouth of the Moltings | Yrrhane |
| `POI_SunwoundGreatSlough` | The Slough Hall | Boss arena |
| `POI_SunwoundCloudWells` | Cloud-well towers on the Tiers | The water caravan's start |
| `POI_SunwoundScorchRoad` | Road across the Scorch's edge | The caravan raid |
| `POI_SunwoundScorchSandbar` | Sandbars downwind of Vesk | Polishing sand |
| `POI_SunwoundGlassDrakeNest` | Rock overhangs on the Scorch | The Glass Drake |
| `POI_SunwoundHathrelsFall` | Crater on the Scorch | Hathrel's last scale; feral Sloughs |
| `POI_SunwoundRingOfGlass` | Duel ground on the Scorch's near edge | Lady Imra's duel |
| `POI_SunwoundVesk` | Streets of the Melted City | The Glassed |
| `POI_SunwoundVeskThrone` | Vesk's glass throne-hall | The last king's tablet |
| `POI_SunwoundUnkeptHills` | The Unkept camp and hidden landing | Joss Harrow; the runaway-hunters |
| `POI_SunwoundOssivethEyrie` | Ossiveth's mesa in the Eyries | Her barracks; her eyrie |
| `POI_SunwoundEyries` | A Kindled house in the Eyries | The withheld tribute |
| `POI_SunwoundEyrieBeacon` | The Eyrie Landing mesa-top | The Outflow beacon |

#### NPCs

| NPC id | Name | NpcRole | Notes |
|---|---|---|---|
| `npc_sunwound_arkhmuth` | Arkhmuth, the Jaw That Remains | Storyteller | God-King (LLM persona) |
| `npc_sunwound_ossiveth` | Ossiveth the Patient | Storyteller | Brood, eldest; rival |
| `npc_sunwound_yrrhane` | Yrrhane the Bright | Storyteller | Brood, youngest; adopts orphans |
| `npc_sunwound_steward` | Steward Caddoc of the Twentieth Drop | Storyteller | The Gilt Court |
| `npc_sunwound_scenter` | Ninety-Third-of-the-Left-Flank | Ferry | Arkhmuth's Slough; keeper of Supplicants' Ledge |
| `npc_sunwound_herald` | Herald Oriel of the Fifth Drop | Storyteller | Announces arrivals |
| `npc_sunwound_dropmistress` | Lady Imra of the Twelfth Drop | Storyteller | Dragon-sworn trainer; duel |
| `npc_sunwound_unkept` | Joss Harrow | Storyteller | Leader of the Unkept |
| `npc_sunwound_keptmatron` | Goodwife Merel Ashby | Storyteller | Kept townsfolk |
| `npc_sunwound_sloughsmith` | Seventh-of-the-Brow | Vendor | `Shop_Gildmaw_Scaleforge` |
| `npc_sunwound_tithemerchant` | Tobit Larkspur | Vendor | `Shop_Gildmaw_TitheMarket` |
| `npc_sunwound_bloodalchemist` | Doctor Sev of the Third Drop | Vendor | `Shop_Gildmaw_Apothecary` |
| `npc_sunwound_tidemarchambassador` | Ambassador Hollen Merrin | Storyteller | Tidemarch's envoy |
| `npc_sunwound_crier` | Tribute-Crier Amos Dray | Storyteller | Petitions and bounties |
| `npc_sunwound_dwarfmercenary` | Durrik Without | Storyteller | Unguilded dwarf from Ashveil |
| `npc_sunwound_orphanslough` | Eleventh-of-the-Wing | Storyteller | Hathrel's orphaned Slough |
| `npc_sunwound_shrine` | The Shine Altar | Shrine | Rest point |
| `npc_sunwound_hoardlock_link` | The Last Link | Fixture | The Hoard Lock's answer |
| `npc_sunwound_hoardlock_gold`, `npc_sunwound_hoardlock_egg`, `npc_sunwound_hoardlock_register`, `npc_sunwound_hoardlock_crown` | The Hoard Lock's decoys | Fixture | Authored lines only |
| `npc_sunwound_vesktablet` | The last king's tablet | Fixture | Vesk |
| `npc_sunwound_drainedbody` | The drained Kindled | Fixture | The Counting of Drops |
| `npc_sunwound_eyriebeacon` | The Outflow beacon | Fixture | The Eyrie Landing |

#### Quests

| QuestID | Objective | Requires | Notes |
|---|---|---|---|
| `Quest_SW_Supplicant` | Talk to `npc_sunwound_scenter` | `Quest_WM_FourthLetter` | Main; charts the mooring |
| `Quest_SW_FourthLetter` | Talk to `npc_sunwound_steward` | Supplicant | Main; Eric's fourth letter |
| `Quest_SW_Moltings` | Reach `POI_SunwoundMoltings` | FourthLetter | Main |
| `Quest_SW_TrialOfTeeth` | Kill `Enemy_GreatSlough` | Moltings | Main; boss |
| `Quest_SW_Audience` | Talk to `npc_sunwound_arkhmuth` | TrialOfTeeth | Main; the bargain |
| `Quest_SW_Sworn` | Talk to `npc_sunwound_arkhmuth` | Audience | Main, accept (`needs: Choice`); sets `Event_SW_BargainSworn` |
| `Quest_SW_Refusal` | Talk to `npc_sunwound_steward` | Audience | Main, refuse (`needs: Choice`) |
| `Quest_SW_KingsBite` | Kill `Enemy_ArkhmuthCrowned` | Refusal | Main; yield boss (`needs: Yield`); grants `Talent_Shared_Unbowed`, sets `Event_SW_BargainRefused` |
| `Quest_SW_UnkeptCistern` | Talk to `npc_sunwound_unkept` | FourthLetter | Side: the Unkept |
| `Quest_SW_UnkeptScout` | Reach `POI_SunwoundUnkeptHills` | UnkeptCistern | |
| `Quest_SW_UnkeptHunters` | Kill `Encounter_SW_RunawayHunters` (3) | UnkeptScout | `needs: Choice` (excludes UnkeptBetrayed) |
| `Quest_SW_UnkeptFreed` | Talk to `npc_sunwound_unkept` | UnkeptHunters | Sets `Event_SW_UnkeptFreed` (refugees in Valcrest) |
| `Quest_SW_UnkeptBetrayed` | Talk to `npc_sunwound_steward` | UnkeptCistern | `needs: Choice` (excludes UnkeptHunters); sets `Event_SW_UnkeptBetrayed` |
| `Quest_SW_Crumbling` | Talk to `npc_sunwound_orphanslough` | FourthLetter | Side: the Crumbling |
| `Quest_SW_HathrelsFall` | Reach `POI_SunwoundHathrelsFall` | Crumbling | |
| `Quest_SW_FeralSloughs` | Kill `Encounter_SW_FeralSloughs` (4) | HathrelsFall | |
| `Quest_SW_Adopted` | Talk to `npc_sunwound_yrrhane` | FeralSloughs | `Item_SloughScale` x3 |
| `Quest_SW_Shine` | Talk to `npc_sunwound_keptmatron` | FourthLetter | Side: Shine for the Walls |
| `Quest_SW_ShineSand` | Reach `POI_SunwoundScorchSandbar` | Shine | |
| `Quest_SW_ShineReturn` | Talk to `npc_sunwound_keptmatron` | ShineSand | |
| `Quest_SW_GlassDrakePosted` | Talk to `npc_sunwound_crier` | Supplicant | Side: bounty |
| `Quest_SW_GlassDrake` | Kill `Enemy_GlassDrake` | GlassDrakePosted | |
| `Quest_SW_GlassDrakeClaim` | Talk to `npc_sunwound_crier` | GlassDrake | |
| `Quest_SW_DrainedKindled` | Talk to `npc_sunwound_dropmistress` | FourthLetter | Side: the Counting of Drops |
| `Quest_SW_DrainedBody` | Talk to `npc_sunwound_drainedbody` | DrainedKindled | |
| `Quest_SW_SevsPhials` | Talk to `npc_sunwound_bloodalchemist` | DrainedBody | |
| `Quest_SW_OssivethsDrops` | Kill `Encounter_SW_OssivethsDrops` (4) | SevsPhials | |
| `Quest_SW_DropsConfronted` | Talk to `npc_sunwound_ossiveth` | OssivethsDrops | Sets `Event_SW_HungerRevealed` |
| `Quest_SW_ImraChallenge` | Talk to `npc_sunwound_dropmistress` | FourthLetter | Side: the Twelfth Drop |
| `Quest_SW_ImraDuel` | Kill `Enemy_KindledDuelist` | ImraChallenge | `needs: Yield` |
| `Quest_SW_Embassy` | Talk to `npc_sunwound_tidemarchambassador` | FourthLetter | Side: the Tidemarch Embassy |
| `Quest_SW_EmbassyWitness` | Talk to `npc_sunwound_steward` | Embassy | `needs: WorldVariant` (reads `Event_TM_DebtSold`, `Event_TM_PageTorn`, `Event_TM_PageKept`) |
| `Quest_SW_CaravanHire` | Talk to `npc_sunwound_tithemerchant` | FourthLetter | Side: Water for the Tiers |
| `Quest_SW_CaravanEscort` | Reach `POI_SunwoundCloudWells` | CaravanHire | |
| `Quest_SW_CaravanRaid` | Kill `Encounter_SW_CaravanRaid` (4) | CaravanEscort | `needs: Escort` |
| `Quest_SW_CaravanPaid` | Talk to `npc_sunwound_tithemerchant` | CaravanRaid | `needs: Escort` |
| `Quest_SW_VeskRumour` | Talk to `npc_sunwound_dwarfmercenary` | FourthLetter | Side: the Melted City |
| `Quest_SW_VeskGlassed` | Kill `Encounter_SW_Vesk` (4) | VeskRumour | |
| `Quest_SW_VeskTablet` | Talk to `npc_sunwound_vesktablet` | VeskGlassed | |
| `Quest_SW_VeskReport` | Talk to `npc_sunwound_dwarfmercenary` | VeskTablet | |
| `Quest_SW_HoardRiddle` | Talk to `npc_sunwound_steward` | TrialOfTeeth | Side: the Hoard Lock |
| `Quest_SW_HoardLock` | Talk to `npc_sunwound_hoardlock_link` | HoardRiddle | Puzzle with decoys; `Item_WhiteScaleCloak` |
| `Quest_SW_OutflowBeacon` | Talk to `npc_sunwound_scenter` | FourthLetter | Side: a Token for the Outflow |
| `Quest_SW_OutflowBeaconLit` | Talk to `npc_sunwound_eyriebeacon` | OutflowBeacon | |
| `Quest_SW_ToothToken` | Talk to `npc_sunwound_steward` | OutflowBeaconLit | `Item_ToothToken`; sets `Event_SW_ToothToken` |
| `Quest_Drs_FirstDrop` | Talk to `npc_sunwound_dropmistress` | `Quest_SW_Sworn` | Dragon-sworn; grants `Talent_Drs_FirstDrop` |
| `Quest_Drs_SecondDrop` | Kill `Encounter_SW_WithheldTribute` (3) | Drs_FirstDrop | Grants `Talent_Drs_EmberBreath` |
| `Quest_Drs_ThirdDrop` | Talk to `npc_sunwound_arkhmuth` | Drs_SecondDrop | Sets `Event_Drs_ThirdDrop` |

#### Encounters

| EncounterID | Enemies | Where |
|---|---|---|
| `Encounter_SW_RunawayHunters` | `Enemy_KindledGuard` x3 | `POI_SunwoundUnkeptHills` |
| `Encounter_SW_FeralSloughs` | `Enemy_Slough` x4 | `POI_SunwoundHathrelsFall` |
| `Encounter_SW_OssivethsDrops` | `Enemy_KindledGuard` x4 | `POI_SunwoundOssivethEyrie` |
| `Encounter_SW_CaravanRaid` | `Enemy_Slough` x4 | `POI_SunwoundScorchRoad` |
| `Encounter_SW_Vesk` | `Enemy_Glassed` x4 | `POI_SunwoundVesk` |
| `Encounter_SW_WithheldTribute` | `Enemy_KindledGuard` x3 | `POI_SunwoundEyries` |
| `Encounter_SW_MoltingsFerals` | `Enemy_Slough` (ambient, not counted by any quest) | The Moltings' galleries |

#### Enemies

| EnemyID | Archetype | Continent | Lore note |
|---|---|---|---|
| `Enemy_Slough` | Small swarmer; scale-flick; cling | Sunwound | Sloughs crumbled feral after their dragon died |
| `Enemy_KindledGuard` | Halberdier with ember breath | Sunwound | Dragon-blooded soldiers |
| `Enemy_GlassDrake` | Mini-boss: light beam | Sunwound (the Scorch) | A feral drake fused to living glass |
| `Enemy_Glassed` | Shatter and reform | Sunwound (Vesk) | The melted people of Vesk |
| `Enemy_KindledDuelist` | Duelist; yields | Sunwound (Ring of Glass) | Lady Imra of the Twelfth Drop |
| `Enemy_GreatSlough` | Boss | Sunwound (the Moltings) | Arkhmuth's 300-year-old shed skin |
| `Enemy_ArkhmuthCrowned` | Boss; yield fight | Sunwound (Crown of Teeth) | The God-King himself; the death-fight is the eclipse finale's |

#### Items and shops

| ItemID | Type | Restricted to | Price | Sold at |
|---|---|---|---|---|
| `Item_ScaleforgedBlade` | Weapon | `Class_Warrior`, `Class_Runesmith` | 360 | `Shop_Gildmaw_Scaleforge` |
| `Item_ToothMace` | Weapon | `Class_Cleric`, `Class_Veinwarden` | 340 | `Shop_Gildmaw_Scaleforge` |
| `Item_FangDaggers` | Weapon | `Class_Rogue`, `Class_Bailiff` | 330 | `Shop_Gildmaw_Scaleforge` |
| `Item_EmberStaff` | Weapon | `Class_Sorcerer` | 340 | `Shop_Gildmaw_Scaleforge` |
| `Item_ScaleCutlass` | Weapon | `Class_Sailor`, `Class_Captain` | 340 | `Shop_Gildmaw_Scaleforge` |
| `Item_GiltScaleMail` | Armor (body) | `Class_Warrior`, `Class_Runesmith`, `Class_Cleric`, `Class_Veinwarden` | 360 | `Shop_Gildmaw_TitheMarket` |
| `Item_WhiteScaleCloak` | Armor (body) | — | 340 | `Shop_Gildmaw_TitheMarket`; `Quest_SW_HoardLock` |
| `Item_SunglassLens` | Armor (accessory) | — | 260 | `Shop_Gildmaw_Apothecary` |
| `Item_EmberDraught` | Consumable | — | 25 | `Shop_Gildmaw_Apothecary` |
| `Item_DilutedDrop` | Consumable | — | 30 | `Shop_Gildmaw_Apothecary` |
| `Item_SloughScale` | Material | — | 40 | `Shop_Gildmaw_Scaleforge`; feral Sloughs; `Quest_SW_Adopted` |
| `Item_ToothToken` | QuestItem | — | not sold | `Quest_SW_ToothToken` |

Shops: `Shop_Gildmaw_Scaleforge` (`npc_sunwound_sloughsmith`), `Shop_Gildmaw_TitheMarket`
(`npc_sunwound_tithemerchant`), `Shop_Gildmaw_Apothecary` (`npc_sunwound_bloodalchemist`). Stock:
`items-and-economy.md`, "The Sunwound: Gildmaw".

#### World events and unlock conditions

| ID | Type | Set by / Target | Meaning |
|---|---|---|---|
| `Event_SW_BargainSworn` | World event | `Quest_SW_Sworn` | The player swore to Arkhmuth |
| `Event_SW_BargainRefused` | World event | `Quest_SW_KingsBite` | The player refused and drew the King's blood |
| `Event_SW_UnkeptFreed` | World event | `Quest_SW_UnkeptFreed` | Kept families escaped; refugees appear in Galeport and Millhaven |
| `Event_SW_UnkeptBetrayed` | World event | `Quest_SW_UnkeptBetrayed` | The Unkept were handed to the Steward |
| `Event_SW_HungerRevealed` | World event | `Quest_SW_DropsConfronted` | The player can ask Arkhmuth what he will eat after the gods |
| `Event_SW_ToothToken` | World event | `Quest_SW_ToothToken` | Any own ship may use the Outflow |
| `Event_Drs_ThirdDrop` | World event | `Quest_Drs_ThirdDrop` | The third drop, from the King's blood |
| `UC_SW_BargainSworn` | WorldEventComplete | `Event_SW_BargainSworn` | Opens `Tree_Dragonsworn` |
| `UC_SW_BargainRefused` | WorldEventComplete | `Event_SW_BargainRefused` | Gates `Talent_Shared_Unbowed` |
| `UC_Drs_ThirdDrop` | WorldEventComplete | `Event_Drs_ThirdDrop` | Gates `Talent_Drs_JawOfTheKing` |

Read here, set elsewhere: `Event_TM_DebtSold`, `Event_TM_PageTorn`, `Event_TM_PageKept` (Tidemarch).

#### Classes, trees and talents

| ID | Kind | Notes |
|---|---|---|
| `Tree_Dragonsworn` | Shared talent tree (any class) | Gated by `UC_SW_BargainSworn`; see `classes-and-talents.md` |
| `Talent_Drs_FirstDrop` | Talent, tier 3 | +Max Health, fire resistance; the Hoard's due |
| `Talent_Drs_EmberBreath` | Talent, tier 4 | Ember-breath cone |
| `Talent_Drs_ScaledHide` | Talent, tier 4 | Damage reduction above half health |
| `Talent_Drs_JawOfTheKing` | Talent, tier 5 | Healing bite-lunge; gated `UC_Drs_ThirdDrop` |
| `Talent_Shared_Unbowed` | Shared talent (special) | +Max Poise; immune to roar and fear staggers; gated `UC_SW_BargainRefused` |
