# Shadow Gods — Classes and Talents

## Design intent: a tiered, quest-gated talent system

The original tabletop game gave every talent its own five-level scaling track that
players bought into with points (`talentos_e_poderes.txt`: `Aceleração`,
`Arma Especial`, `Armadura Especial`, elemental combat Auras, `Asas`, and dozens
more). That works at a table with a game master adjudicating every roll; it does
not translate cleanly to a real-time action-RPG, where the player needs a legible,
finite set of abilities bound to inputs, not a five-tier personal scaling curve on
every single one.

Shadow Gods keeps the *spirit* of that system — talents grouped into tiers 1–5,
mirroring the tabletop's levels 01–05 — but flattens each talent to a single
designed ability with a fixed tier, an optional prerequisite talent, and an
optional `UnlockConditionID`. Talents with no unlock condition become available the
moment their tier and prerequisite are met (via level-up or talent points spent);
talents that are **gated** additionally require completing a specific quest or
world event before they can be slotted at all, regardless of level or points spent.

### Why gate talents behind quests instead of pure level/points

Two pieces of the source lore justify this directly, and both are preserved as
in-fiction precedent:

- **The "modo god mallar" beast-quest precedent** (`habilidades_especiais.txt`).
  In the original game, the strongest beast-form abilities — escalating from a
  minor blood-empowerment to a full "Rei das Bestas" transformation with
  self-inflicted HP drain and frenzy-control checks — were never something a
  player could simply save points for. They were unlocked narratively, by
  surviving and completing a specific beast-hunting arc. `Talent_War_BeastformShift`
  is the direct mechanical descendant of that idea: it requires
  `UC_BeastHunt_Complete` (finishing `Quest_BeastHunt`), and its in-fiction origin
  is fighting `Enemy_Beastkin_Alpha` (see `bestiary.md`). The tabletop's
  per-turn frenzy/control checks become, in the real-time game, a resource meter
  that fills while the beast form is active and punishes overextending instead of
  rewarding turtling.
- **The forbidden-magic tier precedent** (`magias_proibidas.txt`). Spells like
  Vortex, Frenesi, and Inferno were gated in the tabletop rules by character
  level *and* by requiring the mage to have physically found specific
  forbidden-knowledge sources — they were never just "the next box on the tree."
  `Talent_Sor_Vortex` and `Talent_Sor_Frenzy` mirror the level gate directly via
  `UC_ArcaneCircleTier3_Reached` (character level 10), while the tier-5 spells
  `Talent_Sor_Inferno` and `Talent_Sor_MeteorOfAslir` mirror the "found forbidden
  knowledge" gate via `UC_ForbiddenTome_Found`.

The practical effect: a player's talent screen always shows *what* is coming, but
the most dramatic, world-altering powers (a beast transformation, a forbidden
spell, becoming a candidate god) are earned through story beats the player
witnesses, not just XP accounting. This is also why `Talent_Shared_ShadowMantle`
— the throughline talent for the entire game — is itself gated, behind
`UC_EricAudience_Complete`.

### Status of the four classes this phase

| ClassID | Name | Status this phase |
|---|---|---|
| `Class_Warrior` | Warrior/Knight | Fully playable |
| `Class_Cleric` | Cleric | Fully playable |
| `Class_Sorcerer` | Sorcerer | Full data rows + 1 stub ability |
| `Class_Rogue` | Rogue | Full data rows; Twin Fang (basic attack) and Shadow Step implemented |
| `Class_Sailor` | Sailor | Fully playable; promoted to Captain through Galeport's Sailors' Guild |
| `Class_Captain` | Captain | Promotion only (`PromotedFromClassID` = `Class_Sailor`), never picked at creation |

For Sorcerer and Rogue, every talent row below exists in the DataTable with tier,
prerequisite, and gating fully defined — but only the tier-1 talent is wired to a
working in-game ability. The rest exist so the talent tree UI, unlock-condition
plumbing, and narrative hooks (finding the forbidden tome, reaching level 10) can
be built and tested end-to-end even though the abilities themselves are stubs.

---

## `Class_Warrior` — `Tree_Warrior`

A frontline melee class built around poise, blocking, and a late escalation into a
beast-form power that literalizes the class's aggression. Warrior is one of the two
fully playable classes this phase.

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

Design notes: `Talent_War_Acceleration` and `Talent_War_SpecialWeapon` preserve two
of the tabletop's most iconic generic talents (`Aceleração`, `Arma Especial`) as
Warrior-flavored abilities rather than a class-agnostic five-level scale — see
"Future classes" below for the fuller modular version of Special Weapon left
unbuilt this phase. `Talent_War_BeastformShift` is the tree's capstone and the
in-fiction reward for putting down `Enemy_Beastkin_Alpha`.

## `Class_Cleric` — `Tree_Cleric`

