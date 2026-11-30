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
