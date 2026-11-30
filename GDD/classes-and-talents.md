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
storyline develops beyond the vertical slice. The four kingdoms propose the first
of them (below, "The four kingdoms: promotions and shared paths").

---

## The four kingdoms: promotions and shared paths (proposals)

Designed, not built. Each kingdom beyond Valcrest (`world-map.md`) offers what Galeport's
Sailors' Guild offers the Sailor: a promotion earned through a chain of quests, with a capstone
gated by that kingdom's main thread. The Sunwound offers a shared tree instead, to any class, and
every kingdom's main thread grants one new Shadow Path talent.

| Promotion | From | Kingdom | Trainer | Chain | Capstone gated by |
|---|---|---|---|---|---|
| `Class_Runesmith` (`Tree_Runesmith`) | `Class_Warrior` | Ashveil | Runemistress Gessa Runecut | `Quest_Run_Apprentice` → `Quest_Run_Masterpiece` | `UC_AV_FettersRekeyable` |
| `Class_Veinwarden` (`Tree_Veinwarden`) | `Class_Cleric` | Thistlewind | Warden-Captain Vessa | `Quest_Vwd_Oath` → `Quest_Vwd_Sworn` | `UC_TW_NinthVoiceHeard` |
| `Class_Bailiff` (`Tree_Bailiff`) | `Class_Rogue` | Tidemarch | Chief Bailiff Mortimer Hask | `Quest_Bai_Writ` → `Quest_Bai_Sworn` | `UC_TM_ClauseRead` |
| `Tree_Dragonsworn` (shared, not a class) | any class | The Sunwound | Lady Imra of the Twelfth Drop | `Quest_SW_Sworn`, `Quest_Drs_FirstDrop` → `Quest_Drs_ThirdDrop` | `UC_SW_BargainSworn`, `UC_Drs_ThirdDrop` |

The Sorcerer has no kingdom promotion here: its forbidden-magic arc points to Kharsad
(`continents/continent-05-kharsad.md`), and the Sailor already has the Captain.

Rules shared by the three promotions, all following the Captain's precedent:
- **`RewardClassID`** on the chain's last quest promotes when the player's class is the
  promotion's `PromotedFromClassID`. The promoted class keeps its base tree and opens its own; a
  `GE_Promotion_<Class>` adds its stats; the figure is redressed on the spot.
- **The base kit must accept the promoted class**, as `Item_Cutlass` accepts the Captain:
  `Class_Runesmith` on `Item_Longsword`, `Item_KiteShield`, `Item_ChainmailArmor`;
  `Class_Veinwarden` on `Item_ClericMace`, `Item_Buckler`, `Item_HolySymbol`,
  `Item_ChainmailArmor`; `Class_Bailiff` on `Item_RogueDaggers`, `Item_ClothArmor`.
- **Each capstone is gated by its kingdom's main thread**, so the strongest gift is earned through
  the story, as `Talent_War_BeastformShift` is.

### The Shadow Path grows

`Tree_ShadowPath` gains one talent per kingdom, each the `RewardTalentID` of that kingdom's last
main quest. Like `Talent_Shared_ShadowMantle`, they are modest: a candidacy gathering allies, not
a throne.

| TalentID | Tier | Prerequisite | Gated by | Effect | Granted by |
|---|---|---|---|---|---|
| `Talent_Shared_FetterKey` | Special | `Talent_Shared_ShadowMantle` | `UC_AV_FettersRekeyable` | Umbral Fetter: a chain of shadow roots the target for 1.5 s (bosses are slowed instead); 20 s cooldown | `Quest_AV_Weighing` |
| `Talent_Shared_UmbralSight` | Special | `Talent_Shared_ShadowMantle` | `UC_TW_NinthVoiceHeard` | Passive: enemy attack telegraphs show 0.2 s earlier, as a dark shimmer | `Quest_TW_NinthVoice` |
| `Talent_Shared_ArbitersDue` | Special | `Talent_Shared_ShadowMantle` | `UC_TM_ClauseRead` | Passive: a perfect block returns 30% of the blocked hit's damage to the attacker (`needs: NewEffect`) | `Quest_TM_TheClause` |
| `Talent_Shared_Unbowed` | Special | — | `UC_SW_BargainRefused` | Passive: +15 Max Poise; roars and fear staggers don't affect you | `Quest_SW_KingsBite` (refusal only) |

