# Shadow Gods — Bestiary

Three enemy archetypes and one boss ship in the vertical slice, all placed on `Continent_Valcrest`. Each
is written to carry lore weight rather than exist as a generic damage sponge — see
`continents/continent-01-valcrest.md` for where each one is encountered.

| EnemyID | Archetype | Continent | Lore note |
|---|---|---|---|
| `Enemy_Undead_Wight` | Undead, slow, high poise | Valcrest (incursion) | Remnants of the last war against the gods |
| `Enemy_Beastkin_Alpha` | Elite with phase transition (~50% HP) | Valcrest | In-fiction origin of the player's `Talent_War_BeastformShift` |
| `Enemy_Cultist_Warlock` | Ranged caster | Valcrest | Practitioner of forbidden magic (source: "Magias proibidas") |
| `Enemy_Barrow_Warden` | Boss (armoured Wight) | Valcrest (Ashgrave Barrow) | The barrow's dead captain - the vertical slice's climax encounter |

## `Enemy_Undead_Wight`

**Archetype:** Undead, slow-moving, high poise. Built to punish button-mashing —
its attacks are heavily telegraphed but hit hard and stagger easily-poise-broken
players, rewarding patient, Souls-like spacing over aggression.

**Lore:** The Last War Against the Gods (see `cosmology.md`, "The Present Day")
left thousands of dead scattered across what is now Valcrest Reach — soldiers of
Eric's original army, cultists of the gods he fought, and casualties on both sides.
Most were never given proper rites; centuries of divine chaos and the world's
general hostility (per the "world turns hostile" period in the cosmology's
timeline) have let a number of them rise as Wights. They are not intelligent, only
persistent — remnants that shamble toward the memory of the last battle they lost.
Their presence on Valcrest as an "incursion" (rather than a permanent population)
implies they surge in response to something disturbing the old battlefields — a
narrative thread continent-01 leaves open for the eclipse plot to eventually pull
on.

## `Enemy_Beastkin_Alpha`

**Archetype:** Elite enemy with a phase transition at roughly 50% HP — the fight's
second phase should visibly escalate (new moveset, feral animation shift, faster
tempo) rather than just hit harder, since the same beast-transformation logic is
what the player later inherits.

**Lore:** Beastkin trace back to the same divine favoritism that shaped every other
race under the chaotic pantheon (`cosmology.md`, section 8) — a lineage granted a
patron god's bestial blessing that, left unchecked across generations, produces
alphas capable of a partial, involuntary transformation under stress. This is the
direct in-fiction seed for `Talent_War_BeastformShift`: defeating this specific
alpha and completing `Quest_BeastHunt` (`UC_BeastHunt_Complete`) is how a Warrior
earns their own beast form, adapting the tabletop's escalating "modo god mallar"
ability chain (`habilidades_especiais.txt`) into a single unlockable talent. The
Alpha's phase transition is meant to visually preview what the player is about to
gain.

## `Enemy_Cultist_Warlock`

**Archetype:** Ranged caster — positioned to force the player to close distance or
break line of sight, contrasting with the melee-heavy Wight and Beastkin Alpha.

**Lore:** A practitioner of the forbidden-magic tradition documented in
`magias_proibidas.txt` and formalized as `Tree_Sorcerer`'s tier-3/tier-5 talents
(Vortex, Frenzy, Inferno, Meteor of Aslir). Cultist Warlocks are drawn to Valcrest
Reach specifically because of the eclipse: forbidden-magic circles read the
same astronomical signs the Antiga Alexandria's successors used to predict Eric's
death, and see the coming alignment as an opportunity rather than a threat.
Fighting one is meant to double as the player's first real exposure to what
unchecked arcane power looks like, ahead of the Sorcerer's own gated tier-3/5
spells.

## `Enemy_Barrow_Warden`

**Archetype:** Boss. A larger, armoured Wight with a wide, slow cleave that can catch several
targets and a faster lunging thrust that punishes standing at mid range. It guards the burial
hall at the bottom of Ashgrave Barrow and is the objective of `Quest_AshgraveBarrow`.

**Lore:** The soldiers buried in Ashgrave Barrow were given no rites after the Last War; their
captain still stands watch over them, armour stamped with Antiga Alexandria's sigil - the emblem of
King Eric's own banner. Finding him is the player's first hard evidence that the king's war, and
whatever it cost him, was fought and buried here (`continents/continent-01-valcrest.md`).

## Galeport's foes

The Greyspire's enemies (`AShadowGodsEnemy_Galeport`). They differ only in data: stats,
moveset and look.

| EnemyID | Name | Archetype | Where |
|---|---|---|---|
| `Enemy_SkyPirate` | Black Gannet boarder | Cutlass, middling everything | East, West and South piers; the Guild's escaped prisoners |
| `Enemy_PirateGunner` | Black Gannet gunner | Keeps its distance, shoots after a visible aim, shoves when crowded | East and West piers |
| `Enemy_Smuggler` | Warehouse smuggler | Quick, fragile knife | The west warehouses; the shipyard's prisoners |
| `Enemy_AetherWraith` | Aether wraith | A spoiled batch of lift-gas risen: an aether lance at range, a chilling touch close in | The Aether Works' vat yard |
| `Enemy_Duelist` | Iron Mags | The Gilded Gull's champion: ripostes and lunges; waits in the tavern yard (short aggro range) | Tavern yard |
| `Enemy_PirateLord` | Captain Sorrel Vex | Boss: sweeping cutlass, cutlass cuts and a blunderbuss | South Pier, by her flagship |

## Future bestiary directions (not committed this phase)

The reference art under `.sources/images/` (particularly `Inimigos/`, `Undead/`,
`Cenarios/`, and `Eventos/`) leans into a much wider dark-fantasy/steampunk
bestiary than the vertical slice needs: dragons (multiple color/material variants,
per `armadura_aurora.txt`'s dragon-scale/bone crafting materials), devas and other
angelic beings (echoing `Talent_Cle_InvokeDeva`), gnoll war-bands, sea monsters and
aquatic horrors, elemental and construct enemies, and larger "colossus/giant"-class
threats. None of this is scoped or specified further — it is noted purely as
direction for whoever plans the bestiary for `Continent_Duskmere` (undead-heavy,
per its stub summary), `Continent_Ashveil` (steampunk/dwarven, likely constructs
and elementals), `Continent_Thistlewind` (jungle/druidic, likely beasts and
naturalistic threats), and `Continent_Kharsad` (desert Beastkin tribes and
forbidden-magic cultists, a natural expansion of `Enemy_Cultist_Warlock`'s
tradition) once those continents move past stub status.
