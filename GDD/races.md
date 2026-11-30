# Shadow Gods — Playable Races

Four playable races ship in this phase. Each pairs a mechanical trait (from
`data-dictionary.md`) with a cultural role rooted in the cosmology's chaotic,
patron-driven pantheon (see `cosmology.md`). Mechanical values below are design
intent for the UE5 character system, not final tuning numbers.

| RaceID | Name | Mechanical trait |
|---|---|---|
| `Race_Human` | Human | Balanced, no racial bonus/penalty |
| `Race_Dwarf` | Dwarf | +Poise / -Move speed, sturdier capsule |
| `Race_Halfling` | Halfling | +Move speed / -Max health, smaller capsule |
| `Race_Elf` | Elf | +Max mana / -Poise |

## `Race_Human`

**The patronless people.** Per the cosmology, humans emerged alongside the being
Elie during the Golden Age and multiplied fast — too fast for any single god to
claim them before the pantheon fractured. When Belor abandoned his post and the
gods turned abusive, humans were the one people with no divine patron to answer for
them. They were denied land and lasting cities, blamed for others' disasters, and
by the Fall of Belor had been reduced by roughly three-quarters. They survived
anyway, and under King Eric they became the backbone of the only army ever to march
on the pantheon itself.

That history is why humans carry **no racial bonus or penalty** in the mechanical
sense: they never had a god's gift to lean on, and everything they have, they built
themselves. It also makes them the narrative default for the Shadow God succession
plot — a patronless race producing the pantheon's newest claimant is the story's
central irony, and the reason Eric's herald (`npc_eric_herald`) recruits so widely
regardless of the player's chosen race. King Eric himself is human, and Corvane
Keep, the capital of `Continent_Valcrest`, is a human city in the oldest sense: built
without a god's help, and still standing without one.

Not every human survived the hunting years Eric's way. Around year 640 a band of refugees
bought their safety instead: they struck a compact with the death-aspected god Hesketh, the
Tallyman, and paid him a yearly tithe, sometimes in lives, for five hundred years. Their
descendants are **Tidemarch** (`continents/continent-06-tidemarch.md`), a kingdom built on land
reclaimed from the sea, whose people say they "have never owned an acre; we rent", and whom
other humans call "the Tithers". Further east, the descendants of refugees from the massacres
after Belor's fall live as **the Kept** of the god-dragon Arkhmuth
(`continents/continent-07-sunwound.md`): safe, prosperous and owned. That is the sense in which
Valcrest is the last *free* human kingdom: Tidemarch's crown is, by its own law, held in fee
from a god, and the Kept have no crown at all.

## `Race_Dwarf`

Dwarves trace their lineage to the races that clawed through the "Long Reckoning"
and the 1,270-year return of the Counter-Force by simply refusing to break. Their
culture prizes endurance, craft, and grudges kept for centuries — a people who
measure themselves in what they can withstand rather than what they can outrun.
Where they settled patron-gods more interested in industry than war, dwarven
strongholds became the multiverse's forge-cities. On `Continent_Ashveil` that patron was
Ordrumm, the Foreman, who worked his dwarves as slaves; they forged his chains for King Eric,
drove his Nail down their own volcano, and have elected their kings ever since
(`continents/continent-03-ashveil.md`).

**Mechanical trait: +Poise / -Move speed, sturdier capsule.** Dwarves stand their
ground in melee exchanges — they eat hits that would stagger another race and keep
swinging — at the cost of raw mobility. Their larger, denser collision capsule
reinforces the "immovable object" read in combat.

## `Race_Halfling`

Halflings are a race that learned early that surviving a hostile, god-ridden Tera
meant being hard to catch rather than hard to hit. Where larger races met the
chaotic pantheon's abuses with armies, halfling communities met them with
evasion, and it shaped everything from their architecture (small, hidden, easy to
abandon) to their combat style. Several halfling enclaves later settled the jungle
archipelago of `Continent_Thistlewind` alongside elves. The elves rule the isles now, and
the halflings keep their canoe-roads, a seat on the crown council and the right to be loud by
the Thistle Accord (`continents/continent-04-thistlewind.md`).

**Mechanical trait: +Move speed / -Max health, smaller capsule.** Halflings dodge,
reposition, and disengage faster than any other race, but cannot afford to trade
blows — a glass-cannon-adjacent playstyle that rewards the Souls-like combat
pillar's emphasis on positioning over tanking.

## `Race_Elf`

Elves descend from the races that stayed closest to the old veins of mana left
behind by the Architects' deaths, and their culture reveres that connection: elven
society treats the study of magic as inseparable from history and religion, since
in the cosmology mana itself is a residue of divine-adjacent power. This deep
affinity made elves natural rivals and occasional allies of the Salt Gods' magical
descendants, and it is why so many of Tera's forbidden-magic traditions
(`magias_proibidas` lore, see `classes-and-talents.md`'s Sorcerer tree) trace back to
elven or elf-taught practitioners. The elven kingdom of the Thistlewind Isles reveres the vein
beneath it as the blood of Mozaira, the first dreamer, and calls the mining of veinglass
"bleeding the dead twice".

**Mechanical trait: +Max mana / -Poise.** Elves can sustain a much larger spell
rotation than other races, but their combat stance is fragile — they are not built
to stand and trade blows, reinforcing the risk/reward of playing a caster in a
Souls-like combat loop.