### The Runesmith (proposal)

**Who.** A Warrior who learns to cut runes into metal with veinglass, so that the metal keeps a
promise: a hit that adds weight, a ground that holds firm. The dwarven runesmith path of Ashveil's
Runecut guild, open to any race that can lift the hammer; few non-dwarves have tried. A promotion,
never a starting class: `Class_Runesmith`, `PromotedFromClassID` `Class_Warrior`.

**Trainer.** Runemistress Gessa Runecut (`npc_ashveil_runemistress`), in the Pattern Vault at the
bottom of Ballast's shaft (`continents/continent-03-ashveil.md`).

**The chain** (`Class_Warrior` only; opens after `Quest_AV_Weighed`):

| QuestID | Objective | Notes |
|---|---|---|
| `Quest_Run_Apprentice` | Talk to `npc_ashveil_runemistress` (`POI_BallastPatternVault`) | Gessa looks at your hands and takes you on |
| `Quest_Run_Veinglass` | Reach `POI_AshveilDeepVein` | Cut your own veinglass: a rune holds only to glass its smith cut |
| `Quest_Run_FirstRune` | Kill the 2 Bellows golems of `Encounter_AV_RuneTrial` (`POI_BallastProvingYard`) | Test the first rune on something that will not stop |
| `Quest_Run_Masterpiece` | Talk to `npc_ashveil_runemistress` | `RewardClassID` `Class_Runesmith`; 1 talent point |

**The class row** (`DT_Classes.csv`, proposal): `StartingAttributesEffect`
`GE_Promotion_Runesmith`; `StartingTalentIDs` (`Talent_Run_RuneOfWeight`); `AvailableTalentTreeIDs`
(`Tree_Warrior`, `Tree_Runesmith`); `StartingItemIDs` (`Item_RunedWarhammer`, the masterpiece hammer);
`PromotedFromClassID` `Class_Warrior`.

**The promotion effect** (`GE_Promotion_Runesmith`): +20 Max Health, +20 Max Poise, +2 Attack Power,
+2 Defense. It keeps everything the Warrior earned, like the Captain's. Against the Captain's
(+25 health, +10 stamina, +15 poise, +2 attack, +1 defense) it trades stamina for poise and armour:
the Runesmith stands and takes it.

`Tree_Runesmith`:

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Run_RuneOfWeight` | 3 | — | (granted on promotion) | Each melee hit cuts a rune into the target (up to 3, for 6 s); the third detonates for heavy poise damage and a short stagger |
| `Talent_Run_BulwarkRune` | 4 | RuneOfWeight | — | Strike a rune into the ground (4 m radius, 8 s): you and allies inside gain +2 Defense and +20 Max Poise |
| `Talent_Run_Quench` | 5 | BulwarkRune | `UC_AV_FettersRekeyable` | Quench the weapon in your own blood: lose 10% of max health, then for 12 s +4 Attack Power and runes detonate on the second hit instead of the third |

Design notes: Rune of Weight is the Warrior's Heavy Slash taken to its conclusion, a poise-breaker
that rewards finishing a three-hit sequence rather than mashing. Bulwark Rune is the dwarven
"immovable object" made into a place. Quench is gated by Ashveil's main thread because it is the
Fetters' secret in miniature: a promise kept in blood. None of the three talents needs an
`UnlockConditionID` beyond Quench's.

**The Shadow Path talent Ashveil grants** (any class; `Tree_ShadowPath`):

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Shared_FetterKey` | Special | `Talent_Shared_ShadowMantle` | `UC_AV_FettersRekeyable` | Umbral Fetter: a chain of shadow lashes the target and roots it for 1.5 s (bosses are slowed by half for 3 s instead); 20 s cooldown |

