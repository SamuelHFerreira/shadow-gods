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
| `Continent_Valcrest` | Valcrest Reach | **Playable (vertical slice)** | The last human kingdom, King Eric's domain; playable region: Emberfall Vale, a rural borderland near the capital, Corvane Keep. |
| `Continent_Duskmere` | Duskmere | Stub | Haunted moors and swamps, an old domain tied to the Shadow God; undead. |
| `Continent_Ashveil` | Ashveil Peaks | Stub | Volcanic peaks, dwarven forge-cities, steampunk aesthetic. |
| `Continent_Thistlewind` | Thistlewind Isles | Stub | Jungle archipelago, halflings and elves, druidic traditions. |
| `Continent_Kharsad` | Kharsad Dunes | Stub | Deserts, Beastkin tribes, and forbidden-magic cultists. |

## Enemies (`EnemyID`, vertical-slice bestiary)
| EnemyID | Archetype | Continent | Lore note |
|---|---|---|---|
| `Enemy_Undead_Wight` | Undead, slow, high poise | Valcrest (incursion) | Remnants of the last war against the gods |
| `Enemy_Beastkin_Alpha` | Elite with phase transition (~50% HP) | Valcrest | In-fiction origin of the player's `Talent_War_BeastformShift` |
| `Enemy_Cultist_Warlock` | Ranged caster | Valcrest | Practitioner of forbidden magic (source: "Magias proibidas") |
| `Enemy_Barrow_Warden` | Boss: armoured Wight captain | Valcrest (Ashgrave Barrow) | The dead captain at the bottom of Ashgrave Barrow, still wearing Antiga Alexandria's sigil |
| `Enemy_SkyPirate`, `Enemy_PirateGunner`, `Enemy_Smuggler`, `Enemy_AetherWraith`, `Enemy_Duelist`, `Enemy_PirateLord` | See `bestiary.md`, "Galeport's foes" | Valcrest (Galeport) | Captain Vex's raiders, their smugglers, the spoiled aether, the tavern's champion |

## Quests (`QuestID`, `Content/Data/DT_Quests.csv`)
Every QuestID is also a registered gameplay tag (`Config/DefaultGameplayTags.ini`), so
`QuestComplete` unlock conditions can test it.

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
