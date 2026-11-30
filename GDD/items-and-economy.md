# Shadow Gods — Items and Economy

## Starting kit and the vertical-slice shop

All items below live in the `Shop_Vale_General` shop table and/or as class starting
kits, sold in Emberfall Vale (see `continents/continent-01-valcrest.md`). Prices are
in the base currency unit; class restrictions gate what a given `ClassID` can
equip/purchase.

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

Design notes: the unrestricted items (`Item_ShortSword`, `Item_LeatherArmor`, both
consumables) exist so any class/race combination has a viable, affordable baseline
loadout before spending on their class-restricted weapon and accessory. The
accessory slots (`Item_HolySymbol`, `Item_SpellbookTome`) are intentionally framed
as *class focus items* rather than generic armor — a Cleric's holy symbol and a
Sorcerer's spellbook tome are both small, direct nods to two of the source lore's
signature relics (a divine conduit, and a bound spellbook) scaled down to a starter
item rather than the artifact-tier versions described below.

## What items do (implemented)

Wearables have an `EquipSlot` and a native `EquipEffect` (`Source/ShadowGods/Public/Abilities/ShadowGodsNativeEffects.h`,
`UGE_Item_*`). The most valuable usable item per slot is equipped automatically, so buying an
upgrade equips it. Class base stats exclude the starting kit, so a fresh character's totals match
its class design and shop items are genuine upgrades where they exist (leather armour for the
Sorcerer and Rogue).

| ItemID | Slot | While worn |
|---|---|---|
| `Item_ShortSword` | Main hand | +2 Attack Power |
| `Item_Longsword`, `Item_ClericMace`, `Item_ApprenticeStaff`, `Item_RogueDaggers` | Main hand | +3 Attack Power |
| `Item_KiteShield` | Off hand | +2 Defense, +10 Max Poise |
| `Item_Buckler` | Off hand | +1 Defense, +5 Max Poise |
| `Item_HolySymbol`, `Item_SpellbookTome` | Accessory | +20 Max Mana |
| `Item_ClothArmor` | Body | +1 Defense |
| `Item_LeatherArmor` | Body | +2 Defense |
| `Item_ChainmailArmor` | Body | +3 Defense |
| `Item_HealingPotion` | - | Drink (F): heals 50% / 40% / 35% of max health on Easy / Normal / Hard; topped up for free at the shrine and on respawn |
| `Item_StaminaTonic` | - | Drink (G): refills stamina |