A support/hybrid class built around healing auras, radiant melee damage, and two
gated capstones that scale from personal utility (flight) to a full divine summon.
Cleric is the second fully playable class this phase.

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Cle_LayOnHands` | 1 | — | — | Direct heal |
| `Talent_Cle_SmiteEcho` | 1 | — | — | Melee radiant damage |
| `Talent_Cle_AuraOfWater` | 2 | — | — | Continuous regeneration aura |
| `Talent_Cle_Wings` | 3 | LayOnHands | `UC_FaithTrial_Complete` | Temporary flight (source lore: "Asas") |
| `Talent_Cle_DivineIntervention` | 4 | SmiteEcho | — | Area damage shield |
| `Talent_Cle_InvokeDeva` | 5 | DivineIntervention | `UC_EricAudience_Complete` | Summons a temporary divine ally |

Design notes: `Talent_Cle_Wings` gates flight behind `Quest_FaithTrial` — a small
echo of the beast-quest pattern, proving the Cleric's faith before granting a
literal transcendent ability. `Talent_Cle_InvokeDeva` is deliberately gated by the
same `UC_EricAudience_Complete` condition as `Talent_Shared_ShadowMantle`: gaining
Eric's audience and learning of his curse is framed as a matter significant enough
that a Cleric who has crossed that threshold earns the right to call down a divine
ally in answer, mirroring the tabletop's `Invocar deva` forbidden spell
(`magias_proibidas.txt`) — here reframed as a faith-driven ability rather than a
transgressive one.

## `Class_Sorcerer` — `Tree_Sorcerer`

A ranged arcane damage class whose tree is a straight line into the tabletop's
forbidden-magic list. Only the entry-level bolt is implemented this phase; every
other row is data-complete but functionally a stub, letting the tier-3/tier-5
unlock conditions (level 10, finding the forbidden tome) be validated even before
the spells themselves exist.

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Sor_ArcaneBolt` | 1 | — | — | Basic arcane bolt (the only one fully implemented) |
| `Talent_Sor_Vortex` | 3 | ArcaneBolt | `UC_ArcaneCircleTier3_Reached` | Paralyzing vortex (source lore: "Magias proibidas") — data only |
| `Talent_Sor_Frenzy` | 3 | ArcaneBolt | `UC_ArcaneCircleTier3_Reached` | Enrages targets in an area — data only |
| `Talent_Sor_ForgottenArmor` | 4 | Vortex | — | Crystal armor, damage reduction — data only |
| `Talent_Sor_Inferno` | 5 | ForgottenArmor | `UC_ForbiddenTome_Found` | Max-level forbidden spell — data only |
| `Talent_Sor_MeteorOfAslir` | 5 | ForgottenArmor | `UC_ForbiddenTome_Found` | Area impact meteor — data only |

Lore grounding: in the tabletop rules, `Vortex`, `Frenesi`, `Inferno`, `Armadura do
esquecido`, and `Meteoro de Aslir` were all circle-8-through-10 spells — the
highest and most dangerous tier of magic in the game, several explicitly described
as capable of killing the caster's own allies if mishandled. That danger is the
reason this entire branch is treated as forbidden magic in-fiction: it is
gate-kept behind a forbidden tome (`Event_ForbiddenTomeFound`) rather than handed
out through ordinary training, and `Enemy_Cultist_Warlock` (see `bestiary.md`) is
what a practitioner of this same magic looks like when it goes uncontrolled.

## `Class_Rogue` — `Tree_Rogue`

A short tree this phase, built around stealth and single-target burst. Only the
tier-1 dash/stealth ability is wired up.

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Rog_TwinFang` | 1 | — | — | Quick paired dagger strikes - the Rogue's basic attack, so the class can fight from level 1 |
| `Talent_Rog_ShadowStep` | 1 | — | — | Short dash with brief stealth |
| `Talent_Rog_Backstab` | 2 | ShadowStep | — | Melee strikes from behind deal +75% damage |
| `Talent_Rog_PoisonBlade` | 3 | Backstab | — | Melee hits poison (3 dmg/s for 4 s, up to 3 stacks) |

No talent in this tree is gated by an `UnlockConditionID` this phase — Rogue's
progression is meant to read as a purely skill-based combat class, saving quest
gating for the other three trees and the shared `Tree_ShadowPath`.

---

## `Class_Sailor` — `Tree_Sailor`

A deckhand of the sky-harbours: a cutlass for close work, an alchemical pistol for range. The
Sailor sits between the Rogue and the Warrior: 140 health, defense 2 (4 with the cutlass and
sailor's jacket), and a weapon guard (the pistol is no shield). Starting kit: cutlass,
flintlock pistol, sailor's jacket and a healing potion.

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Sai_CutlassSlash` | 1 | — | — | Quick cutlass cut (the basic attack) |
| `Talent_Sai_PistolShot` | 1 | — | — | Aether-primed pistol shot: quick to fire, slow to reload |
| `Talent_Sai_BoardingHook` | 2 | PistolShot | — | Hurl a grapnel and haul in to the foe, breaking poise |
| `Talent_Sai_SeaLegs` | 2 | — | — | Passive: faster on your feet, more stamina and poise |
| `Talent_Sai_PowderFlask` | 3 | BoardingHook | `UC_SailorsTrial_Complete` | A thrown alchemical flask that bursts where it lands |

