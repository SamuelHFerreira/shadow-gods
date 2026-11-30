# `Continent_Valcrest` — Valcrest Reach

**Status: Playable (vertical slice).** Valcrest Reach is the last free human kingdom
on Tera (Tidemarch's crown is held in fee from a god; see `../world-map.md`), ruled by King
Eric from **Corvane Keep**. This phase's playable content is a
single rural borderland region south of the capital, **Emberfall Vale** — small
enough to fully hand-place, large enough to carry the vertical slice's three
enemies, a dungeon, a vendor hub, and the game's opening narrative hook.

## Regional identity

Emberfall Vale takes its name from the way its farmland turns rust-red and ember-
orange in autumn — a deliberately warm, lived-in contrast to the "last war"
scars underneath it. It is a working border region: tenant farms, a single walled
market town, and a scatter of old battlefield remains from the Last War Against the
Gods (`cosmology.md`), which was fought across ground not far from here. Corvane
Keep itself is visible on the northern horizon as a distant skyline landmark —
narratively close, but not part of the explorable vertical slice this phase.

The eclipse that will end King Eric's life and his curse (`cosmology.md`, "The
Present Day") is meant to be a constant, quiet presence in this region: a
visibly waning/building celestial event in the sky, framing every conversation
NPCs have about the king without anyone saying so outright yet.

## Points of interest

| Location | Type | Notes |
|---|---|---|
| **Millhaven** | Vendor hub / town | Walled market town at the Vale's center; home to `Shop_Vale_General` and `npc_eric_herald` |
| **The Sunken Field** | Enemy encounter area | Open battlefield scarred by the Last War; `Enemy_Undead_Wight` incursions |
| **Thornhollow Wood** | Enemy encounter area | Dense woodland bordering the Vale; territory of `Enemy_Beastkin_Alpha` and the `Quest_BeastHunt` questline |
| **Duskwatch Tower** | Enemy encounter area | A half-collapsed old signal tower repurposed as a ritual site; `Enemy_Cultist_Warlock` reads the coming eclipse here |
| **Ashgrave Barrow** | Dungeon | Burial mounds beneath the Sunken Field; the vertical slice's one full dungeon |
| **Galeport** | Sky-harbour city | On the Greyspire's summit in the Vale's north-west; reached by the ferry from the mooring mast outside Millhaven's north gate; the Sailors' Guild, a mayor and twelve side storylines |

### Millhaven

The Vale's only real settlement: a walled market town grown up around an old
citadel raised on a crag — a gothic keep inside a curtain wall, dark stone and
slate needle spires, its gate shut and its portcullis down, the king's crimson
banners hanging from its walls. A town wall with a gatehouse on each road rings
streets of jettied half-timbered houses, shops and a chapel; the guildhall and
the tavern face the citadel across the square, where a grand stair climbs to its
sealed gate. The mill stands on a hill outside the walls among the tenant farms,
and the square doubles as `Shop_Vale_General`'s storefront (see
`items-and-economy.md` for its stock). The citadel is a landmark, not a
garrison: nobody in town remembers it opened, and Valcrest Reach's real
military strength is still concentrated at Corvane Keep, so the Vale survives
day to day on the goodwill of a king who is running out of time.
`npc_eric_herald` is posted in the square at the foot of the citadel's stair, and
is the game's primary early-game story gateway.

### The Sunken Field

An open battlefield, still faintly sunken and scorched from the Last War Against
the Gods, now overgrown with the same rust-colored autumn growth that gives the
Vale its name. `Enemy_Undead_Wight`s surface here in incursions rather than as a
constant population — restless dead stirred by the eclipse drawing closer,
implying (without yet stating outright) that whatever seals kept them down are
tied to the same failing magic protecting the kingdom from the gods Eric
imprisoned.

### Thornhollow Wood

A dense forest at the Vale's edge, home to a Beastkin population living openly
apart from human settlement. `Enemy_Beastkin_Alpha` rules the wood's deepest
territory; hunting it down is the `Quest_BeastHunt` questline, and defeating it is
what unlocks `Talent_War_BeastformShift` (see `classes-and-talents.md` and
`bestiary.md`). This is the vertical slice's clearest example of the game's quest-
gated talent design in action.

### Duskwatch Tower

A ruined watchtower on high ground overlooking the Vale, originally built to
signal Corvane Keep of incoming threats. It has been quietly repurposed by a
forbidden-magic cult that reads the coming eclipse as opportunity rather than
warning. `Enemy_Cultist_Warlock` operates from here — the Vale's clearest early
window into what the Sorcerer's own gated forbidden-magic talents
(`Tree_Sorcerer`, tier 3+) look like in unfriendly hands.

### Ashgrave Barrow

