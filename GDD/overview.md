# Shadow Gods — Game Overview

## Genre

Third-person action-RPG with challenging, stamina/poise-driven melee combat in the
"Souls-like" tradition (Dark Souls / Elden Ring), set in a dark-fantasy open world.
Built in Unreal Engine 5.

## Premise

Tera is a devoured world — the corpse of a being that once consumed entire realities,
now shielded from its own gravity by an ancient titan-built ward and orbited by the
"moons" that were once separate worlds pulled into its wake. The gods who rule Tera
answer to no supreme authority: their one overseer, Belor, abandoned his post
generations ago, and the pantheon has run wild ever since — warring on mortals,
favoring and abandoning races on a whim, and treating Tera as a plaything.

**King Eric** is the last mortal king — the man who led the last war against the gods
and forced an uneasy peace. He is old now, and few know that peace cost him a hidden
curse. Eric's death is bound to a coming eclipse; when it falls, several gods he
helped imprison will be set loose on the world again.

The player becomes Eric's chosen candidate to succeed the **Shadow God** — the one
seat in the pantheon still empty — so that Tera might have a power willing to stand
against the other gods instead of ruling beside them. Every playable class can walk
this path via the shared `Talent_Shared_ShadowMantle` talent, unlocked only after
`Quest_EricAudience`, where the player learns of Eric's curse firsthand.

After the audience, Eric sends the player across the oceans with four letters, aboard Galeport's
airships (`world-map.md`). Three go to kingdoms that owe him nothing: the dwarves of **Ashveil**,
who forged the chains that hold the imprisoned gods and must decide whether to re-key them to a
new anchor; the elves of the **Thistlewind Isles**, whose queen carries the memories of forty
monarchs and once refused him; and **Tidemarch**, the human kingdom that paid the gods instead of
fighting them and still owes one of them three centuries of arrears. The fourth goes to
**Arkhmuth**, the god-dragon of **the Sunwound**, who was once the gods' own enforcer and wants
the candidate to feed him the imprisoned gods at the eclipse.

## Pillars

1. **Souls-like combat.** Deliberate, punishing melee: poise, stamina, blocking,
   dodging, and telegraphed enemy attacks over fast-twitch combo spam. Positioning
   and patience matter more than gear score.
2. **A dark-fantasy pantheon-war setting.** The cosmology is a load-bearing part of
   the game, not backstory dressing — every race, faction, and forbidden-magic
   talent traces back to the Void → Architects → Salt Gods → chaotic-pantheon
   history documented in `cosmology.md`, and every enemy the player fights is a
   consequence of gods behaving badly.
3. **Data-driven, quest-gated progression.** Talents live in DataTables keyed by the
   canonical IDs in `data-dictionary.md`, and the most powerful ones are locked
   behind `UnlockConditionID`s tied to quests or world events rather than pure
   character level — echoing the tabletop source material's "modo god mallar"
   beast-quest precedent (see `classes-and-talents.md`).

## Scope box — this phase vs. future

| | This phase (built) | Future |
|---|---|---|
| **World** | 1 of 7 continents playable as a vertical slice: `Continent_Valcrest` (Emberfall Vale, near Corvane Keep) | Four kingdoms designed in full, not built: `Continent_Ashveil` (dwarves), `Continent_Thistlewind` (elves), `Continent_Tidemarch` (humans) and `Continent_Sunwound` (Arkhmuth's dragons), reached by airship from Galeport (`world-map.md`). `Continent_Duskmere` and `Continent_Kharsad` remain stubs |
| **Classes** | `Class_Warrior` and `Class_Cleric` fully playable | `Class_Sorcerer` and `Class_Rogue` have full talent data but only one working ability each; Ferreiro/Blacksmith and other advanced classes from the source lore are design-documented only; the four kingdoms propose promotions (Runesmith, Veinwarden, Bailiff), the Dragon-sworn path and new Shadow Path talents (`classes-and-talents.md`) |
| **Races** | 4 playable races: `Race_Human`, `Race_Dwarf`, `Race_Halfling`, `Race_Elf` | Additional races implied by the lore (e.g. Beastkin as a playable race) are not scoped |
| **Bestiary** | 3 vertical-slice enemies: `Enemy_Undead_Wight`, `Enemy_Beastkin_Alpha`, `Enemy_Cultist_Warlock`, plus the Ashgrave Barrow boss `Enemy_Barrow_Warden` | Each designed kingdom has its foes and bosses in `bestiary.md`, Arkhmuth among them; devas, gnolls and the rest remain direction only |
| **Art/audio** | No 3D art, animation, or voice acting is being produced this phase; reference images inform direction notes only | Full asset production |
| **Narrative** | Eric/eclipse throughline is implemented end-to-end for the vertical slice via `npc_eric_herald` and the `Quest_EricAudience` → `Talent_Shared_ShadowMantle` chain | The campaign after the slice is designed: Eric's four letters (`Quest_WM_*`, `world-map.md`), a main thread and ten or more side storylines in each kingdom. Duskmere (the Shadow throne's past) and the eclipse finale come after |

This document set is meant to stay a legible source of truth alongside the UE5
DataTables and admin backend — every ID referenced here matches
`GDD/data-dictionary.md` exactly.