It is `Quest_AV_Weighing`'s `RewardTalentID`: the guild has agreed to re-key the Fetters to the
candidate, and the candidate begins to feel the chains as their own. `UC_AV_FettersRekeyable` is a
`QuestComplete` condition on `Quest_AV_Weighing` (the quest also sets `Event_AV_FettersRekeyable`).

### The Veinwarden (proposal)

**Who.** A Cleric who sets down a god's favour and takes up the vein's: the elven warden path of
the Thistlewind Isles (`continents/continent-04-thistlewind.md`). The Veinwardens part the Wheel
four times a day from the Gate-spire and hold the Eyegate. Promotion only:
`Class_Veinwarden` (`PromotedFromClassID` = `Class_Cleric`), never picked at creation.

**Trainer.** Warden-Captain Vessa (`npc_thistlewind_wardencaptain`) at the Wardens' Ring.

**The chain** (all `RestrictedToClassIDs` = `Class_Cleric`, opening after `Quest_TW_ListeningSeat`):

| QuestID | Objective | Notes |
|---|---|---|
| `Quest_Vwd_Oath` | Talk to `npc_thistlewind_wardencaptain` | "Has your god ever held a storm still?" |
| `Quest_Vwd_Wheel` | Reach `POI_HushGateSpire` | Stand on the spire's crown through a parting |
| `Quest_Vwd_Veinreef` | Reach `POI_HushVeinreef` | Lay the holy symbol on the reef; the god goes quiet and the vein answers |
| `Quest_Vwd_HoldTheGate` | Kill `Encounter_TW_GateHold` (4) | Two storm skates and two Dreamwalkers through a mistimed parting |
| `Quest_Vwd_Sworn` | Talk to `npc_thistlewind_wardencaptain` | `RewardClassID` `Class_Veinwarden`, 1 TP (2 with `Event_TW_ChorusReleased`, `needs: WorldVariant`) |

**The promotion.** `GE_Promotion_Veinwarden`: +20 health, +30 mana, +10 poise, +1 attack, +1
defense. Like the Captain, the Veinwarden keeps everything the Cleric earned: `Tree_Cleric` stays,
`Tree_Veinwarden` opens, and `Talent_Vwd_StillTheStorm` is granted. Starting item:
`Item_WardensMantle` (the figure is redressed on the spot).

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Vwd_StillTheStorm` | 3 | — | (granted on promotion) | A 6 m aura: enemies inside attack 20% slower (`needs: NewEffect`) |
| `Talent_Vwd_DreamShore` | 4 | StillTheStorm | — | Allies inside the aura who would fall are held at 1 health for 2 s, once a minute each |
| `Talent_Vwd_CallTheWheel` | 5 | DreamShore | `UC_TW_NinthVoiceHeard` | Channel 1.5 s: six lightning strikes fall round the warden over 3 s (8 m), each staggering |

**The Shadow Path talent from the Isles.**

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Shared_UmbralSight` | Special | `Talent_Shared_ShadowMantle` | `UC_TW_NinthVoiceHeard` | Passive: enemy attack telegraphs show 0.2 s earlier, as a dark shimmer. Granted by `Quest_TW_NinthVoice`; any class |