The vertical slice's one dungeon: a burial complex beneath the Sunken Field,
predating even the Last War, repurposed as a mass grave for soldiers on both
sides once the fighting ended there. It is the Vale's most concentrated
`Enemy_Undead_Wight` density and its climax encounter, and doubles as an
environmental-storytelling space — fragments of Antiga Alexandria heraldry
(`cosmology.md`; the emblem worn by soldiers who fought under Eric's banner) are
scattered through the barrow's deeper chambers, seeding the player's curiosity
about Eric's war before they ever reach him directly.

### Galeport and the Greyspire

The Greyspire is a grey limestone mountain whose sheer cliffs rise 95 m above the Vale's
north-west corner, crowned by a crag. On its flat summit stands Galeport, a sky-harbour where
airships held aloft by alchemical aether moor at four piers cantilevered over the drop. It is
the Vale's one link with the rest of the kingdom's trade, and it is under siege. Captain Sorrel
Vex and the sky-pirates of the Black Gannet raid its piers, fed aether by smugglers inside the
city. The crown has sent no warships. The city is pale stone and whitewash under verdigris
copper roofs, lit by teal aether lamps. Its square holds the Wind Monument; the Wind Hall,
Sailors' Guild, Gilded Gull, Customs House, chandlery and an observatory face it. Beyond the
ring street lie the Aether Works, the shipyard, the warehouses, the lighthouse and the Wind
Shrine under the crag. Plan and build: `Game/Docs/galeport.md`.

**People.**
- Ferry: Ferrymaster Hob (Vale) and Ferrymistress Wren (Galeport).
- Mayor Ottilie Vane, Harbormaster Brannoc Thale, Commodore Isra Calloway (Sailors' Guild),
  Master Alchemist Fen Aurel.
- Shipwright Dorrit Kael, Shipbroker Oswin Larke (`Shop_Galeport_Shipyard`: she builds the
  ships, he sells them), Chandler Lisbet Mott (`Shop_Galeport_Chandlery`), the lamplighter
  Old Pell, the cartographer Siv Arden, the innkeeper Marla Gant, Tollwarden Asher Crane.
- The Guild's masts in the Vale, for ships of one's own: Dockhand Tamsin Rook by Duskwatch,
  Dockhand Ezra Fell by Ashgrave Barrow.

**Side storylines** (all optional, opening after `Quest_GaleportPassage` and the mayor's
welcome):
1. Boarders on the East Pier.
2. The Dark Beacon (relighting the lens sets `Event_GaleportBeaconLit`).
3. Spoiled Aether (the vat yard's wraiths).
4. Greyspire Moss (the crag ledge).
5. Ironwood for the Keel (to Millhaven's trader and back).
6. Letters to the Vale (to the Herald).
7. The Smugglers' Den.
8. The Cartographer's Survey (both overlooks).
9. The Gilded Gull's Champion (a duel with Iron Mags).
10. Raiders on the West Pier.
11. The Pirate Lord (Captain Vex on the South Pier; `Event_GaleportDefended`).
12. Prayer to the Four Winds.

**The Sailor's road.** A Sailor signs on with the Guild and, through its chain, becomes a
Captain (see `classes-and-talents.md`). A Captain's first command waits at the shipyard: the
Wren's Lantern, a Tern-class cutter.

**Ships of one's own.** Anyone with the gold can buy a ship from the shipbroker; the Skua frigate
and the Albatross galleon go to Captains only, and Captains pay less. A ship sails between the
moorings its owner has found: the Grand Pier, Hob's mast below Millhaven, and the Guild's masts by
Duskwatch and Ashgrave Barrow. Plan: `Game/Docs/galeport.md`, "Ships of one's own".

## `npc_eric_herald` and the Eric/curse/eclipse plot

`npc_eric_herald` is Eric's Herald — an authored NPC (via the LLM-driven Control
Plane, `npcs.origin='authored'`) stationed in Millhaven. The Herald is the
player's entry point into the main plot: they reference Eric's curse and the
approaching eclipse in conversation without ever laying out the full picture at
once, by design — the Herald knows more than they say, consistent with a royal
messenger who has been instructed to gauge a stranger's character before
vouching for them. Mechanically and narratively, satisfying the Herald's
unstated expectations (explored through dialogue, and later through actions like
clearing the Sunken Field or Thornhollow Wood) is what leads toward
`Quest_EricAudience` — the quest that, on completion, unlocks both
`Talent_Shared_ShadowMantle` (any class) and `Talent_Cle_InvokeDeva` (Cleric).

The Herald also serves a second, non-narrative purpose noted in the data
dictionary: validating the end-to-end LLM-driven NPC pipeline. As the only
`authored`-origin NPC in the vertical slice, every other system that depends on
LLM-driven dialogue should be smoke-tested against this character first.