## `Class_Captain` — `Tree_Captain` (a promotion)

A Sailor becomes a Captain by completing the Sailors' Guild's chain in Galeport: sign on,
learn the docks, pass the Guild's trial, read the winds from the beacon, bring down Captain
Sorrel Vex, and receive the commission (`Quest_Sai_Commission`, `RewardClassID` =
`Class_Captain`). The promotion keeps everything the Sailor earned and adds on top of it
(`GE_Promotion_Captain`: +25 health, +10 stamina, +15 poise, +2 attack, +1 defense). It
grants the Captain's starting talents and the greatcoat, keeps the Sailor's tree, and opens
the Captain's own tree. The figure is redressed as a Captain on the spot. A Captain's first command
(`Quest_Cap_FirstCommand`) is a ship: the Wren's Lantern, a Tern-class cutter. Captains pay a
quarter less for ships, and only they may buy the Skua frigate and the Albatross galleon
(`items-and-economy.md`, "Ships").

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Cap_Broadside` | 3 | — | (granted on promotion) | A point-blank volley into everything ahead |
| `Talent_Cap_CaptainsPresence` | 4 | Broadside | — | Passive: more health and defense (also `Quest_Cap_FirstCommand`'s reward) |
| `Talent_Cap_CommodoresFortune` | 5 | CaptainsPresence | `UC_GaleportDefended` | Passive: more attack and stamina, for the captain who saved Galeport |

---

## `Tree_ShadowPath` — the shared talent

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Shared_ShadowMantle` | Special | — | `UC_EricAudience_Complete` | Marks the player as a candidate to succeed the Shadow God; grants a light passive resistance to darkness damage. Available to any class — the mechanical hook for the main golden path. |

`Talent_Shared_ShadowMantle` sits outside every class tree because it is not a
class ability — it is the game's central narrative flag made mechanical. Any
class can unlock it once `Quest_EricAudience` is complete, i.e. once the player has
met King Eric and learned of his curse (see `cosmology.md`, "The Present Day").
Its passive effect is intentionally modest (light darkness-damage resistance) —
this is a *candidacy*, not the throne itself, and future content is expected to
build additional Shadow Path talents on top of this one as the succession
storyline develops beyond the vertical slice.

---

## Future classes and advanced concepts (not built this phase)

The source tabletop material describes several more classes and character options
than this phase implements. These are documented here for continuity, with no
DataTable rows this phase — they should not be built until explicitly scoped.

### Ferreiro (Blacksmith/Artificer)

`ferreiro.txt` describes a full crafting class ("Ferreiro Arcano") built around a
forge-upgrade economy rather than combat talents:

- A **forge XP** currency (XPF) earned by crafting or disassembling items, spent on
  forge upgrades (a complete smithy, an alchemical lab, a research lab) that reduce
  the cost of infusions and enchantments.
- A **crafting assistant** system — the smith can name a helper (a person, an
  enchanted tool, even a golem) that works alongside them at full skill, speeding
  up production but able to be lost or destroyed.
- **Masterwork crafting**: a quality roll on every item created, with a chance of
  producing a masterwork item carrying a unique bonus effect chosen from a fixed
  list (e.g. bonus critical multiplier, bleed-on-crit, an extra low-level spell
  socket).
- Reputation-driven **commissions**: a contact who occasionally offers paid forge
  work, scaling from mundane repairs to legendary, unique-item commissions.

For Shadow Gods, this would become a full player-facing crafting/profession class
sitting alongside combat classes rather than replacing one — likely paired with the
`Continent_Ashveil` dwarven forge-cities (see `continents/continent-03-ashveil.md`).

### The fuller Special Weapon / Special Armor system

`talentos_e_poderes.txt` describes `Arma Especial` and `Armadura Especial` as
modular systems: a base item that scales through five power levels, onto which the
owner can attach purchasable traits (`Elemental`, `Vorpal`, `Retornável` /
returning, `Sagrada`/`Profana` bonus damage vs. dark or light creatures, `Múltiplas`
fused weapons, etc.). `Talent_War_SpecialWeapon` implements only the base scaling
this phase; the modular trait system is a natural post-launch expansion of that
single talent, and could extend to Cleric/Sorcerer/Rogue signature gear as well.

### Mergulhador do Abismo and the Legião Negra

`crias_da_opressao.txt` describes a sci-fi/steampunk mechanized combat suit,
**Crias da Opressão**, built by a faction called the **Legião Negra** to survive the
"black suns" and harvest positive energy from the plane of negative energy. Wearing
it grants a unique subclass, **Mergulhador do Abismo** ("Abyss Diver"), with its own
resource (the suit's energy core) and abilities themed around planar diving, zero-
gravity aerial combat, and absorbing "Eternal Pearls" of positive energy. This reads
as a strong seed for a late-game or steampunk-continent advanced class rather than
a starting one; the suit itself is documented as a future legendary item in
`items-and-economy.md`. No subclass system exists in this phase's design to host
Mergulhador do Abismo mechanically.