**Design notes.**
- The Veinwarden is the support Cleric pushed further: Still the Storm slows the fight around the
  warden (a Souls-like support's best gift is time), Dream-Shore is the safety net, and Call the
  Wheel is the one burst of damage, gated by hearing the Ninth Voice so the isles' story is what
  unlocks the warden's strongest gift.
- In fiction the god's gifts are kept but no longer asked for, which is why the Cleric tree stays.
  The chain's third step (laying the holy symbol on the reef) is the turn.
- `UC_TW_NinthVoiceHeard` (`WorldEventComplete`, `Event_TW_NinthVoiceHeard`) gates both
  `Talent_Vwd_CallTheWheel` and `Talent_Shared_UmbralSight`.

### The Bailiff (proposal)

**Who.** A Rogue promoted by Tidemarch's Bailiffs' Court: an officer of the Ledger who serves writs and collects debts, from anyone the writ names. The Bailiff keeps the Rogue's quickness and adds a mark-and-detonate rhythm: serve a writ on a target, let the damage you deal it be "recorded", then collect. It gives the Rogue (whose tree has no gated talent) a quest-gated capstone tied to Tidemarch's main thread.

**Trainer.** Chief Bailiff Mortimer Hask (`npc_tidemarch_chiefbailiff`), the Bailiffs' Court in the Tallyhouse's south annex (`POI_MoonhytheBailiffsCourt`).

| QuestID | Objective | Notes |
|---|---|---|
| `Quest_Bai_Writ` | Talk to `npc_tidemarch_chiefbailiff` | `Class_Rogue` only; requires `Quest_TM_EnteredInTheLedger` |
| `Quest_Bai_Serve` | Reach `POI_TidemarchDebtrunnerMill` | Find the debtrunners' drowned pump-mill on the Polders |
| `Quest_Bai_Collect` | Kill the 4 debtrunners of `Encounter_TM_Debtrunners` | `Enemy_Debtrunner` |
| `Quest_Bai_Sworn` | Talk to `npc_tidemarch_chiefbailiff` | `RewardClassID` = `Class_Bailiff`; 1 talent point |

`Tree_Bailiff`:

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Bai_ServeWrit` | 3 | — | (granted on promotion) | Mark one target with a writ for 12 s; damage you deal it while marked is recorded (one writ at a time) |
| `Talent_Bai_Collect` | 4 | ServeWrit | — | Detonate the writ: the target takes 40% of the recorded damage again at once and is staggered |
| `Talent_Bai_Lien` | 5 | Collect | `UC_TM_ClauseRead` | Seize: strip the writ-marked target's poise to zero and take one of its active buffs for 10 s |

**The promotion** (`GE_Promotion_Bailiff`): +15 health, +20 stamina, +10 poise, +2 attack, +1 defense, on top of everything the Rogue earned. `Class_Bailiff`: `PromotedFromClassID` = `Class_Rogue`, `StartingTalentIDs` = (`Talent_Bai_ServeWrit`), `AvailableTalentTreeIDs` = (`Tree_Rogue`, `Tree_Bailiff`), `StartingItemIDs` = (`Item_PocketLedger`). The figure is redressed on the spot: an ink-black coat with white bands, the pocket-ledger chained at the belt, a pewter-capped tipstaff at the hip.

**Shadow Path talent from Tidemarch.** `Talent_Shared_ArbitersDue` (`Tree_ShadowPath`, tier Special, any class), gated by `UC_TM_ClauseRead` and granted by `Quest_TM_TheClause`: a perfect block returns 30% of the blocked hit's damage to the attacker (`needs: NewEffect`). Lore: the Tithe Compact makes the filled Shadow seat the arbiter of every debt beneath it; the candidate begins to collect what is owed to them.

**Design notes.**
- Like the Captain, the Bailiff needs the Rogue's restricted items to accept it: add `Class_Bailiff` to `Item_RogueDaggers` and `Item_ClothArmor` (and the new `Item_TallyKnives`, `Item_NotarysCoat`, `Item_WheellockPistol` already list it), or a promoted Rogue would lose their kit.
- `Talent_Bai_ServeWrit` is the first Rogue ability that rewards patience over burst, which suits the Souls-like pillar: mark, fight carefully, then cash in.
- The chain's targets are debtors who ran. The Torn Page calls them heroes; the Bailiff's first writ makes the player feel the Ledger's weight from the other side.

### The Dragon-sworn and the Unbowed (proposal)

The Sunwound's answer is a choice, not a class promotion: any class may swear to Arkhmuth or refuse
him at the Crown of Teeth (`continents/continent-07-sunwound.md`, `needs: Choice`). Swearing opens a
shared talent tree, `Tree_Dragonsworn`, alongside the player's class trees, like `Tree_ShadowPath`.
Refusing earns one shared talent, `Talent_Shared_Unbowed`, after the King's Bite.

- **Who:** any class, after `Quest_SW_Audience`.
- **Trainer:** Lady Imra of the Twelfth Drop (`npc_sunwound_dropmistress`) at the Font of Drops; the
  third drop comes from the King himself.
- **What it means:** the Dragon-sworn are Kindled. At the eclipse they are bound to open the Fetters
  into Arkhmuth's jaws (future content).

| QuestID | Objective | Notes |
|---|---|---|
| `Quest_SW_Sworn` | Swear to Arkhmuth at the Crown of Teeth | `needs: Choice` (excludes `Quest_SW_Refusal`); sets `Event_SW_BargainSworn` → `UC_SW_BargainSworn` |
| `Quest_Drs_FirstDrop` | Take the first drop from Lady Imra | Grants `Talent_Drs_FirstDrop` |
| `Quest_Drs_SecondDrop` | Collect the Due from a Kindled house that withheld its tribute (`Encounter_SW_WithheldTribute`) | Grants `Talent_Drs_EmberBreath` |
| `Quest_Drs_ThirdDrop` | Take the third drop from the King's own blood | Sets `Event_Drs_ThirdDrop` → `UC_Drs_ThirdDrop` |
| `Quest_SW_Refusal` | Refuse formally before the Steward | `needs: Choice` (excludes `Quest_SW_Sworn`) |
| `Quest_SW_KingsBite` | Draw Arkhmuth's blood until he yields (`needs: Yield`) | Grants `Talent_Shared_Unbowed`; sets `Event_SW_BargainRefused` → `UC_SW_BargainRefused` |

| TalentID | Tier | Prerequisite | Gated by | Effect |
|---|---|---|---|---|
| `Talent_Drs_FirstDrop` | 3 | — | `UC_SW_BargainSworn` | Passive: +20 Max Health and resistance to fire (`needs: NewEffect`). Cost: the Hoard's due, 10% of gold earned goes to the Hoard (`needs: NewEffect`) |
| `Talent_Drs_EmberBreath` | 4 | FirstDrop | `UC_SW_BargainSworn` | A short cone of ember breath (4 m), heavy poise damage; a long cooldown |
| `Talent_Drs_ScaledHide` | 4 | FirstDrop | `UC_SW_BargainSworn` | Passive: 15% less damage taken while above half health |
| `Talent_Drs_JawOfTheKing` | 5 | EmberBreath | `UC_Drs_ThirdDrop` | A biting lunge that heals for a share of the damage dealt |
| `Talent_Shared_Unbowed` | Special | — | `UC_SW_BargainRefused` | Passive: +15 Max Poise; roars and fear staggers don't affect you |

**The cost of the Keeping.** The Dragon-sworn are kept: 10% of every gold reward goes to the Hoard
(they see it go: "the Hoard's due" on the reward line), and in exchange Gildmaw's shops charge them kept
prices (10% less). Under `Event_SW_BargainSworn`, Kept NPCs greet them as one of their own, the
Unkept do not trust them, and at the eclipse they owe the Fetters (future content). Mechanically it is a
trade of income for power; narratively it is the player becoming treasure.

**Design notes.**
- `Tree_Dragonsworn` is a second shared tree, not a class: a Cleric or a Captain can be Dragon-sworn.
  It sits beside `Tree_ShadowPath`; the two do not conflict (the Shadow candidate may be sworn to the
  dragon; that is the point of the bargain).
- `Talent_Drs_FirstDrop` and `Talent_Drs_EmberBreath` are granted by their quests; `ScaledHide` and
  `JawOfTheKing` are bought with talent points. `JawOfTheKing` is bought after `Quest_Drs_ThirdDrop`
  rather than granted by it, so `Event_Drs_ThirdDrop` is set before its condition is tested.
- `Talent_Shared_Unbowed` is deliberately modest and defensive, like `Talent_Shared_ShadowMantle`: the
  refusal's reward is integrity, not power. A refusing player keeps all their gold.
- Ember breath reuses the Kindled guard's ability (`Enemy_KindledGuard`), so one implementation serves
  both.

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