**Data-driven gear and consumables.** New gear needs no effect class: its `EquipStats` column
(`AttackPower=4;MaxPoise=5`) is applied through one generic effect while it is worn. Consumables
other than the potion and the tonic use the **consumable slot**: C uses the selected one, V
selects the next one held, and the HUD shows it under the gold line ("Vent Salts x2 [C]   1/3
[V]"). Using one takes 0.7 s, and a stagger interrupts it, as with a potion. What it does comes from
its `UseEffect`: `Heal` and `Restore` give back a fraction of health, stamina, mana or poise at
once; `Buff` adds stats for a time; `HealOverTime` gives back a fraction of health once a second
over its duration. Column details: `data-dictionary.md`, "Item effect and shop columns".

**The off hand decides the guard.** Every class can raise a guard (hold right mouse), but how
much of a blocked frontal hit gets through, and what it costs in stamina, depends on what the
character holds (`UExecCalc_Damage::GetGuardValues`):

| Guard | Who | Damage through | Poise through | Stamina per point of damage |
|---|---|---|---|---|
| Shield (`Item_KiteShield`) | Warrior | 15% | 25% | 1.2 |
| Buckler (`Item_Buckler`) | Cleric | 30% | 40% | 1.3 |
| Weapon or staff | Sorcerer, Rogue | 50% | 60% | 1.5 |

A guard raised just before the hit lands (the perfect-block window: 0.35 / 0.25 / 0.2 s on
Easy / Normal / Hard) stops the hit completely for a quarter of the stamina. The window only
opens when the guard has been down for half a second, so tapping block repeatedly doesn't work.
Too little stamina breaks the guard: the hit lands in full with double poise damage.

## Ships (`Shop_Galeport_Shipyard`)

Airships are items of type `Vessel`: never equipped, bought one of each from Shipbroker Oswin
Larke at Galeport's shipyard. A ship lets its owner sail between the moorings they have charted;
the most valuable one is their flagship and moors at a berth in Galeport. Plan, berths and voyages:
`Game/Docs/galeport.md`, "Ships of one's own". Class facts (length, crew, the broker's lines, the
kit mesh) live in `Source/ShadowGods/Public/Items/ShadowGodsVessels.h`.

| ItemID | Class | Restricted to | Price | Captain's price |
|---|---|---|---|---|
| `Vessel_Petrel` | Petrel-class Aether Skiff, 9.4 m | — | 450 | 338 |
| `Vessel_Tern` | Tern-class Courier Cutter, 21 m | — | 900 | 675 |
| `Vessel_Kittiwake` | Kittiwake-class Passenger Packet, 36 m | — | 1500 | 1125 |
| `Vessel_Cormorant` | Cormorant-class Merchant Lugger, 40 m | — | 2400 | 1800 |
| `Vessel_Skua` | Skua-class Frigate, 48 m | `Class_Captain` | 3800 | 2850 |
| `Vessel_Albatross` | Albatross-class Heavy Galleon, 58 m | `Class_Captain` | 5500 | 4125 |
| `Vessel_WrensLantern` | Wren's Lantern, a Tern-class cutter | — | not sold (value 900) | `Quest_Cap_FirstCommand`'s reward |

Rules (server-side, `UShadowGodsVendorComponent`):
- one of each ship;
- an item's `RestrictedToClassIDs` gates its purchase as well as its use (every shop);
- Captains pay 25% less for ships, and only for ships. The same price function serves the shop's
  list and the purchase.

Design notes: average players finish the main story with about 500 gold, and completionists with
about 1,800-2,200. A Petrel is within an average player's reach by the end. A completionist can
afford a Kittiwake, or a Cormorant as a Captain. The warships are a goal beyond the slice. A
Sailor who becomes a Captain gets a Tern for free: the Wren's Lantern, their first command.

## The four kingdoms' economies (proposal)

Designed, not built: the shops and signature items of the four kingdoms beyond Valcrest
(`world-map.md`). No `ItemID` or `ShopID` in this section has a DataTable row yet.

**One currency.** Each kingdom has its own money in fiction (Ashveil's load-marks,
Thistlewind's glass tears and shell-strings, Tidemarch's tallies and royal notes, the
Sunwound's bitten "lent gold"), but the game keeps a single currency. Shops price in gold and
may show the local coin as a glyph or a line of flavour.

**Tiers.** Each kingdom sells one tier of gear above the last, in step with its recommended
levels (`needs: LevelCap20`):

| Tier | Kingdoms | Levels | Main hand | Body armour | Accessories | Consumables |
|---|---|---|---|---|---|---|
| Slice | Valcrest | 1-7 | +2/+3 Attack Power, 25-60 g | +1 to +3 Defense, 25-70 g | +20 Max Mana, 40-60 g | 8-10 g |
| I | Ashveil, Tidemarch | 7-11 | +4, 150-170 g | +3/+4, 150-180 g | 140 g | 12-22 g |
| II | Thistlewind | 10-14 | +5, 230-240 g | +4/+5, 220-250 g | 180 g | 14-18 g |
| III | The Sunwound | 14-18 | +6, 330-360 g | +5/+6, 340-360 g | 260 g | 25-30 g |

**Gold.** Each kingdom pays about 500-600 gold on its main thread and 800-850 on its side
storylines. A player who finishes all four, after re-equipping once per kingdom, can afford a
Cormorant, or a Skua as a Captain: the bigger hulls the Thistle Gales and the Sunwound's lanes
reward (`world-map.md`, "Sky-lanes"). No kingdom sells ships; Galeport's shipyard stays the only
one.

**Rules carried over and what they need.**
- `RestrictedToClassIDs` gates purchase and use in every shop. Promoted classes are listed with
  their base class, as `Item_Cutlass` lists `Class_Sailor` and `Class_Captain`. The promotions
  proposed in `classes-and-talents.md` also need adding to their base class's existing kit, or a
  promoted character would lose it: `Class_Runesmith` to `Item_Longsword`, `Item_KiteShield` and
  `Item_ChainmailArmor`; `Class_Veinwarden` to `Item_ClericMace`, `Item_Buckler`,
  `Item_HolySymbol` and `Item_ChainmailArmor`; `Class_Bailiff` to `Item_RogueDaggers` and
  `Item_ClothArmor`.
- The new consumables (`Item_VentSalts`, `Item_Slagcake`, `Item_DreamTea`, `Item_RainTea`,
  `Item_ReckoningGin`, `Item_SaltwortPoultice`, `Item_EmberDraught`, `Item_DilutedDrop`) are
  plain `UseEffect` rows used from the consumable slot (C, V to pick); their columns are listed in
  `data-dictionary.md`, "Item effect and shop columns". New gear writes its bonuses as `EquipStats`
  (the "While worn" column below, e.g. `AttackPower=4;MaxPoise=5`). What still `needs: NewEffect`
  (its advanced part) is marked so below: resistances, procs, auras and drain changes.
- A shop row can wait for a world event (`RequiredWorldEvent`, e.g. stock that appears once a
  kingdom's choice is made); price changes are `needs: WorldVariant`'s extended part.
- Materials (`Item_VeinglassShard`, `Item_SloughScale`) use the existing `Material` item type and
  quest keys (`Item_ToothToken`) the existing `QuestItem` type. `Item_WayfindersCharm` is a worn
  accessory instead.
- Prices move with each kingdom's choices (`needs: WorldVariant`); each kingdom below says how.

### Ashveil: Ballast

#### Currency

Ashveil pays in **load-marks**: iron coins stamped with their own weight, so that every coin is its
own receipt. The Assay guild exchanges Valcrest gold for load-marks at par at the Weigh-Gate and
back again at the Mouth Piers. The game keeps a single currency: load-marks are flavour on Ballast's
shop screens (the price shows the gold value with a load-mark glyph). Bulk trade runs in **ballast
pigs**, iron ingots of a standard weight that Galeport's airships carry and drop as ballast.

#### Signature items

Tier I: main hands +3/+4 Attack Power and body armour +3/+4 Defense, at 140-180 gold (the slice's
are +2/+3 and +1..+3 at 25-70). Restrictions list promoted classes with their base class, as
`Item_Cutlass` lists `Class_Sailor` and `Class_Captain`.

| ItemID | Type | Slot | Restricted to | Price | While worn |
|---|---|---|---|---|---|
| `Item_RunedWarhammer` | Weapon | MainHand | `Class_Warrior`, `Class_Runesmith` | 170 | +4 Attack Power, +5 Max Poise. The Runesmith's starting item (the masterpiece hammer) |
| `Item_AnvilShield` | Weapon (off hand) | OffHand | `Class_Warrior`, `Class_Runesmith` | 160 | +3 Defense, +15 Max Poise (guards as a shield) |
| `Item_SmeltersMace` | Weapon | MainHand | `Class_Cleric`, `Class_Veinwarden` | 160 | +4 Attack Power |
| `Item_RunecutRod` | Weapon | MainHand | `Class_Sorcerer` | 160 | +3 Attack Power, +20 Max Mana |
| `Item_RailhookKnives` | Weapon | MainHand | `Class_Rogue`, `Class_Bailiff` | 155 | +4 Attack Power |
| `Item_RivetPistol` | Weapon (off hand) | OffHand | `Class_Sailor`, `Class_Captain` | 150 | +2 Attack Power, +10 Max Stamina |
| `Item_GuildPlate` | Armor | Body | `Class_Warrior`, `Class_Cleric`, `Class_Runesmith`, `Class_Veinwarden` | 180 | +4 Defense, +10 Max Poise |
| `Item_QuiltedAshcoat` | Armor | Body | — | 150 | +3 Defense, +10 Max Stamina |
| `Item_AshMask` | Armor (accessory) | Accessory | — | 140 | +15 Max Stamina; ash-storms and steam vents don't blind or choke the wearer (`needs: NewEffect`) |
| `Item_VentSalts` | Consumable | None | — | 18 | Sniffed: +20 Max Poise for 30 s (`Buff`, `MaxPoise=20`, 30 s) |
| `Item_Slagcake` | Consumable | None | — | 12 | Eaten: restores 15% of max health over 10 s (`HealOverTime`, `Health=0.15`, 10 s) |

#### Materials

| ItemID | Type | Value | Notes |
|---|---|---|---|
| `Item_VeinglassShard` | Material | 40 (sell value; never sold in shops) | Crystallised vein-mana, glowing blue-white. Quest material for `Quest_AV_VeinglassGallery`; Nesso Ivaine buys it; the Runecut uses it to grave runes. A seed for the future crafting class (`classes-and-talents.md`, Ferreiro) |

#### Shops

`Shop_Ballast_Arms` — Ulfa Smelt (`npc_ashveil_weaponsmith`), the Scale-Market.

| ItemID | Price | Stock |
|---|---|---|
| `Item_RunedWarhammer` | 170 | -1 |
| `Item_AnvilShield` | 160 | -1 |
| `Item_SmeltersMace` | 160 | -1 |
| `Item_RunecutRod` | 160 | -1 |
| `Item_RailhookKnives` | 155 | -1 |
| `Item_RivetPistol` | 150 | -1 |
| `Item_Longsword` | 60 | -1 |
| `Item_KiteShield` | 50 | -1 |
| `Item_ShortSword` | 25 | -1 |

`Shop_Ballast_Armour` — Bodra Smelt (`npc_ashveil_armourer`), the Scale-Market.

| ItemID | Price | Stock |
|---|---|---|
| `Item_GuildPlate` | 180 | -1 |
| `Item_QuiltedAshcoat` | 150 | -1 |
| `Item_AshMask` | 140 | 3 |
| `Item_ChainmailArmor` | 70 | -1 |
| `Item_LeatherArmor` | 30 | -1 |

`Shop_Ballast_Alchemy` — Nesso Ivaine (`npc_ashveil_alchemist`), the Bellows Tier.

| ItemID | Price | Stock |
|---|---|---|
| `Item_HealingPotion` | 10 | -1 |
| `Item_StaminaTonic` | 8 | -1 |
| `Item_VentSalts` | 18 | -1 |
| `Item_Slagcake` | 12 | -1 |

Design note on prices: Tier I weapons cost about three times the slice's (150-170 against 45-60) for
one to two points more Attack Power; Guild Plate (180) is Ashveil's "first big buy". Ashveil pays out
about 590 gold on its main thread and about 830 on its side storylines, so a player leaves with two to
four upgrades or most of a Kittiwake. The Weighing's monarch moves prices (`needs: WorldVariant`):
Halga the Unguilded adds a 10% Assay tax to all three shops; Ulka the Unguilded takes 20% off the
Alchemy shop's consumables. Classes whose kit is not stocked here (Runesmith aside) still find a Tier I
main hand for every base class, so no build arrives at Ballast with nothing to buy.

### Thistlewind: Hush

Tier II goods for levels 10-14 (`continents/continent-04-thistlewind.md`).

#### Currency

Elves do not coin. Between themselves they give **glass tears**, drops of storm-glass graded by
clarity (smoke, cloud, clear); unlike Tidemarch's gifts, a glass tear creates no debt. Halflings
trade **shell-strings**. Visitors' gold is changed at the **Accord House** in the Lowtide Quarter.
All of this is flavour: the game keeps one currency, and every shop below prices in gold.

#### Signature items

| ItemID | Type | Slot | Restricted to | Price | While worn |
|---|---|---|---|---|---|
| `Item_StormglassGlaive` | Weapon | MainHand | `Class_Warrior`, `Class_Cleric`, `Class_Veinwarden` | 240 | +5 Attack Power; hits have a 15% chance to arc a small lightning tick (`needs: NewEffect`) |
| `Item_GlassFangs` | Weapon | MainHand | `Class_Rogue`, `Class_Bailiff` | 230 | +5 Attack Power (twin storm-glass daggers) |
| `Item_StormwoodStaff` | Weapon | MainHand | `Class_Sorcerer` | 230 | +5 Attack Power, +10 Max Mana (storm-felled wood, fulgurite head) |
| `Item_CoralMail` | Armor | Body | `Class_Warrior`, `Class_Cleric`, `Class_Veinwarden` | 250 | +5 Defense (lamellar of grown coral plates) |
| `Item_OilclothJerkin` | Armor | Body | — | 220 | +4 Defense (layered halfling oilcloth; the unrestricted Tier II body armour) |
| `Item_WardensMantle` | Armor | Body | `Class_Veinwarden` | (promotion; value 260) | +5 Defense, +20 Max Mana (storm-glass lamellar bound in felt over grey gauze; `Class_Veinwarden`'s starting item) |
| `Item_ReefPearlCharm` | Armor | Accessory | — | 180 | +30 Max Mana |
| `Item_DreamTea` | Consumable | None | — | 18 | Restores 40% of max mana (`Restore`, `Mana=0.4`); for 30 s, Dreamwrack drain is halved (`needs: NewEffect`, advanced part) |
| `Item_RainTea` | Consumable | None | — | 14 | Heals 30% of max health over 10 s (`HealOverTime`, `Health=0.3`, 10 s) |
| `Item_WayfindersCharm` | Armor | Accessory | — | not sold (value 40); `Quest_TW_WayfindersKnotTied`'s reward | +5 Max Stamina. Carried, it lets an own ship of any class fly the Thistle Gales (`needs: ContinentVoyage`) |

#### Materials

None with an ItemID this phase. Storm-glass (fulgurite) and reef pearl are noted as future
crafting materials for the Ferreiro (`classes-and-talents.md`). **Veinglass** is contraband in the
Isles: no shop in Hush sells or buys it.

#### Shops

`Shop_Hush_Glassworks` — Glasswright Neriss (`npc_thistlewind_glasswright`), the Glassworks. Weapons
only; she sells no steel.

| ItemID | Price | Stock |
|---|---|---|
| `Item_StormglassGlaive` | 240 | 2 |
| `Item_GlassFangs` | 230 | 2 |
| `Item_StormwoodStaff` | 230 | 2 |

`Shop_Hush_Lowtide` — Fenna Underleaf (`npc_thistlewind_lowtidetrader`), her market raft. Armour,
charms and goods off the Lantern Gale.

| ItemID | Price | Stock |
|---|---|---|
| `Item_CoralMail` | 250 | 3 |
| `Item_OilclothJerkin` | 220 | -1 |
| `Item_ReefPearlCharm` | 180 | 2 |
| `Item_LeatherArmor` | 30 | -1 |
| `Item_SailorsJacket` | 35 | -1 |
| `Item_HealingPotion` | 10 | -1 |

`Shop_Hush_Teahouse` — Quince Paddlewright (`npc_thistlewind_teamistress`), the Lowtide tea-house.

| ItemID | Price | Stock |
|---|---|---|
| `Item_DreamTea` | 18 | -1 |
| `Item_RainTea` | 14 | -1 |
| `Item_HealingPotion` | 10 | -1 |
| `Item_StaminaTonic` | 8 | -1 |

**Design note on prices.** Tier II sits one step above Ashveil and Tidemarch (+5 against +4) at
220-260 gold, about a third of what the continent's quests pay (main thread about 580 gold, side
storylines about 850). A player who does the Isles' side content can afford a weapon and a body
armour here. Consequences move prices (`needs: WorldVariant`): `Event_TW_MootsRestored` takes 15%
off `Shop_Hush_Lowtide` and `Shop_Hush_Teahouse`; `Event_TW_QuinceReported` adds 20% at
`Shop_Hush_Teahouse`. The Glassworks' small stock counts (2) are Neriss's perfectionism: a blade she
is not happy with goes back in the kiln.

### Tidemarch: Moonhythe

`Continent_Tidemarch` (`continents/continent-06-tidemarch.md`). Tier I, alongside Ashveil.

#### Currency

Tidemarch counts in **tallies** (split, notched sticks: each party keeps half, and a debt is proved by fitting the halves) and in royal notes printed by the Treasury. Valcrest gold is accepted at the Tallyhouse "at a discount for doubt", and a notary enters the exchange. All of this is flavour: the game keeps one currency, and Moonhythe's shops price in gold like every other shop. Every purchase line in a Moonhythe shop can carry the notary's phrase ("entered") in the shop UI.

#### Signature items

| ItemID | Type | Slot | Restricted to | Price | While worn |
|---|---|---|---|---|---|
| `Item_BoardingAxe` | Weapon | MainHand | `Class_Warrior`, `Class_Runesmith`, `Class_Sailor`, `Class_Captain` | 170 | +4 Attack Power, +5 Max Poise |
| `Item_TallyKnives` | Weapon | MainHand | `Class_Rogue`, `Class_Bailiff` | 150 | +4 Attack Power |
| `Item_WheellockPistol` | Weapon | OffHand | `Class_Sailor`, `Class_Captain`, `Class_Bailiff` | 160 | +3 Attack Power; the pistol shot reloads 20% faster (`needs: NewEffect`) |
| `Item_DykeShield` | Weapon | OffHand | `Class_Warrior`, `Class_Runesmith` | 165 | +3 Defense, +15 Max Poise (shield guard) |
| `Item_PewterBuckler` | Weapon | OffHand | `Class_Cleric`, `Class_Veinwarden` | 140 | +2 Defense, +8 Max Poise (buckler guard) |
| `Item_OilskinBrigandine` | Armor | Body | — | 175 | +4 Defense |
| `Item_NotarysCoat` | Armor | Body | `Class_Sorcerer`, `Class_Rogue`, `Class_Bailiff`, `Class_Cleric`, `Class_Veinwarden` | 150 | +3 Defense, +15 Max Mana |
| `Item_NotarysBands` | Armor | Accessory | — | 140 | +20 Max Stamina; also `Quest_TM_ForgeriesProtected`'s reward |
| `Item_PocketLedger` | Armor | Accessory | `Class_Bailiff` | not sold (value 220; the Bailiff's promotion) | +2 Attack Power; writ-marked targets take 10% more damage (`needs: NewEffect`) |
| `Item_ReckoningGin` | Consumable | None | — | 22 | Drink: +20 Max Poise and -2 Defense for 60 s (`Buff`, `MaxPoise=20;Defense=-2`, 60 s) |
| `Item_SaltwortPoultice` | Consumable | None | — | 18 | Apply: heals 30% of max health over 10 s (`HealOverTime`, `Health=0.3`, 10 s); `Quest_TM_SaltwortReturn` gives three |

Notes. `Item_BoardingAxe` is also `Quest_TM_WagerWon`'s reward. `Item_PocketLedger` is to the Bailiff what `Item_CaptainsGreatcoat` is to the Captain: granted by the promotion, never sold. The new consumables are used from the consumable slot (C; V picks the next).

#### Shops

`Shop_Moonhythe_Arms` (Gunwright Odile Marrack, `npc_tidemarch_gunwright`, the West Spoke arcade):

| ItemID | Price | Stock |
|---|---|---|
| `Item_BoardingAxe` | 170 | -1 |
| `Item_TallyKnives` | 150 | -1 |
| `Item_WheellockPistol` | 160 | -1 |
| `Item_DykeShield` | 165 | -1 |
| `Item_PewterBuckler` | 140 | -1 |
| `Item_Cutlass` | 50 | -1 |
| `Item_FlintlockPistol` | 45 | -1 |

`Shop_Moonhythe_Outfitter` (Master Clothier Jory Lisle, `npc_tidemarch_clothier`, the North Spoke):

| ItemID | Price | Stock |
|---|---|---|
| `Item_OilskinBrigandine` | 175 | -1 |
| `Item_NotarysCoat` | 150 | -1 |
| `Item_NotarysBands` | 140 | 3 |
| `Item_SailorsJacket` | 35 | -1 |
| `Item_LeatherArmor` | 30 | -1 |

`Shop_Moonhythe_Apothecary` (Apothecary Wynn Marsh, `npc_tidemarch_apothecary`, Low Town):

| ItemID | Price | Stock |
|---|---|---|
| `Item_HealingPotion` | 10 | -1 |
| `Item_StaminaTonic` | 8 | -1 |
| `Item_SaltwortPoultice` | 18 | -1 |
| `Item_ReckoningGin` | 22 | 6 |

Design note on prices. Moonhythe is a Tier I market (levels 7-11), priced like Ashveil: one Tier I weapon and one Tier I armour cost about 320-350 gold, roughly what Tidemarch's main thread pays (500 gold) after a few consumables, so a player who finishes the main thread can re-equip once and a completionist (about 800-860 more from the side storylines) can also start saving toward a Kittiwake. Every class has at least one upgrade here: Warriors the axe and the dyke shield, Clerics the buckler and the coat, Sorcerers the coat, Rogues and Bailiffs the knives, Sailors and Captains the axe and the pistol, everyone the brigandine. The basic Galeport and Vale goods (cutlass, flintlock, jacket, leather, potions, tonics) stay at their Valcrest prices so Moonhythe is never a worse place to restock. Variants (`needs: WorldVariant`): if Netside floods (`Event_TM_DykeHeld` not set when `Quest_TM_Saltgrave` completes), Wynn Marsh's stall moves to the dyke crest with the same stock.

### The Sunwound: Gildmaw

The last kingdom the player reaches (levels 14-18): Tier III gear. Lore: `continents/continent-07-sunwound.md`.

#### Currency

All gold in the Sunwound is the King's: **lent gold**. Every coin is bitten, stamped with a tooth-mark
at the Tooth Post in the Tithe-Market; the Kept are paid in lent gold and every coin "goes home to the
King in the end". Foreign coin is exchanged at Supplicants' Ledge and becomes "kept". This is flavour
only: shops and quest rewards use the game's one currency. Dragon-sworn players give **the Hoard's due**,
10% of gold earned (`Talent_Drs_FirstDrop`'s cost), and pay "kept prices", 10% less, in Gildmaw's shops
(`needs: WorldVariant`).

#### Signature items

| ItemID | Type | Slot | Restricted to | Price | While worn |
|---|---|---|---|---|---|
| `Item_ScaleforgedBlade` | Weapon | MainHand | `Class_Warrior`, `Class_Runesmith` | 360 | +6 Attack Power |
| `Item_ToothMace` | Weapon | MainHand | `Class_Cleric`, `Class_Veinwarden` | 340 | +6 Attack Power |
| `Item_FangDaggers` | Weapon | MainHand | `Class_Rogue`, `Class_Bailiff` | 330 | +6 Attack Power |
| `Item_EmberStaff` | Weapon | MainHand | `Class_Sorcerer` | 340 | +6 Attack Power |
| `Item_ScaleCutlass` | Weapon | MainHand | `Class_Sailor`, `Class_Captain` | 340 | +6 Attack Power |
| `Item_GiltScaleMail` | Armor | Body | `Class_Warrior`, `Class_Runesmith`, `Class_Cleric`, `Class_Veinwarden` | 360 | +6 Defense |
| `Item_WhiteScaleCloak` | Armor | Body | — | 340 | +5 Defense; resistance to magic damage and reduced fall damage (`needs: NewEffect`) |
| `Item_SunglassLens` | Armor | Accessory | — | 260 | +30 Max Mana; faster mana regeneration in Wound-light (`needs: NewEffect`) |
| `Item_EmberDraught` | Consumable | None | — | 25 | Drink: +3 Attack Power for 30 s (`Buff`, `AttackPower=3`, 30 s) |
| `Item_DilutedDrop` | Consumable | None | — | 30 | Drink: +25 Max Health for 120 s (`Buff`, `MaxHealth=25`, 120 s); illegal, sold under the counter |
| `Item_SloughScale` | Material | None | — | 40 | None: a crafting material (ItemType `Material`, which exists; until a crafting loop exists it sells back at half value) |
| `Item_ToothToken` | QuestItem | None | — | not sold (value 0) | None: lets any own ship sail the Outflow (`world-map.md`); `Quest_SW_ToothToken`'s reward (ItemType `QuestItem`) |

Notes: `Item_WhiteScaleCloak` is the white dragon scale of the dragon-material notes below, made into
the unrestricted Tier III body armour, so classes without a heavy option (Sorcerer, Rogue, Bailiff,
Sailor, Captain) have a Tier III body piece; one is `Quest_SW_HoardLock`'s reward. The promoted classes
(`Class_Runesmith`, `Class_Veinwarden`, `Class_Bailiff`) are proposals from the other kingdoms; class
lists include them so a promotion never loses access to its base class's gear.

#### Materials

The Sunwound is where the dragon-material crafting components noted under "Dragon-material crafting
components" become real: dragons shed here, and the Sloughs forge the shed scale.

| Material | Source | Future use (crafting, not built) |
|---|---|---|
| `Item_SloughScale` | Feral Sloughs, `Quest_SW_Adopted` (x3), sold at the Scaleforge | Light armour plates; the base of scale-forged weapons |
| White dragon scale | Brood sheds (Yrrhane's line); the white scale cloak | Magic resistance, reduced fall damage, a social bonus |
| Black dragon scale, hide, bone and teeth | Other Brood lines (future) | Poison and projectile resistance, temporary health, fire immunity, light exotic weapons |
| Scorch glass | The Glass Drake, the Scorch | Lenses (`Item_SunglassLens`), glass edges |

No one forges Arkhmuth's own scale (Seventh-of-the-Brow: "No one forges the King's").

#### Shops

**`Shop_Gildmaw_Scaleforge`** — Seventh-of-the-Brow, the Slough Warrens:

| ItemID | Price | Stock |
|---|---|---|
| `Item_ScaleforgedBlade` | 360 | -1 |
| `Item_ToothMace` | 340 | -1 |
| `Item_FangDaggers` | 330 | -1 |
| `Item_EmberStaff` | 340 | -1 |
| `Item_ScaleCutlass` | 340 | -1 |
| `Item_SloughScale` | 40 | 10 |

**`Shop_Gildmaw_TitheMarket`** — Tobit Larkspur, the Tithe-Market:

| ItemID | Price | Stock |
|---|---|---|
| `Item_GiltScaleMail` | 360 | 3 |
| `Item_WhiteScaleCloak` | 340 | 2 |
| `Item_HealingPotion` | 10 | -1 |
| `Item_StaminaTonic` | 8 | -1 |

**`Shop_Gildmaw_Apothecary`** — Doctor Sev of the Third Drop, the Strangers' Terrace:

| ItemID | Price | Stock |
|---|---|---|
| `Item_EmberDraught` | 25 | -1 |
| `Item_DilutedDrop` | 30 | 5 |
| `Item_SunglassLens` | 260 | 2 |
| `Item_HealingPotion` | 12 | -1 |

**Design note on prices.** Tier III sits at 320-380 g for weapons and armour (the slice's longsword is
60, Tier I about 160, Tier II about 240). By the time a player reaches the Sunwound they have earned
three kingdoms' gold (roughly 4,000 g on top of the slice for a completionist), so one Tier III weapon and
one armour piece are affordable on arrival, and a full class kit by the end of the continent. Sev
charges 12 for a healing potion: everything on the Strangers' Terrace costs a little more. Under
`Event_SW_UnkeptFreed` the Tithe-Market does not change prices (Tobit is too pious to punish
customers); the Dragon-sworn's kept prices apply to all three shops.

## Future legendary items and quest rewards (not built this phase)

The source lore describes several artifact-tier relics far beyond a starting shop's
scope. They are documented here as **future legendary items or unique quest
rewards** — no `ItemID` rows exist for them this phase, and none should be added
until a quest or systems designer explicitly scopes them in.

### Grimório de Eibon (Grimoire of Eibon)

A 200kg sentient stone spellbook, chained permanently to its bearer's chest until
death, created by the "father of magic" — the first being to convert raw energy
into physical and elemental effects. Mechanically it was a body-shield-grade
defensive item that also granted a large flat bonus to arcane skill and
intelligence. Its real value is a **demiplane** folded inside the book itself, with
distinct wings: an entry hall; a prison capable of holding creatures up to
colossal titans in indestructible glass-and-bronze cells (usable for study, not
just containment); a laboratory with a morgue and a "planetarium" for planar
travel; and a library whose knowledge comes at the risk of the reader's own sanity,
tended by a sentient being called **Index**, who alone can translate its findings
and who holds all surviving knowledge of the grimoire's creator, "Gaz Tamu,"
known as **Eibon**. A seventh wing — seven mysterious, still-undeciphered portals —
was never resolved in the source notes and should stay a mystery if this item is
ever built. This reads as a capstone Sorcerer relic — likely the physical vessel
tied to unlocking the forbidden-magic tree (`UC_ForbiddenTome_Found`) in a future,
non-stub implementation of that condition.

### O Índice (The Index)

A small, unassuming relic book (distinct from the Grimório de Eibon's Index
inhabitant, despite the shared name in the source material — a naming collision
worth resolving deliberately if both are ever built) that imprisons souls inside
a pair of internal demiplanes and can drain a captured creature's essence, will, or
knowledge. Its two "chapters" work as separate demiplane destinations: one holds a
glass-and-bronze prison for creatures the owner has sealed away, the other a
library/workshop where the owner can forge glass "world-spheres" that function as
reusable portal keys to any place they hold a sample of. Its resource economy (a
rare energy called **Vis**, generated only by dissolving imprisoned souls, spent on
portal creation, essence-draining, and knowledge-draining) makes it a
morally-loaded artifact by design — using it to its full potential means
consuming captured beings. A strong candidate for a late-game moral-choice quest
reward tied to the Shadow God succession arc, given its thematic overlap with
imprisonment and stolen divine power.

### Crias da Opressão (Broods of Oppression)

A rare mechanized combat suit forged "in the depths of the black suns" by the
**Legião Negra** faction, granting the wearer the unique **Mergulhador do Abismo**
("Abyss Diver") subclass (see `classes-and-talents.md`, "Future classes"). As an
item it would grant a flat physical-defense and mobility/damage bonus plus a
self-contained energy core powering its abilities, and it scales up by feeding it
"Eternal Pearls" harvested from the plane of negative energy rather than
conventional currency or XP. This is the strongest candidate for a
`Continent_Ashveil`-adjacent (steampunk/forge-city) legendary quest reward once
that continent moves past stub status.

### Dragon-material crafting components

`armadura_aurora.txt` describes a full tier of crafting materials harvested from
dragons and other high-tier beasts — white dragon scale (magic resistance, social-
skill bonus, reduced fall damage), black dragon scale (poison/projectile
resistance, intimidation bonus, innate bleed), black dragon hide (temporary HP,
elemental resistance), black dragon bone/teeth (poison, fire immunity, lightweight
exotic weapons), plus lower-tier components like spider carapace and fangs
(poison resistance, a defensive web proc, venom/paralysis on weapons). None of
this crafting-material system exists in this phase's item economy — no player-
facing crafting loop is built this phase — but it is a natural fit for a future
Ferreiro/Blacksmith crafting class (see `classes-and-talents.md`) once that class
is scoped in, likely gated behind the wider bestiary directions noted in
`bestiary.md` (dragons, large beasts) on later continents.
