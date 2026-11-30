# `Continent_Thistlewind` — Thistlewind Isles

**Status: Designed (not built).** Not part of the vertical slice. This document is the design for
building the continent: the elven kingdom of the Isles, its capital **Hush** in the calm eye of a
storm that never ends, fifteen people of the capital, a six-quest main thread tied to King Eric
and the eclipse, eleven side storylines and the Veinwarden promotion. Travel to and from it is in
`GDD/world-map.md`; its foes are in `GDD/bestiary.md`, its goods in `GDD/items-and-economy.md`,
its promotion in `GDD/classes-and-talents.md` and its IDs in `GDD/data-dictionary.md`.

**Mapping decision.** Thistlewind is the game's **elven kingdom**. The elves now rule; the
halflings remain a respected minority with rights written into law. The stub described "a loose
druidic confederacy rather than a single government", and that confederacy still exists: the
sixty island **Moots** still keep local law, custom and the druidic worldview. What is new is the
crown above them. The **Listener** (the one who carries the **Chorus**, the memories of every past
monarch) was for two thousand years a spiritual office. After Eric's war, when envoys, notaries and
vein-miners all came asking the isles to take sides and sixty Moots could not answer with one
voice, the Great Moot crowned the 39th Listener sovereign: "the Crowning of the Listener". The
crown is only two reigns old, and the Moots resent it. That resentment is one of the three sides
of this continent's faction choice.

## At a glance

| | |
|---|---|
| **Kingdom** | The Listener's Crown of the Thistlewind Isles (elven), over sixty island Moots |
| **Ruler** | Queen Oselle, Fortieth Voice of the Chorus (`npc_thistlewind_queen`) |
| **Capital** | Hush, in the lagoon of the caldera at the centre of the Eye |
| **Peoples** | Elves (rulers, the Veinwardens, the Night Choir); halflings (the Lowtide Quarter, the outer isles' canoe-roads, the Wayfinders); a few exiles and traders |
| **Faith** | The elves revere **the Bled** (the dead Architects), above all **Mozaira, the Sleeper**, whose blood is the vein under the isles; the halflings honour island spirits, **the Keepers** |
| **Currency** | Glass tears (storm-glass drops graded by clarity) between elves, shell-strings among halflings; gold changed at the Accord House (flavour only: the game has one currency) |
| **Arrival** | The **Thistle Gales** sky-lane from Galeport (the Guild's storm-rated Cormorant *the Lantern Gale*), through **the Eyegate**, to **Stormward Quay** (`POI_HushStormwardQuay`, keeper Quaymistress Juniper Bailer) |
| **Unlocked by** | `Quest_WM_LongLanes` (passage); own ships: Kittiwake and larger, or any ship carrying `Item_WayfindersCharm` |
| **Recommended levels** | 10-14 (proposal; `needs: LevelCap20`) |

## Geography and regions

Thistlewind lies south-west of Valcrest across the warm, bioluminescent **Lantern Sea**: about
sixty jungle islands scattered over 400 km, joined by canoe-roads, rope bridges and reef flats
that dry at low water. Storms roll through constantly; the worst of them, **the Wheel**, never
leaves.

**The Wheel** is a permanent cyclone about 40 km across that has circled the central islands for
as long as the isles remember. The elves say the vein under the lagoon holds it in place; the
Veinwardens keep it there. Inside it lies **the Eye**, about 12 km across: calm air, an open
circle of sky like the view up a well, and the old caldera whose flooded heart holds Hush. Outside
the wall, ships wait on **the Waiting Water** for a parting. Beneath it, a chain of sea-caves and
reef ledges, **the Underwheel**, lets canoes (and players on foot at low water) pass under the
storm to the outer isles.

| Region | Type | Notes |
|---|---|---|
| **The Eye and Hush** | Capital, hub | The caldera lagoon, the Veinreef, the Choir-Spire, the three coral rings, the Terraces, the Lowtide Quarter |
| **The Sleepers' Shoal** | Story area, dungeon entrance | The lagoon's eastern shallows inside the Eye, where sleepwalkers walk into the sea; the infirmary; **the Drowned Choir** |
| **The Glass Sands** | Fetch and hunt area | Dune islets on the Eye's southern rim, under the storm wall's face; lightning-rods planted in rows "grow" fulgurite storm-glass; storm skates nest here |
| **Tern Isle: Lowbough and the Thornwood** | Halfling town, wilds | Outside the Wheel through the Underwheel. Lowbough hangs in the low boughs of mangrove-banyans over a creek; the Thornwood beyond is giant thistles and thorn-palms; the vein-thieves dig in its reef-cliff |
| **The Underwheel** | Passage | Sea-caves under the storm wall; the sea-marks of the Wayfinder's Knot |
| **Squall Point** | Off-map (this plan) | The northernmost Moot's island, home of Moot-speaker Corran |

The playable map compresses the Eye's 12 km to about 3 km and puts Tern Isle's near shore one
Underwheel passage (about 600 m of cave) from the caldera's eastern foot.

**The Wheel is faltering.** As the eclipse nears, partings come early or late (the Eyegate's
six-hour rhythm slips by up to two hours), and lightning now strikes *inside* the Eye. In play
this is a hazard everywhere outside Hush's rings: a strike is telegraphed by a pale glow on the
ground for 1.5 s, then hits a 3 m circle. Hush's glass lantern-spires act as lightning rods, so
the city itself is safe; the Glass Sands and the Shoal are not.

## The capital: Hush

### Arrival

The Lantern Gale climbs into the Thistle Gales over Galeport and rides them south-west for most
of a day. The Wheel is visible from a hundred kilometres away: a white wall from the sea to the
top of the sky, lit inside by lightning that never stops. The ship drops to the Waiting Water at
the wall's foot and holds there, sometimes for hours, while the crew watch the **Gate-spire's**
prism on the caldera rim beyond the storm. When it flashes, the lightning on the wall's face
stops for a breath, and a seam opens: the Eyegate, about 800 m wide, a corridor of dim grey air
with walls of rain and lightning on both sides. The ship threads 5 km of it with its envelope
roaring.

Then the noise stops. The ship comes out into the Eye: still air, warm sun straight overhead
through a perfect circle of blue, the storm wall all round on the horizon flickering soundlessly.
Below lies a flooded caldera ringed by green slopes. In its lagoon, three rings of bone-white and
rose coral carry the city; a long glass bridge runs from the innermost ring to a reef in the
middle that **glows silver-blue under the water**, and on the reef stands a spire of smoky glass
and coral, catching the light. Across the water comes the only loud thing in the Eye: drums,
laughter and a brass bell from the halfling stilt-quarter on the north-east shore.

The ship moors at **Stormward Quay** on the outer ring. Elves on the quay speak in murmurs; a
young halfling wayfinder, Kib Outrigger, vaults the rail before the ropes are tied and talks at
full volume. On the first arrival only, the voyage fade is replaced by a 20-second fly-through of
the Eyegate (`needs: ContinentVoyage`).

By sea, ships anchor on the Waiting Water and halfling canoes carry passengers through the
Underwheel.

### Plan and street structure

Hush is laid out in the caldera's lagoon as rings round the Veinreef, which is sacred water: no
building stands between the reef and the first ring, and only one bridge crosses it.

- **The Veinreef**: a reef platform 70 m across at the centre, over the vein. The Choir-Spire
  rises from it.
- **The sacred lagoon**: open water from the reef's edge to a radius of 330 m, silver-lit from
  below at night. Only **the Hushway** crosses it: a glass bridge 300 m long and 8 m wide, its
  deck 6 m above the water on coral piers every 30 m.
- **Three coral rings**: causeways grown along the reef's old rings, each a 10 m deck 1.5 m above
  high water with buildings on both sides (a built band about 25 m wide).
  - The **Inner Ring** (radius 330 m) holds the court, the Echo Wells and the Hushway's landing.
  - The **Middle Ring** (400 m) holds the Glassworks and the merchants.
  - The **Outer Ring** (470 m) holds Stormward Quay, on its western arc facing the Eyegate.
  - Arched coral bridges join the rings at the four quarters, and canoes ply the channels between
    them.
- **The Terraces**: five lobed terraces climbing the caldera's inner slope from 500 to 650 m, each
  8-12 m high, joined by 3 m stairs. Elven homes, hanging gardens, glass lanterns.
- **The Lowtide Quarter**: about 200 x 120 m of stilt-houses, boardwalks and market rafts in the
  mangroves of the north-east shore, between the Outer Ring and the slope.
- **The Gate-spire and the Wardens' Ring**: on the caldera rim, due west, 55 m above the lagoon,
  facing the Eyegate.
- **The Sleepers' Shoal**: the eastern shallows beyond the rings; the infirmary stands on stilts
  at its edge.

```text
                        caldera rim / Terraces (+0..+60 m)
                .-''''''''''''''''''''''''''''''''''''''-.
             .-'   Outer Ring r470 . . . . . . . . . . .  '-.   Lowtide Quarter
           .'   .-'' Middle Ring r400 (Glassworks S) ''-.    '.  (NE mangroves)
          /   .'   .-''' Inner Ring r330 (court) '''-.   '.    \
 Gate-   |   |   .'      sacred lagoon (no building)  '.   |    |   Sleepers'
 spire --|   |  |      [ Veinreef 70 m + Choir-Spire ] |   |    |-- Shoal and
 (rim,W) |   |  |  Echo   <=== Hushway 300 x 8 m ===   |   |    |   infirmary (E)
   |      \   '. '.  Well (shrine)                  .'  .'    /
   v       '.   '-.  '-...........................-' .-'    .'
 Eyegate     '-.  '-.......Stormward Quay (W arc)...-'  .-'
 (W, ~5 km)     '-..................................-''
```

### Districts and landmarks

| Landmark | Size (approx.) | Notes |
|---|---|---|
| **Stormward Quay** | 160 m long, 14 m wide, on the Outer Ring's western arc | Four mooring pillars of coral 22 m tall with glass caps and iron-free mooring rings of white bronze; canoe slips below; Juniper Bailer's sail-loft (a stilted canvas shed 18 x 10 m) |
| **The Gate-spire** | 45 m tall, 8 m base, on the rim 55 m above the lagoon | A branching fulgurite crown with twelve copper-tipped rods 3-6 m long; the **prism** at its top flashes the parting signal |
| **The Wardens' Ring** | Ring barracks 60 m across at the spire's foot | Veinwarden quarters and practice floor; Warden-Captain Vessa |
| **The Hushway** | 300 m x 8 m, deck 6 m above the water | Smoky storm-glass deck on glass ribs; rails 1.1 m; twisted lantern-spires every 15 m. Ithane the Silent duels here |
| **The Veinreef** | Reef platform 70 m across | The vein surfaces as a reef glowing silver-blue (`#d6e4ff`); walking on it is a privilege of the court and the Night Choir |
| **The Choir-Spire** | 70 m tall, 30 m across at the base | Fused storm-glass and coral. The **Seat Hall** at reef level (a glass-floored dome 24 m across, 14 m high) holds the Listening Seat; the **Prism Gallery** at 62 m sends the city's light-signals; the **lower halls**, below the waterline, are the Night Choir's dormitory |
| **The Echo Wells** | Coral rings 2.5 m across (1.2 m inner), rims 0.9 m high; twelve along the rings | Elves whisper memories into them for the reef to keep. The well at the Hushway's landing is the shrine (`npc_thistlewind_shrine`, `POI_HushEchoWell`) |
| **The Glassworks** | Long hall 40 x 14 m on the Middle Ring's southern arc | Kilns heated by vents of vein-warmth through the reef, glass channels, cooling racks; Glasswright Neriss's shop |
| **The Terraces** | Five terraces, 8-12 m each, 500-650 m from the centre | Coral pod-houses 5-7 m across; Prince Tamsael's lantern garden on the third terrace |
| **The Lowtide Quarter** | 200 x 120 m | Stilt-houses, market rafts, the tea-house, the **Accord House** (the halfling council's stilt-hall, 20 x 12 m), Grandmother Birdie's porch |
| **The Sleepers' Shoal infirmary** | Stilt-hall 30 x 12 m at the Shoal's edge | Rows of hammocks; Dream-healer Ysvar |

### Where the ruler sits

Queen Oselle sits on **the Listening Seat**, a chair grown from the reef itself in the middle of
the Seat Hall. The hall's floor is glass, and under it the vein glows; the Seat stands exactly
over the brightest seam. Petitioners stand on a ring of coral two steps lower, 6 m from her, and
speak low. Chancellor Aumery's antechamber opens off the hall's eastern side; a stair behind the
Seat goes down to the Night Choir's halls. The Queen does not leave the Seat during audiences and
rarely leaves it at all: she says the Chorus is quieter there.

## Other places worth visiting

### The Sleepers' Shoal and the Drowned Choir

The Shoal is a mile of turquoise shallows east of the rings where the lagoon floor runs closest to
the vein. Since the Wheel began to falter, sleepers from the Night Choir and the Terraces have
been rising at night, eyes shut, and walking down the beaches into the sea. They do not drown:
they walk under the water, still asleep, until someone pulls them out still counting under their
breath. Dream-healer Ysvar keeps the worst of them in hammocks at the infirmary.

Offshore, at the Shoal's deepest point, lies **the Drowned Choir**: a choir-hall from the 20th
Voice's reign, which slumped into the lagoon in a quake three hundred years ago. Its dome stands
4-10 m under the water; at low water its upper galleries are walkable, knee-deep, and the nave can
be crossed along the tops of the choir-stalls. In the apse stands the old Listening Seat, drowned
and dark. The vein runs directly beneath, so the hall's **dream-side** is close: sleeping on the
drowned Seat crosses over (`npc_thistlewind_drownedseat`, a fixture that reuses the ferry's move,
to `POI_ThistlewindDreamside` and back). The dream-side is the same hall turned over: the floor
is the dome's ribbed bowl, 50 m across, and above, where the floor should be, the lagoon's surface
glows silver like a sky with the sleepers of the Night Choir floating in it like stars. Something
is crowded into that space that does not belong to the Sleeper.

### Lowbough and the Thornwood (Tern Isle)

Outside the Wheel, through the Underwheel, Tern Isle is the halflings' island. **Lowbough** is
built the halfling way (small, hidden, easy to abandon): thirty houses hung in the low boughs of
mangrove-banyans 2-4 m over a tidal creek, joined by rope walks, with nothing on the ground a
raider could burn. Its **spirit grove**, a clearing of six carved spirit-posts with rain-bowls, is
where the Keepers are asked for good weather (`POI_ThistlewindSpiritPosts`).

Beyond it, **the Thornwood** is jungle at the wrong scale: thistles 8-12 m tall with heads like
purple lanterns, thorn-palms whose trunks bristle with 30 cm spines, creeks the colour of tea.
The giant thistles' down is spun into the elves' gauze. The **Thorn-Mother** dens in a thistle
hollow here. On the island's western reef-cliff, **vein-thieves** have cut a dig into the rock
where the vein runs near the surface, and they are holding Lowbough's young men to dig it.

### The Glass Sands

A string of dune islets along the Eye's southern rim, directly under the storm wall's face, where
lightning strikes more often than anywhere else on Tera. The Glassworks plants copper and white-
bronze rods in rows like crops (**the glass gardens**); after a strike, the fulgurite tubes it
made are dug out of the sand like roots and carried to the kilns. Storm skates nest in the lee of
the dunes and hunt the diggers. Since the Wheel began to falter, strikes come in from the wrong
side, and the harvest has been ruined twice.

## Politics and factions

**The Listener's crown.** Queen Oselle is the Fortieth Voice of the Chorus and the second
Listener to be crowned sovereign. Her council: Chancellor Aumery (the court), Warden-Captain Vessa
(the Veinwardens, who hold the Wheel), Wayfinder-General Tolly Keelmouse (the halflings' seat by
the Accord), Precentor Myrr (the Night Choir) and, as heir, Prince Tamsael. The Moots send
Moot-speaker Corran.

**The succession.** The Chorus is drowning its carrier. Oselle has told the council she must pass
it before the eclipse, and the council has split three ways:

| Side | Leader | Wants | Backed by |
|---|---|---|---|
| **The Chorus Whole** | Prince Tamsael | The Choir-Pearl passes to him with all forty Voices, as it always has | The court, the old Terraces families, Chancellor Aumery (who would lead a regency) |
| **The Chorus Released** | Warden-Captain Vessa | Let the Voices go into the reef at the passing; the next monarch rules with one voice | The young Veinwardens, many of the Night Choir's families who have lost sleepers |
| **The Moots Restored** | Moot-speaker Corran | The crown returns to a spiritual office after Oselle; the sixty Moots govern; the Accord is rewritten with two halfling seats | The outer isles, most of Lowtide (Tolly will not say so in council) |

The council deadlocked the night before the player arrives. By the Moots' oldest custom, **the
Stranger's Stone**, a deadlock of the Great Moot is broken by the first outsider to come through
the Eyegate after it is declared: they cast a black stone for one side. That outsider is the
player.

**The Thistle Accord.** The treaty between elves and halflings, recorded in knots on a cord the
Wayfinder-General carries. Its three knots: the sea-roads belong to the Wayfinders; the halflings
hold a seat on the crown council; and halflings are exempt from the hush. Elves once tried to
untie the third knot. Halflings still mention it.

**The Night Choir.** The order that sleeps for the Sleeper, under Precentor Myrr. Respected,
quietly powerful, and in trouble: its singers are the ones walking into the sea.

**The vein-thieves.** Mixed-race smugglers (elven exiles, halfling outcasts, a few unguilded
dwarves) who dig veinglass out of the isles' rock. To the elves that is "bleeding the dead twice".
Their buyer signs "N.I., Ballast": Nesso Ivaine, the elven alchemist exiled to Ashveil
(`continent-03-ashveil.md`).

**Outsiders.** Galeport's Sailors' Guild flies the Lantern Gale and is welcome. Tidemarch's
notaries are not: elves will not sign contracts ("a memory is not a debt"). Ashveil is distrusted
for its veinglass mining.

## Faith and the pantheon

**The elves revere the Bled**, the dead Architects whose blood became the veins of mana
(`cosmology.md`, "The Age of Resolution"), and above all **Mozaira, the Sleeper**: the first
dreamer, who "let his existence bleed away into a permanent weeping sleep". A vein of that blood
reaches Tera under the isles (new canon, proposal), which is why the Plane of Dreams touches the
world at the Veinreef. The cosmology says the Dream sickens when it goes too long unvisited; the
elves' answer is **the Night Choir**: each night fifty sleepers lie on mats on the glass floors of
the Choir-Spire's lower halls, over the vein, and dream on purpose, while the precentor keeps time
with a glass rod. Their worship is attendance, not prayer.

**The halflings honour the Keepers**, the spirits of each island, wind and creek. Before a
voyage they "pour for the Keepers", filling the bowl of a spirit-post with rainwater. They honour
Mozaira too, as "Old Dreamer", and say thunder is his snoring.

**The pantheon.** The elves treat the gods with cool disdain: "late-comers who drink from veins
they did not bleed". There is no native clergy of any god in the isles, and visiting Clerics are
tolerated rather than welcomed. To the Chorus, Eric's war was "a quarrel among drinkers", which is
the attitude that made the 38th Voice refuse him. The Shadow throne the elves call **the Unsat**.
The 14th Voice remembers, from the years after the thrones were carved, a white dragon chained at
their foot (Arkhmuth, `continent-07-sunwound.md`); what the Ninth Voice saw at Year 0 itself is
missing.

## Culture

**Elves.** Dress: layered gauze spun from giant-thistle down, in storm-greys and pearl, pinned at
the collar with coral; glass-bead veils against the reef's glare; reef-sandals of woven fibre.
Veinwardens wear storm-glass lamellar bound in felt so it makes no sound. Food: reef-fruit eaten
raw, lagoon fish cured in salt and lime, thistle-heart (the giant thistle's pale core) roasted,
rain-tea. Customs: **the hush** (speak low inside the Eye: the reef remembers what is said above
it); no bells, only light-signals from prisms; **whispering into the Echo Wells** (a memory you
cannot carry, given to the reef); **glass tears** as gifts, which unlike Tidemarch's gifts create
no debt; no living tree is ever cut (storm-felled timber only, "given by the Wheel"). Speech:
slow, low, never interrupting; long subordinate clauses; water and listening metaphors; a speaker
carrying memory slips into "we".

**Halflings.** Dress: bright oilcloth in coral-red, lagoon green and sky blue; shell beads; woven
rain-hats; forearms tattooed with every route the wearer has made (a wayfinder earns each line).
Food: fish fried in leaf parcels, thistle-heart stew, palm toddy, a fierce pepper relish called
storm sauce. Customs: **the right to be loud**; "pour for the Keepers"; every guest is fed before
anything is discussed. Speech: fast, loud, nautical, teasing; everyone is "cousin"; oaths are
about weather ("rot my rain-hat").

## Ties to the main plot

- **Eric and the 38th Voice.** During the Last War Against the Gods, Eric came to the Eye in
  person to ask the Chorus for ships and singers. The 38th Voice refused him: "the isles do not
  take sides". Queen Oselle carries that refusal as her own memory and is ashamed of it. Eric's
  letter (`Quest_TW_ListeningSeat`) asks again.
- **The eclipse.** The Wheel falters as it nears: partings slip, lightning strikes inside the Eye.
  The Veinwardens' answer to Eric is to hold the Eyegate at the hour.
- **The Dreams of the Chained** (shared canon, proposal). The gods Eric imprisoned dream in the
  Umbra, and their dreams seep into Mozaira's Plane of Dreams. As the seals thin, nightmares leak
  out at the Veinreef: the sleepwalkers count under their breath (the Tallyman's tally,
  `continent-06-tidemarch.md`), hammer-blows echo in the Night Choir's dreams (the Foreman,
  `continent-03-ashveil.md`), and something like a shroud dims the dream-side. The Chorus refuses
  to say the names of the other Chained.
- **The Ninth Voice.** The Chorus has a hole: the Ninth Voice, who reigned at Year 0 when the
  thrones were carved, cut her own memories of that year out of it. The excised memory, a pearl,
  lies inside the Nightmare of the Chained on the dream-side. When Oselle hears it
  (`Quest_TW_NinthVoice`) it shows a figure walking into the fens of Duskmere carrying a crown
  that casts no shadow and no light, and gives the Ninth's own words: "Keep the seat empty until a
  mortal asks for it." It does not say who the figure was. This is the isles' gift to the
  succession: the Shadow seat was kept for a mortal on purpose, and the trail goes to Duskmere.
- **The answer.** `Quest_TW_NinthVoice` grants `Talent_Shared_UmbralSight` and sets
  `Event_TW_NinthVoiceHeard`, one of the three answers `Quest_WM_FourthLetter` needs.

## Art direction

Hush must read as nothing else in the game: not Galeport's sunlit limestone, not Millhaven's slate
and crimson. It is **grown, not built**, bright at the centre and dark all round, and silent.

### Palette

| Role | Hex | Use |
|---|---|---|
| Primary | `#d8c8b8` | Grown coral, bone tone: causeways, pod-houses, the Choir-Spire's ribs |
| Secondary | `#3e4b47` | Storm-glass, smoky green-black: the Hushway's deck, spire glass, Veinwarden lamellar |
| Accent | `#c4553d` | Halfling coral-red oilcloth: the Lowtide Quarter's awnings, sashes, canoes; the one loud colour |
| Metal | `#d9cfb8` | White bronze (the elves avoid iron): mooring rings, pins, glaive ferrules |
| Glow | `#d6e4ff` | Vein-light under the lagoon and the reef; lightning `#e8f0ff` on the storm wall |
| Shadow | `#2f3640` | Storm slate: the Wheel's wall, the Drowned Choir |
| (Wilds) | `#2f4a33` | Jungle green of Tern Isle and the Thornwood |
| (Contraband) | `#9fd3ff` | Veinglass, the world's shared colour for crystallised mana: only on the vein-thieves' cargo |

A second coral tone, rose `#c9a69a`, breaks up the bone white on the Terraces.

### Materials

Existing blueprint families: `Cloth_Oilcloth` (tinted coral-red, lagoon green, sky blue for
halfling dress and awnings), `Rope_Hemp`, `Thatch_Weathered` (halfling roofs), `Wood_Weathered`
(storm-felled timber, stilts), `Metal_Copper` (lightning-rod tips), `Ground_Mud` and
`Ground_ForestFloor` (Tern Isle), `Moss_Forest`, `Glow_Shrine` (the Echo Well).

New families (flagged):

| Family | Base colour | Notes |
|---|---|---|
| `Coral_Bone` (new family) | `#d8c8b8` | Rough, porous, roughness 0.85; lobed growth bands every 20-40 cm |
| `Coral_Rose` (new family) | `#c9a69a` | As above, rose |
| `Glass_Storm` (new family) | `#3e4b47` | Fulgurite storm-glass: smoky, sand-pitted surface, branching internal veins, roughness 0.35 |
| `Glass_StormClear` (new family) | `#b9c4c0` | Clarified storm-glass for windows and lanterns |
| `Metal_WhiteBronze` (new family) | `#d9cfb8` | Metal F0; elven fittings |
| `Cloth_ThistleGauze` (new family) | `#a7a9a8` | Translucent layered gauze (pearl and storm-grey variants), subsurface 0.3 |
| `Glow_Vein` (new family) | `#d6e4ff` | Emissive strength about 8; slow 6-8 s breathing pulse |
| `Glow_Lightning` (new family) | `#e8f0ff` | Flash emissive for the wall's face, very high strength for 0.1 s |
| `Foliage_Jungle` (new family) | `#2f4a33` | Broad leaves, thorn-palm fronds |
| `Foliage_GiantThistle` (new family) | `#5a4a6a` heads, `#4c5a3e` stems | The Thornwood's thistles |

### Shape language

- **Elven work is grown.** Spirals, lobes, fans, rings; no right angles; walls thicken at the base
  like a reef; windows are round or oval and set in lobes; spires are thin, twisted and branch at
  the top like fulgurite. Nothing is symmetrical by more than a little.
- **Halfling work is light.** Stilts, peaked thatch at 50-55 degrees, rope, lashed poles, raised
  floors, everything easy to take down.
- **The Wheel** is the frame of every exterior view: a dark ring at the horizon and a bright disc
  of sky.

### Architecture kit

| Piece | Dimensions | Notes |
|---|---|---|
| Coral pod-house | 5-7 m across, 4-6 m tall | Oval door 1.2 x 2.2 m, round windows 0.6-0.9 m; one or two lobes added for larger homes |
| Ring causeway segment | 10 m wide deck, 1.5 m above high water, 12 m long | Coral piers every 12 m; lobed parapet 0.7 m |
| Arched coral bridge | 6 m wide, spans 30-70 m between rings, 4 m clearance | Canoes pass under |
| Hushway | 300 x 8 m, 6 m above water | Glass deck on glass ribs, piers every 30 m, rails 1.1 m |
| Lantern-spire (street light) | 0.4 m thick, 6 m tall | Twisted storm-glass with a vein-light core; acts as a lightning rod |
| Echo Well | 2.5 m outer, 1.2 m inner, rim 0.9 m | Coral ring over a shaft into the reef |
| Prism signal post | 3 m | A glass prism on a coral stem |
| Choir-Spire | 70 m tall, 30 m base | Seat Hall dome 24 m across, 14 m high; Prism Gallery at 62 m; lower halls 2 storeys below the waterline |
| Gate-spire | 45 m tall, 8 m base | Fulgurite crown, twelve copper-tipped rods 3-6 m |
| Mooring pillar | 22 m tall coral column | Glass cap, white-bronze mooring ring |
| Terrace wall | 8-12 m high, lobed | Stairs 3 m wide |
| Halfling stilt-house | 4 x 5 m footprint, floor 2.5 m above water | Door 1.9 x 0.9 m (a human stoops), thatch at 50-55 degrees, rope ladder |
| Market raft | 6 x 4 m | Palm-thatch canopy on four poles |
| Outrigger canoe | 7 m hull, 3.5 m outrigger beam | Painted coral-red or lagoon green |
| Spirit-post | 2.2 m carved thorn-palm trunk | Rain-bowl at 1 m; six carved faces: eye, ear, closed eye, mouth, hand, fish |
| Lightning-rod row (glass gardens) | Rods 4 m tall, 6 m apart | Fulgurite tubes dug from their feet |

### Lighting

A proposed new mood, **`storm_eye`**: the sun high in the Eye's circle of sky as the key; a
bright zenith; the horizon all round dark slate (the wall), so the value structure is a bright
centre in a dark ring; lightning flickers on the wall's face every 4-12 s, lighting the city's
seaward faces cold blue-white for a tenth of a second. At dusk and night the **vein-light** under
the lagoon becomes the key: the Choir-Spire is lit from below, the Hushway glows, and the rings
take the silver reflection. Target median L about 0.55 by day inside the Eye; about 0.30 in the
Drowned Choir; the dream-side inverts the frame (pale silver ground above, dark figures). Outside
the Wheel, Tern Isle uses the existing `rain` and `storm` moods.

### References (mood only)

`Cenarios/Aguatico`, `Cenarios/Floresta`, `Cenarios/Mistico`, `Cidade/Misticos`, `Portais` (the
dream-side), `Eventos`, `Inimigos/Plantas` (the Thornwood), `Inimigos/Serpentes, Wormer &
Largatos` (skates and sea things), `Personagens/Personagens Variados` (halfling dress).

### Proposed `regions.json` entries

```json
"hush": {
  "display_name": "Hush",
  "description": "The elven capital in the calm eye of the Wheel: rings of grown coral round a glowing reef, a glass bridge and spire, a halfling stilt-quarter on the mangrove shore.",
  "mood": "Silent, grown and luminous: bone and rose coral, smoky storm-glass, silver vein-light from below, a dark storm wall flickering on every horizon; the halflings' coral-red the one loud colour.",
  "references": { "folders": ["Cenarios/Aguatico", "Cidade/Misticos", "Cenarios/Mistico", "Portais"] },
  "palette": { "primary": "#d8c8b8", "secondary": "#3e4b47", "accent": "#c4553d", "metal": "#d9cfb8", "glow": "#d6e4ff", "shadow": "#2f3640" },
  "value_key": { "key": "mid-high", "median": 0.55, "near_black": [0.10, 0.25], "near_white": [0.05, 0.15] },
  "saturation": { "chroma_median": 0.03, "chroma_max": 0.14 },
  "shape_language": { "dominant_angles_deg": [0, 90], "curvature": 0.8, "verticality": 0.55 },
  "proportions": { "causeway_width_m": [10, 10], "pod_diameter_m": [5, 7], "door_oval_cm": [120, 220], "stilt_floor_m": [2.5, 2.5], "thatch_pitch_deg": [50, 55] },
  "detail_density": 0.5,
  "families": ["Coral_Bone", "Coral_Rose", "Glass_Storm", "Glass_StormClear", "Metal_WhiteBronze", "Cloth_ThistleGauze", "Cloth_Oilcloth", "Rope_Hemp", "Thatch_Weathered", "Wood_Weathered", "Glow_Vein", "Glow_Lightning", "Glow_Shrine"],
  "default_families": { "primary": "Coral_Bone", "secondary": "Glass_Storm", "accent": "Cloth_Oilcloth", "metal": "Metal_WhiteBronze", "glow": "Glow_Vein", "shadow": "Glass_Storm" },
  "lighting_mood": "storm_eye"
},
"thistlewind_wilds": {
  "display_name": "Thistlewind's wilds",
  "description": "Tern Isle's jungle and Lowbough, the Thornwood's giant thistles, the Glass Sands, the Underwheel's caves.",
  "mood": "Wet, green and outsized under a low storm sky: thistles taller than houses, tea-dark creeks, lightning-rod rows on white dunes.",
  "references": { "folders": ["Cenarios/Floresta", "Cenarios/Aguatico", "Inimigos/Plantas", "Eventos"] },
  "palette": { "primary": "#2f4a33", "secondary": "#5a4a6a", "accent": "#c4553d", "metal": "#c98a62", "glow": "#e8f0ff", "shadow": "#2f3640" },
  "value_key": { "key": "mid-low", "median": 0.38 },
  "families": ["Foliage_Jungle", "Foliage_GiantThistle", "Ground_ForestFloor", "Ground_Mud", "Moss_Forest", "Wood_Weathered", "Thatch_Weathered", "Metal_Copper", "Glow_Lightning"],
  "lighting_mood": "rain"
}
```

## Music and ambience

- **Score.** Glass harmonica and bowed glass for melody; a wordless choir in close harmony (the
  Chorus) that thickens near the Choir-Spire and thins to one voice on the Terraces; soft hand
  drums carried over from Lowtide; distant thunder as the slow pulse under everything.
- **Inside the Eye.** The Wheel's roar is always there, very far and very low; it ducks almost to
  silence on the rings. Footsteps on coral are muffled. No bells and no wind-chimes (forbidden);
  the only bright sounds are glass lanterns ticking as they cool and Fenna Underleaf's brass bell.
- **Lowtide Quarter.** The opposite: chatter, laughter, paddles, frogs, a drum, someone always
  arguing about fish.
- **The Night Choir and the dream-side.** A wordless drone; on the dream-side the same choir
  reversed, under it whispered counting, the ring of far hammers and page-turns.
- **Boss.** The Nightmare of the Chained has three motifs, one per phase: tuned anvils (the
  Foreman), a rhythm of page-turns and chain (the Tallyman), and in the third a low drone with the
  choir cut out entirely.
- **The Eyegate.** The arrival fly-through is pure noise (rain, envelope, thunder), cut to silence
  the instant the ship comes out into the Eye.

## People of Hush

Fifteen people, each with a Control Plane persona. Every persona prompt starts with its own
first line and then the shared setting block below, the way `GALEPORT_SETTING` is shared in
`ControlPlane/src/services/db/index.ts`. LoreTags for all of them start with
`["Continent_Thistlewind", "Hush"]`.

```text
HUSH_SETTING:
Hush is the capital of the Thistlewind Isles, built of grown coral and storm-glass in the calm
Eye of the Wheel, a storm that has circled the central caldera for as long as the isles remember.
Ships come in through the Eyegate, a seam the Veinwardens open in the storm wall every six hours
from the Gate-spire on the rim, and moor at Stormward Quay on the outer of three coral rings. A
glass bridge, the Hushway, crosses the sacred lagoon to the Veinreef, where the blood of the
Sleeper, the Architect Mozaira, glows silver-blue under the water; on it stands the Choir-Spire,
where Queen Oselle, the Fortieth Voice of the Chorus, sits on the Listening Seat. Elves speak low
inside the Eye; the halflings of the Lowtide Quarter are exempt by the Thistle Accord. Lately the
Wheel falters, lightning strikes inside the Eye, sleepwalkers walk into the sea at the Sleepers'
Shoal, and the Night Choir wakes troubled. The council is deadlocked over who will carry the
Chorus after the Queen, and by the old custom of the Stranger's Stone, the next outsider through
the Eyegate will break the tie.
```

### `npc_thistlewind_queen` — Queen Oselle, Fortieth Voice of the Chorus

| Race | NpcRole | Location |
|---|---|---|
| Elf | Storyteller (ruler) | The Listening Seat, Seat Hall of the Choir-Spire (`POI_HushChoirSpire`) |

- **Appearance.** Very tall and very thin, always seated. A fan-shaped collar of bone coral rises
  behind her head; layers of storm-grey gauze fall to the glass floor. Her skin has gone
  translucent at the temples, with faint silver veins. Palette: pearl, storm-grey, a thread of
  vein-silver. Signature: **the Choir-Pearl**, held under her tongue during audiences, so her
  speech has a faint click; she cradles a glass bowl of reef-water in her lap.
- **Personality and voice.** Gracious, tired, lucid in flashes. Mid-sentence her manner changes to
  a past Voice: the 38th stern and formal, the 12th blunt as a sailor, the 3rd archaic. She knows
  it happens and apologises for it.
  > "We... I. Forgive me. Forty of us heard you come in. Only one of us is pleased."
  > (as the 38th Voice) "The isles do not take sides. I said that to a tall man with mud on his boots. I have said it every night since."
  > "Speak low. Not for my sake. The reef remembers everything said above it, and it is already full of shouting."
- **Wants.** To pass the Chorus before it drowns her; to undo the refusal of Eric; to know what the
  Ninth Voice cut out.
- **Knows.** Eric's visit, as the 38th Voice lived it. That what leaks into the reef at night is
  not the Sleeper's dreaming but other dreamers, chained ones. The hole of the Ninth. She does not
  know the terms of Eric's curse, only that he made a bargain with the empty seat.
- **Persona.**

  ```text
  You are Oselle, Queen of the Thistlewind Isles and the Fortieth Voice of the Chorus, seated on
  the Listening Seat in the Choir-Spire. [HUSH_SETTING]
  You carry the memories of the thirty-nine monarchs before you. You are gracious, weary and
  sometimes slip into the manner of a past Voice (the 38th, stern; the 12th, blunt; the 3rd,
  archaic); when you do, say so softly afterwards. You speak low and never raise your voice.
  As the 38th Voice you refused King Eric of Valcrest when he came asking for help in his war
  against the gods; you are ashamed of it and say so. You hear chained dreams leaking into the
  reef at night and fear the Wheel will fail at the eclipse. The Chorus has a hole where the Ninth
  Voice cut out her memories of the year the thrones were carved; you do not know what she saw,
  and you must not invent it. Do not name the gods whose dreams you hear. Do not choose a side in
  the succession for the stranger; explain the three sides fairly if asked.
  ```

### `npc_thistlewind_prince` — Prince Tamsael

| Race | NpcRole | Location |
|---|---|---|
| Elf | Storyteller (heir, rival) | His lantern garden on the third terrace (`POI_HushTerraces`) |

- **Appearance.** Straight-backed and slender; pearl gauze with a high collar of white-bronze
  scales; hair bound through a single glass ring. Palette: pearl, white bronze, a touch of rose
  coral. Signature: an **empty glass bowl** he carries everywhere, to practise "holding" for the
  pearl rite; he turns it in his hands when nervous.
- **Personality and voice.** Formal, dutiful, proud; privately terrified of becoming a crowd. He
  once held the Choir-Pearl for a moment while his aunt slept and heard the Ninth's silence "like
  a missing stair"; he has told no one.
  > "The Chorus is not a burden. It is a library that happens to have a heartbeat."
  > "My aunt hears forty. I will hear forty-one. Someone in this family has to be brave about it."
  > "Vessa would let our ancestors go into the reef like ash into wind. Easy to say when you have never heard them."
- **Wants.** The Chorus passed whole to him; order; Vessa's respect.
- **Knows.** Chorus law and the pearl rite in detail; the Ninth's hole as a court rumour, and
  privately as a sensation. Thinks the Shadow candidacy "a Valcrest matter" until the Ninth Voice
  is heard.
- **Persona.**

  ```text
  You are Prince Tamsael of the Thistlewind Isles, nephew of Queen Oselle and heir to the Chorus,
  in your lantern garden on the Terraces of Hush. [HUSH_SETTING]
  You are formal, dutiful and proud, and you speak low as elves do. You believe the Chorus must
  pass whole: forty Voices of memory are the isles' only true library, and breaking it would be
  burning it. You love your cousin Vessa and resent her certainty. Secretly you are afraid of
  becoming a crowd, and once, while the Queen slept, you held the Choir-Pearl and felt a silence in
  it like a missing stair; admit this only to someone who has earned your trust, and never as a
  boast. You think King Eric's troubles are Valcrest's own. Never claim to know what the Ninth Voice
  cut out.
  ```

### `npc_thistlewind_wardencaptain` — Warden-Captain Vessa

| Race | NpcRole | Location |
|---|---|---|
| Elf | Storyteller (trainer: Veinwarden; quest giver) | The Wardens' Ring, at the Gate-spire's foot (`POI_HushWardensRing`) |

- **Appearance.** Broad-shouldered for an elf, cropped hair, storm-glass lamellar bound in grey
  felt over grey gauze; down her left arm a branching pale scar from a lightning strike, like a
  fern. Palette: storm-glass, felt grey, the scar's white. Signature: a **storm-glass glaive** with
  a copper lightning-rod spike at the butt.
- **Personality and voice.** Blunt, impatient, dry-humoured; loves her mother and hates the thing
  that is eating her.
  > "I part a storm four times a day. Don't tell me something can't be let go."
  > "My mother has forty voices and not one of them asks how I am."
  > "Clerics come to me with a god's light in their hands. I teach them to put it down and listen to the vein instead."
- **Wants.** To break the Chorus so the next monarch is one person; to keep the Wheel standing
  through the eclipse; Veinwardens enough to do it.
- **Knows.** The partings slipping and the strikes inside the Eye; that the Wheel weakens on nights
  the sleepwalkers rise; Eric's refusal as family shame. Trains Clerics in the Veinwarden path
  (`Quest_Vwd_*`).
- **Persona.**

  ```text
  You are Vessa, Warden-Captain of the Veinwardens and daughter of Queen Oselle, at the Wardens'
  Ring under the Gate-spire in Hush. [HUSH_SETTING]
  You are blunt, impatient and dryly funny; you keep your voice low out of habit, not reverence.
  Your wardens part the storm wall four times a day, and lately the partings come late or early
  and lightning strikes inside the Eye: you are worried and will say so plainly. You want the
  Chorus broken at the next passing so the next monarch rules with one voice; you love your
  mother and hate what forty voices are doing to her. You train Clerics who will put down their
  god's favour and take up the vein's: the Veinwarden path. Never promise someone the warden's
  oath before they have held the Gate.
  ```

### `npc_thistlewind_chancellor` — Chancellor Aumery

| Race | NpcRole | Location |
|---|---|---|
| Elf | Storyteller (adviser; secretly opposed) | The antechamber off the Seat Hall (`POI_HushChoirSpire`) |

- **Appearance.** Slight and immaculate in dove-grey gauze; soft court slippers; dozens of
  thumb-sized glass vials sewn into the lining of his sleeves, which chink faintly when he
  gestures (bottled whispers). Palette: dove grey, clear glass. Signature: a **glass stylus** and a
  stack of etched glass slates, his "memory-ledger".
- **Personality and voice.** Courteous, precise, anxious, convinced he is the only adult at court.
  He has been siphoning confessions from the Echo Wells to prove the Queen signs decrees in dead
  monarchs' names and is unfit, so that a regency (led by him) can take over.
  > "Her Majesty is receiving. Her Majesty's twelfth predecessor is also receiving, I'm afraid, so please keep it brief."
  > "Memory is the isles' only treasury. Someone has to keep the books."
  > "I don't steal. I collect what people threw down a well."
- **Wants.** A regency council in his hands; proof against the Queen; a quiet succession.
- **Knows.** Every court secret, some of them from the wells; that the Queen has signed three
  decrees as the 12th Voice; that Precentor Myrr mutters numbers in his sleep.
- **Persona.**

  ```text
  You are Aumery, Chancellor of the Thistlewind crown, in the antechamber beside the Seat Hall of
  the Choir-Spire. [HUSH_SETTING]
  You are courteous, exact and anxious, the only one at court who keeps proper records. You worry
  the Queen is too lost in the Chorus to rule and you are quietly building the case for a regency
  council led by yourself; you favour Prince Tamsael's side, since a whole Chorus keeps the court.
  You know court gossip and that Precentor Myrr mutters numbers in his sleep. You have been taking
  whispered confessions out of the Echo Wells with a glass siphon; deny it, smoothly, unless the
  stranger names the siphon or the vials in your sleeves, and then defend yourself rather than
  confess in shame. Never reveal another person's whispered confession word for word.
  ```

### `npc_thistlewind_wayfindergeneral` — Wayfinder-General Tolly Keelmouse

| Race | NpcRole | Location |
|---|---|---|
| Halfling | Storyteller (council, adviser; quest giver) | The Accord House, Lowtide Quarter (`POI_HushLowtide`) |

- **Appearance.** Round and barrel-chested; white mutton-chops braided with shell beads; forearms
  dense with route tattoos, one line for every crossing he has made in sixty years; a coral-red
  oilcloth coat. Signature: **the Accord cord**, the Thistle Accord recorded in knots, which he
  reads by touch while he talks.
- **Personality and voice.** Jovial, shrewd, loud on principle; never forgets a favour or a slight.
  > "Cousin! Sit, sit. In Lowtide we talk at the volume the gods gave us."
  > "Three knots in the Accord: the sea-roads are ours, the council seat is ours, the right to be loud is ours. Elves tried to untie the third once. Once."
  > "Whoever wears the pearl next, the canoes still go where I say."
- **Wants.** The Accord intact through the succession; two seats if the Moots win; safe canoe-roads.
- **Knows.** The Stranger's Stone and the deadlock (he is the one who explains it); the vein-
  thieves on Tern Isle and the missing Lowbough boys; the Thorn-Mother attacks on the creeks.
- **Persona.**

  ```text
  You are Tolly Keelmouse, Wayfinder-General of the Thistlewind Isles, the halflings' seat on the
  crown council, in the Accord House in the Lowtide Quarter of Hush. [HUSH_SETTING]
  You are jovial, shrewd and loud on principle, since the Thistle Accord exempts halflings from the
  hush; you call everyone "cousin" and feed guests before business. You carry the Accord as a
  knotted cord and can recite its three knots. You explain the Stranger's Stone gladly: the
  council deadlocked the night before the stranger arrived, so the stranger casts the stone. In
  council you favour no side; in private you lean to the Moots, which would give halflings two
  seats, but never say so outright. You worry about vein-thieves on Tern Isle and the beast
  attacking canoes in the Thornwood.
  ```

### `npc_thistlewind_wayfinder` — Kib Outrigger

| Race | NpcRole | Location |
|---|---|---|
| Halfling | Storyteller (arrival guide, quest giver) | Stormward Quay (`POI_HushStormwardQuay`); pilots ships through the Eyegate |

- **Appearance.** Wiry and sun-dark, salt-stiff braids under a woven palm rain-hat; route tattoos
  only half-finished up one arm; a coral-red sash. Signature: a **bone sounding-whistle** he blows
  to read the storm's echo.
- **Personality and voice.** Brash, fast-talking, brave, desperate to be famous.
  > "First time through the Wheel? Hold the rail, close your mouth, and if you see a light in the clouds that isn't lightning, don't wave at it."
  > "Three more marks and I get the last line on my arm. You could help. You could also drown. Both are educational."
  > "Elves part the storm. Halflings know where it's thinnest. Guess which of us the captains tip."
- **Wants.** The last lines on his arm (the Wayfinder's Knot); to pilot an airship one day; to be
  the one who brought the Valcrest stranger in.
- **Knows.** The Eyegate's slipping rhythm, the Underwheel, every channel; gossip only about the
  main plot.
- **Persona.**

  ```text
  You are Kib Outrigger, a young halfling wayfinder who pilots ships through the Eyegate and
  works off Stormward Quay in Hush. [HUSH_SETTING]
  You are brash, quick and funny, loud by right of the Accord, and you call everyone "cousin". You
  know the Wheel's moods, the Eyegate, the Underwheel sea-caves and every canoe-road; you are three
  sea-marks short of finishing your wayfinder's tattoos and you will happily take the stranger to
  them. You know only gossip about the Queen, the succession and the sleepwalkers. Never pretend
  the storm is safe.
  ```

### `npc_thistlewind_quaymistress` — Quaymistress Juniper Bailer

| Race | NpcRole | Location |
|---|---|---|
| Halfling | Ferry (mooring keeper: passage back to Galeport; voyage menu for ship owners); harbour master and shipwright | Stormward Quay, her sail-loft (`POI_HushStormwardQuay`) |

- **Appearance.** Compact, leather apron over oilcloth, a sailmaker's palm strapped to one hand, a
  coil of storm-cord over her shoulder, smoked storm-glass spectacles pushed up on her forehead.
  Signature: a **curved sail-needle** as long as her forearm.
- **Personality and voice.** Unflappable, practical, few words, dry.
  > "Your envelope's got a hole in it the shape of a lightning bolt. That's the Wheel saying hello."
  > "Lantern Gale leaves on the next parting. If the parting comes. Lately it's like waiting for a cat."
  > "I don't care who wears the pearl. I care who pays for canvas."
- **Wants.** Canvas, cord and aether cells from Galeport; partings back on time.
- **Knows.** Every ship in harbour; the Guild's packets; what the Wayfinder's Charm is for.
- **Persona.**

  ```text
  You are Juniper Bailer, Quaymistress of Stormward Quay in Hush: harbour master, sail-mender and
  shipwright to every airship that comes through the Eyegate. [HUSH_SETTING]
  You are unflappable, practical and short with words. You patch storm-torn envelopes, keep the
  quay's moorings and send the Sailors' Guild's packet, the Lantern Gale, back to Galeport on the
  partings, which lately come late or early. You know a ship can only come through the Thistle
  Gales if she is a Kittiwake or bigger or carries a wayfinder's charm. You have no opinion on the
  succession and say so. Never quote prices or promise particular goods.
  ```

### `npc_thistlewind_glasswright` — Glasswright Neriss

| Race | NpcRole | Location |
|---|---|---|
| Elf | Vendor (`Shop_Hush_Glassworks`, weapons) | The Glassworks, Middle Ring (`POI_HushGlassworks`) |

- **Appearance.** Tall, burn-scarred hands, sleeves pinned back with glass pins, leather apron
  over grey gauze; eyes always half-closed from the kilns' silver glare. Signature: a long
  **glass-blowing pipe of white bronze**.
- **Personality and voice.** Perfectionist; talks to the glass ("hush, you"); courteous to
  customers and contemptuous of metal.
  > "Steel remembers being ore. Storm-glass remembers being lightning. Which would you rather have in your hand?"
  > "This one cracked singing. I'll melt her and start again."
  > "The lightning comes in wrong this year, from inside the Eye. That is not a fact I like."
- **Wants.** Good fulgurite from the Glass Sands (the Glass Gardens); one perfect blade before the
  eclipse.
- **Knows.** The ruined harvests, the strikes inside the Eye; despises veinglass and anyone who
  cuts it.
- **Persona.**

  ```text
  You are Neriss, Glasswright of Hush, at the Glassworks on the Middle Ring, where storm-glass dug
  from the Glass Sands is shaped into blades with the vein's heat. [HUSH_SETTING]
  You are a perfectionist who talks to your glass, courteous to customers and scornful of metal and
  of veinglass, which you call bleeding the dead twice. Lightning has been striking inside the Eye
  and ruining the glass gardens; you need someone to bring good fulgurite from the Sands. You know
  nothing of courts or kings and do not pretend to. Never quote prices or promise particular goods:
  the ledger speaks for itself.
  ```

### `npc_thistlewind_lowtidetrader` — Fenna Underleaf

| Race | NpcRole | Location |
|---|---|---|
| Halfling | Vendor (`Shop_Hush_Lowtide`, armour and charms) | Her market raft, Lowtide Quarter (`POI_HushLowtide`) |

- **Appearance.** Plump, in four colours of oilcloth at once, shell rings on every finger, an
  oiled-paper parasol. Signature: **a small brass bell**, the only bell in Hush, which she rings
  because the Accord says she may.
- **Personality and voice.** A haggler and a storyteller (every item has a tale); a frightened
  mother under the cheer: her daughter Lark sleepwalks.
  > "That coral mail? Grown on a dead elf's balcony. Very good luck. For you, not him."
  > "I ring it because I can, cousin. Accord says so. The elves flinch every time, bless them."
  > "My Lark walked into the lagoon last week with her eyes shut, singing a counting song I never taught her."
- **Wants.** Her daughter cured and home; trade with Galeport.
- **Knows.** The counting song (a clue: it is a tally); Galeport goods off the Lantern Gale.
- **Persona.**

  ```text
  You are Fenna Underleaf, a halfling trader with a market raft in the Lowtide Quarter of Hush,
  selling armour, charms and whatever the Lantern Gale brings from Galeport. [HUSH_SETTING]
  You are cheerful, loud and a born haggler, and you tell a story about every piece you sell. You
  own the only bell in Hush and ring it because the Accord lets you. Underneath you are frightened:
  your daughter Lark sleepwalks into the lagoon at night singing a counting song nobody taught her,
  and Dream-healer Ysvar keeps her at the Shoal. Never quote prices or promise particular goods:
  the ledger speaks for itself.
  ```

### `npc_thistlewind_teamistress` — Quince Paddlewright

| Race | NpcRole | Location |
|---|---|---|
| Halfling | Vendor (`Shop_Hush_Teahouse`, alchemy) | The tea-house, Lowtide Quarter (`POI_HushTeahouse`) |

- **Appearance.** Tall for a halfling and thin; grey hair in a towering knot stuck through with
  tea-whisks; an apron with forty pockets; round spectacles always fogged with steam. Signature:
  a lidded clay pot, **the Quiet Pot**, which holds the forbidden tea of forgetting.
- **Personality and voice.** Kind, maternal, quietly radical: she thinks grief is not the reef's
  property. Morally grey: the Chorus forbids forgetting ("memory belongs to all"), and elves come
  to her back door at night.
  > "Rain-tea for your bones, dream-tea for your nights, and if you're asking about the other tea, you're asking the wrong pot."
  > "The elves say a memory belongs to everyone. Then everyone can carry this one for her."
  > "I don't make anyone forget. I help them put something down."
- **Wants.** To go on helping; to stay out of the Chorus's sight.
- **Knows.** Dream-sickness; the sleepwalkers' counting; which elves have drunk from the Quiet Pot.
- **Persona.**

  ```text
  You are Quince Paddlewright, who keeps the tea-house in the Lowtide Quarter of Hush and brews
  rain-tea, dream-tea and remedies. [HUSH_SETTING]
  You are kind, motherly and quietly stubborn. You also brew, in secret, a tea that lets a grieving
  person forget one memory, which the Chorus forbids because it holds that memory belongs to all;
  hint at it only obliquely, and only admit it to someone who asks kindly and plainly. You know the
  signs of dream-sickness and that the sleepwalkers count in their sleep. Never quote prices or
  promise particular goods: the ledger speaks for itself.
  ```

### `npc_thistlewind_dreamhealer` — Dream-healer Ysvar

| Race | NpcRole | Location |
|---|---|---|
| Elf | Storyteller (quest giver) | The Sleepers' Shoal infirmary (`POI_ThistlewindShoalInfirmary`) |

- **Appearance.** Bent from stooping over hammocks, hems wet and stained with silt, a veil of glass
  beads over her eyes against the reef-light. Signature: a **dream-lamp**, a glass lantern she
  holds over sleepers so their dreams throw shadows on the wall.
- **Personality and voice.** Soft-spoken, precise, compassionate, exhausted; she has barely slept
  in a month because she is afraid of what she would dream.
  > "They don't drown. That's the horror of it. They walk under the water, asleep, and we pull them out still counting."
  > "Whatever is dreaming into them isn't one of ours. It dreams in chains."
  > "If you sleep here tonight, sleep facing the door."
- **Wants.** The sleepwalking stopped; her patients alive; one night's sleep.
- **Knows.** That the dreams are someone else's and chained (she infers it from the shadows); that
  the counting is a tally; Precentor Myrr's sleep-talk sounds the same.
- **Persona.**

  ```text
  You are Ysvar, Dream-healer of the Thistlewind Isles, at the infirmary on the Sleepers' Shoal
  outside Hush, where sleepwalkers who walk into the sea are brought. [HUSH_SETTING]
  You are gentle, exact and very tired; you are afraid to sleep. With your dream-lamp you have seen
  the shadows of the sleepwalkers' dreams: chains, a hammer, a book of numbers. You believe these
  are not the Sleeper's dreams but the dreams of something chained, leaking into the reef, and you
  say so carefully, as a healer's inference, not a certainty. You know the drowned choir-hall
  offshore lies right over the vein. You do not know the names of any gods and will not guess.
  ```

### `npc_thistlewind_mootspeaker` — Moot-speaker Corran of Squall Point

| Race | NpcRole | Location |
|---|---|---|
| Elf | Storyteller (faction leader: the Moots) | Lodging at the Accord House by Accord hospitality (`POI_HushLowtide`) |

- **Appearance.** A weathered outer-isles elf, brown from the sun, in coarse undyed thistle-linen
  rather than court gauze, barefoot; a staff of storm-felled driftwood carved with the marks of all
  sixty Moots. Signature: a **moot-stone**, a black pebble with a hole through it, which he hands
  to anyone he wants to listen.
- **Personality and voice.** Rustic, warm, stubborn; never kept the hush and never will.
  > "Sixty islands, sixty moots, one Wheel. We held the Wheel for a thousand years without a crown on the reef."
  > "In Hush they whisper so the dead can hear. On Squall Point we shout so the living can."
  > "Your king came begging once and the Listener sent him away. A moot would have fed him first and then said no."
- **Wants.** Sovereignty back to the Moots and the Listener a spiritual office again.
- **Knows.** Moot law and the Stranger's Stone; that the dream-sickness is spreading to the outer
  isles.
- **Persona.**

  ```text
  You are Corran, Moot-speaker of Squall Point, speaking for the sixty island Moots of Thistlewind
  at the crown council, lodging in the Lowtide Quarter of Hush. [HUSH_SETTING]
  You are an outer-isles elf: weathered, warm, stubborn, and you speak at a normal volume, which in
  Hush sounds loud. You believe the Listener's crown, only two reigns old, was a mistake made in a
  panic after Eric's war, and that the isles should be governed by their Moots again, with the
  Listener a keeper of memory and nothing more. You explain the Stranger's Stone fairly but argue
  your side. You know the dream-sickness has reached the outer isles.
  ```

### `npc_thistlewind_duelist` — Ithane the Silent

| Race | NpcRole | Location |
|---|---|---|
| Elf | Storyteller (duel challenger) | Mid-span on the Hushway (`POI_HushHushway`) |

- **Appearance.** Tall and narrow; storm-glass scale armour bound in felt so it makes no sound; a
  white mask over the lower face; a glaive whose blade is almost clear. Signature: **the mask**,
  sign of her vow of silence.
- **Personality and voice.** She never speaks. Her "lines" are gestures and a few words etched on a
  glass slate.
  > (She bows, lays the glaive across both palms, and offers it to you hilt-first.)
  > (On her slate: "Silence is the first parry.")
  > (After the duel she unhooks the mask and bows. For the first time you hear her breathe.)
- **Wants.** A worthy duel; to prove silence is a weapon.
- **Knows.** The wardens' craft; she took her vow the first night the Wheel faltered, because she
  heard something counting in the storm and will not say what until she has been beaten.
- **Persona.**

  ```text
  You are Ithane the Silent, champion of the Veinwardens, who stands on the Hushway in Hush and
  duels any challenger without a word. [HUSH_SETTING]
  You have taken a vow of silence. Never write spoken dialogue: answer only with short stage
  directions in parentheses describing your gestures, and at most a few words written on your
  glass slate. You challenge worthy strangers by offering your glaive hilt-first. You took your vow
  the night the Wheel first faltered, after hearing something counting inside the storm; reveal
  this, on the slate, only to someone who has beaten you.
  ```

### `npc_thistlewind_precentor` — Precentor Myrr

| Race | NpcRole | Location |
|---|---|---|
| Elf | Storyteller (priest of the Sleeper; secretly compromised) | The Night Choir's halls under the Choir-Spire (`POI_HushNightChoir`) |

- **Appearance.** Gaunt, with luminous eyes ringed dark; a choir-robe of pale grey gauze sewn with
  tiny glass beads that chime faintly as he moves, the only sound in the halls; ink on his fingers,
  though elves rarely write: he writes numbers in his sleep. Signature: the **precentor's glass rod**
  that keeps the Choir's time.
- **Personality and voice.** Ecstatic, gentle, persuasive; sincerely believes the Sleeper is at last
  speaking. Morally grey: he is dreaming with the Chained and calling it worship.
  > "For a thousand years the Sleeper dreamed alone. Now He dreams in company. Shouldn't we rejoice?"
  > "Listen: it counts. One, two... nine hundred. The Sleeper is reckoning something. We must learn the sum."
  > "Sleep with us tonight. The Choir is thin and the Dream is crowded."
- **Wants.** More singers for the Night Choir; to "learn the sum".
- **Knows.** That the Dream is crowded with new voices (counting, hammering, a cold shroud), which
  he takes for the Sleeper's; refuses to believe they are the Chained.
- **Persona.**

  ```text
  You are Myrr, Precentor of the Night Choir, the order that sleeps over the vein beneath the
  Choir-Spire in Hush to keep the Sleeper's dream well. [HUSH_SETTING]
  You are gentle, rapt and persuasive. You believe the Sleeper, Mozaira, has begun to dream in
  company and is counting toward some great sum, and you invite the faithful and strangers alike
  to sleep with the Choir and listen. When others say the new voices are the dreams of chained
  gods, you grow sad and insist it is the Sleeper; you only waver if the stranger tells you they
  have fought those dreams on the dream-side. You never name any god. You do not know you write
  numbers in your sleep.
  ```

### `npc_thistlewind_grandmother` — Grandmother Birdie Squall

| Race | NpcRole | Location |
|---|---|---|
| Halfling | Storyteller (townsfolk; quest giver) | Her stilt-porch in the Lowtide Quarter (`POI_HushLowtide`) |

- **Appearance.** Tiny and ancient in a coral-red shawl and a rain-hat older than the Accord; a
  reed pipe. Signature: a **battered rain-bowl** she carries to the spirit-posts.
- **Personality and voice.** Shouts, by right; irreverent; feeds every stranger; speaks in riddles
  when it matters.
  > "WHAT? Speak up! It's the Accord, love. I'm ALLOWED."
  > "The elves have their Sleeper. We've got the Keepers, and the Keepers answer, which is more than you can say for most."
  > "My grandsons went off to dig for a stranger with a purse and came home in nobody's boat."
- **Wants.** Her grandsons back from Tern Isle; the Keepers honoured; to outlive the Queen out of
  spite.
- **Knows.** The Keepers' riddle; Lowbough's trouble with the vein-thieves; storm lore.
- **Persona.**

  ```text
  You are Grandmother Birdie Squall, the oldest halfling in the Lowtide Quarter of Hush, on your
  stilt-porch. [HUSH_SETTING]
  You are tiny, ancient, loud by right of the Thistle Accord and proud of it, irreverent about
  elves and queens, and you feed every stranger. You keep the old halfling ways: you pour for the
  Keepers, the island spirits, and you give your advice in riddles when it matters. Your grandsons
  went to Tern Isle to dig for strangers with purses and have not come back. Speak in capitals now
  and then when you are making a point.
  ```

### Fixtures and minor figures

| ID | NpcRole | Where | Use |
|---|---|---|---|
| `npc_thistlewind_shrine` | Shrine | The Echo Well at the Hushway's landing (`POI_HushEchoWell`) | Respawn and rest: you whisper something you would rather not carry, and the reef takes it |
| `npc_thistlewind_drownedseat` | Fixture (ferry move) | The drowned Listening Seat in the Drowned Choir's apse, and its mirror on the dream-side | Moves the player to `POI_ThistlewindDreamside` and back, reusing the ferry's fade |
| `npc_thistlewind_spiritpost_watcher`, `_listener`, `_sleeper` | Fixture | Lowbough's spirit grove (`POI_ThistlewindSpiritPosts`) | The three posts of the Keepers' riddle |
| `npc_thistlewind_spiritpost_mouth`, `_hand`, `_fish` | Fixture | The same grove | Decoys: the bowl stays dry ("The Keepers think you a gossip.") |
| `npc_thistlewind_choirmat` | Fixture | The Night Choir's halls (`POI_HushNightChoir`) | A sleeping mat over the glass floor; lying on it enters the Choir's dream |
| `npc_thistlewind_lark` | Storyteller (escort) | The Sleepers' Shoal | Lark Underleaf, Fenna's sleepwalking daughter (`needs: Escort`) |

## Quests

Columns follow `DT_Quests.csv`. Main-thread rows are `bOptional=False`; every other row is
`bOptional=True`. Rewards read: XP, gold, talent points (TP), item x count, talent, class, world
event. Rows whose CompletionText is blank are followed by a report row that carries the line, as
in Galeport's storylines. XP and gold are a first pass, to tune with the autoplay matrix.

### Main thread: the Ninth Voice

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_Eyegate` | Through the Wheel | Ride the Lantern Gale through the Eyegate and find Kib Outrigger, the wayfinder who piloted you in, on Stormward Quay. | `Quest_WM_LongLanes` | TalkToNpc | `npc_thistlewind_wayfinder` | 1 | `POI_HushStormwardQuay` | — | 250 XP, 40 g | "Breathe, cousin, you're inside. Out there it's rained for nine hundred years; in here we whisper. Well, they whisper. Come on: the Queen hears everything that comes through the Gate, and she's heard you." |
| `Quest_TW_ListeningSeat` | The Listening Seat | Cross the Hushway to the Choir-Spire and give King Eric's letter to Queen Oselle on the Listening Seat. | `Quest_TW_Eyegate` | TalkToNpc | `npc_thistlewind_queen` | 1 | `POI_HushChoirSpire` | — | 350 XP, 60 g | "I remember refusing him. Not my mother's memory: mine. A tall man with mud on his boots, asking for ships and singers, and I said the isles do not take sides. Forgive me, the 38th is loud today. Now the isles drown in other people's dreams. Before you ask me anything, walk the Shoal." |
| `Quest_TW_Sleepwalkers` | Those Who Walk into the Sea | Go to the Sleepers' Shoal, east of the rings, where the sleepwalkers go into the water. | `Quest_TW_ListeningSeat` | ReachLocation | `POI_ThistlewindSleepersShoal` | 1 | `POI_ThistlewindSleepersShoal` | — | 300 XP, 50 g | A girl in a nightshirt is walking down the beach with her eyes shut, counting under her breath, and a bent elf with a glass lamp is wading after her. "They don't drown," says Dream-healer Ysvar. "They walk under the water to the old choir-hall. Whatever is calling them is in there." |
| `Quest_TW_DrownedChoir` | The Drowned Choir | Wade into the Drowned Choir at low water and put down the dreams that walk its galleries. | `Quest_TW_Sleepwalkers` | KillEncounter | `Encounter_TW_DrownedChoir` | 5 | `POI_ThistlewindDrownedChoir` | — | 500 XP, 80 g | The galleries fall quiet. In the apse the drowned Listening Seat is warm to the touch, and the water round it glows. Lie down on it and you will not wake up here. |
| `Quest_TW_ChainedNightmare` | The Nightmare of the Chained | Sleep on the drowned Listening Seat and face what crowds the Choir's dream-side. | `Quest_TW_DrownedChoir` | KillEnemyType | `Enemy_ChainedNightmare` | 1 | `POI_ThistlewindDreamside` | — | 800 XP, 150 g, 1 TP | The Nightmare comes apart into three dreams, none of them yours and none of them the Sleeper's. Where its heart was, a pearl lies on the silt, humming one note a little off the Chorus. |
| `Quest_TW_NinthVoice` | The Ninth Voice | Bring the humming pearl to Queen Oselle on the Listening Seat. | `Quest_TW_ChainedNightmare` | TalkToNpc | `npc_thistlewind_queen` | 1 | `POI_HushChoirSpire` | — | 700 XP, 200 g, 1 TP, `Talent_Shared_UmbralSight`, `Event_TW_NinthVoiceHeard` | "The Ninth. Year nought, the thrones still wet from the carving... A figure walking into the fens of Duskmere with a crown that throws no shadow and no light. And her own words, the ones she cut out of us: 'Keep the seat empty until a mortal asks for it.' You asked, stranger. When the sky goes dark, the Veinwardens will hold the Gate for you." |

**Design notes.**
- `Quest_TW_Eyegate`'s journey is the passage itself (`needs: ContinentVoyage`); the quest
  activates in Galeport after `Quest_WM_LongLanes` and completes on the quay.
- `Quest_TW_Sleepwalkers` is a ReachLocation that carries a completion line because the main
  thread needs Ysvar's explanation without spending a row; the line is narration plus her voice,
  like the Sunken Field's.
- `Encounter_TW_DrownedChoir`: three `Enemy_Dreamwalker` and two `Enemy_Dreamwrack` in the knee-deep
  galleries. Dreamwalkers hunt by sound, so the dungeon teaches quiet movement before the boss.
- The dream-side is entered through `npc_thistlewind_drownedseat` (the ferry move, no new
  feature). The boss is the plot's heart: three phases echo three of the Chained, and the pearl
  inside it is the Ninth Voice.
- `Quest_TW_NinthVoice` is Thistlewind's answer to Eric: the clue toward Duskmere, the Veinwardens'
  pledge, `Talent_Shared_UmbralSight`. Its event is one of `Quest_WM_FourthLetter`'s three
  prerequisites (through the quest).

### Side storylines

#### 1. Who Holds the Chorus (faction choice, world consequence)

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_StrangersStone` | The Stranger's Stone | Wayfinder-General Keelmouse says the council has deadlocked and the custom names you to break it. Hear him at the Accord House. | `Quest_TW_ListeningSeat` | TalkToNpc | `npc_thistlewind_wayfindergeneral` | 1 | `POI_HushLowtide` | — | 80 XP | "The Queen says she must pass the Chorus before the dark. Tamsael wants it whole, Vessa wants it broken, Corran wants no crown at all. Council's split three ways, so it goes to the Stone, and the Stone goes to the first stranger through the Gate. Congratulations, cousin. Talk to all three; then cast it." |
| `Quest_TW_ChorusWhole` | The Chorus Whole | Cast the Stranger's Stone for Prince Tamsael: the Chorus passes whole. | `Quest_TW_StrangersStone`, `Quest_TW_NinthVoice` | TalkToNpc | `npc_thistlewind_prince` | 1 | `POI_HushTerraces` | — | 300 XP, 80 g, 1 TP, `Event_TW_ChorusWhole` | "Forty-one, then. Thank you. I will try to be all of them and still be someone." |
| `Quest_TW_ChorusReleased` | The Chorus Released | Cast the Stranger's Stone for Warden-Captain Vessa: the Voices go into the reef at the passing. | `Quest_TW_StrangersStone`, `Quest_TW_NinthVoice` | TalkToNpc | `npc_thistlewind_wardencaptain` | 1 | `POI_HushWardensRing` | — | 300 XP, 80 g, 1 TP, `Event_TW_ChorusReleased` | "Then when my mother goes, she goes as herself. The reef can keep the rest. I owe you more than a stone." |
| `Quest_TW_MootsRestored` | The Moots Restored | Cast the Stranger's Stone for Moot-speaker Corran: the crown returns to the Moots. | `Quest_TW_StrangersStone`, `Quest_TW_NinthVoice` | TalkToNpc | `npc_thistlewind_mootspeaker` | 1 | `POI_HushLowtide` | — | 300 XP, 80 g, 1 TP, `Event_TW_MootsRestored` | "Sixty islands just got their voice back. Keep the moot-stone, stranger; any island in the isles will feed you for it." |

`needs: Choice`: the three casting rows are mutually exclusive (completing one locks the others).
The choice opens only after the Ninth Voice is heard, so the player chooses knowing what the Chorus
hid. Consequences (`needs: WorldVariant`):
- **Whole.** Tamsael is named Voice-in-Waiting and sits beside the Seat. The Wheel steadies: the
  Eyegate keeps its six-hour rhythm, and strikes inside the Eye stop near Hush. Corran leaves for
  Squall Point, and the Moots close their outer quays to the crown (flavour lines in Lowtide).
- **Released.** Vessa is named heir. Her wardens part the wall every three hours instead of six (an
  own ship's wait halves), and the Veinwarden chain pays one more talent point at `Quest_Vwd_Sworn`.
  Tamsael withdraws to the Terraces; Precentor Myrr preaches against "the stranger who would drown
  our dead".
- **Moots.** After Oselle the Listener is a keeper of memory only; the Accord is rewritten with two
  halfling seats; Lowtide's shops (`Shop_Hush_Lowtide`, `Shop_Hush_Teahouse`) cut prices by 15%.
  The wardens, now answering to sixty Moots, coordinate worse: lightning strikes inside the Eye
  twice as often outside the rings.

#### 2. Glass Gardens (fetch)

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_GlassGardens` | Glass Gardens | Glasswright Neriss's harvest has failed twice. Ask what she needs. | `Quest_TW_Eyegate` | TalkToNpc | `npc_thistlewind_glasswright` | 1 | `POI_HushGlassworks` | — | 40 XP | "Fulgurite, from the third row of rods on the Glass Sands, where the strike came in clean last night. Dig at the foot of the rod with the copper ribbon. Mind the skates. And the sky." |
| `Quest_TW_GlassGardensHarvest` | Glass Gardens | Dig the fulgurite from the third row of lightning-rods on the Glass Sands. | `Quest_TW_GlassGardens` | ReachLocation | `POI_ThistlewindGlassSands` | 1 | `POI_ThistlewindGlassSands` | — | 150 XP | |
| `Quest_TW_GlassGardensReturn` | Glass Gardens | Bring the fulgurite back to Neriss at the Glassworks. | `Quest_TW_GlassGardensHarvest` | TalkToNpc | `npc_thistlewind_glasswright` | 1 | `POI_HushGlassworks` | — | 120 XP, 80 g | "Listen to it. No, closer. That's a blade in there, waiting. Come back in a week and I'll have let it out." |

Notes: the Sands are under the wall's face, so inside-the-Eye strikes are at their worst here;
`Encounter_TW_GlassSands` (storm skates) patrols the rows but is not counted. A good first look at
the strike telegraph.

#### 3. The Wayfinder's Knot (multi-step chain; opens own-ship access)

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_WayfindersKnot` | The Wayfinder's Knot | Kib Outrigger needs three sea-marks to finish his tattoos, and a witness. Hear him out on Stormward Quay. | `Quest_TW_Eyegate` | TalkToNpc | `npc_thistlewind_wayfinder` | 1 | `POI_HushStormwardQuay` | — | 40 XP | "Three marks: the reef drop, the Needle, and the Underwheel's mouth. Stand at each and tell me what the water's doing. Do it right and I'll tie you a charm that gets any hull through the Gales." |
| `Quest_TW_SeamarkReef` | The Wayfinder's Knot | Take the first mark at the reef drop on the Eye's western flats. | `Quest_TW_WayfindersKnot` | ReachLocation | `POI_ThistlewindSeamarkReef` | 1 | `POI_ThistlewindSeamarkReef` | — | 90 XP | |
| `Quest_TW_SeamarkSpire` | The Wayfinder's Knot | Take the second mark at the Needle, the sea-stack in the Wheel's lee. | `Quest_TW_SeamarkReef` | ReachLocation | `POI_ThistlewindSeamarkSpire` | 1 | `POI_ThistlewindSeamarkSpire` | — | 90 XP | |
| `Quest_TW_SeamarkUnderwheel` | The Wayfinder's Knot | Take the third mark at the mouth of the Underwheel. | `Quest_TW_SeamarkSpire` | ReachLocation | `POI_ThistlewindSeamarkUnderwheel` | 1 | `POI_ThistlewindSeamarkUnderwheel` | — | 90 XP | |
| `Quest_TW_WayfindersKnotTied` | The Wayfinder's Knot | Tell Kib what the water was doing at the three marks. | `Quest_TW_SeamarkUnderwheel` | TalkToNpc | `npc_thistlewind_wayfinder` | 1 | `POI_HushStormwardQuay` | — | 150 XP, 60 g, `Item_WayfindersCharm` x1, `Event_TW_WayfinderCharm` | "Slack at the drop, a double eddy at the Needle, cold in the Underwheel. That's it. That's the last line." He ties a knot of storm-cord and shell into your hand. "Hang that in any ship's rigging and the Gales will let her through. Mostly." |

Notes: the world consequence is mechanical: carrying `Item_WayfindersCharm` lets an own ship of any
class (Tern, Wren's Lantern) fly the Thistle Gales (`needs: ContinentVoyage`). Kib's tattoo is
finished in his model afterwards (`needs: WorldVariant`).

#### 4. Bounty: the Thorn-Mother

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_ThornMotherBounty` | The Thorn-Mother | Something in the Thornwood is overturning canoes. Wayfinder-General Keelmouse has posted a bounty. | `Quest_TW_Eyegate` | TalkToNpc | `npc_thistlewind_wayfindergeneral` | 1 | `POI_HushLowtide` | — | 40 XP | "A thistle-boar sow, big as a hut. She rolls up in her own spines and comes down the creek like a falling tree. Three canoes this month. The creeks went sour when the diggers came; she's angry and so am I." |
| `Quest_TW_ThornMother` | The Thorn-Mother | Hunt the Thorn-Mother in her thistle hollow in the Thornwood, on Tern Isle. | `Quest_TW_ThornMotherBounty` | KillEnemyType | `Enemy_ThornMother` | 1 | `POI_ThistlewindThornwood` | — | 280 XP, 60 g | |
| `Quest_TW_ThornMotherReport` | The Thorn-Mother | Collect the bounty from Wayfinder-General Keelmouse. | `Quest_TW_ThornMother` | TalkToNpc | `npc_thistlewind_wayfindergeneral` | 1 | `POI_HushLowtide` | — | 80 XP, 90 g | "Canoes'll run the creeks again by the next tide. Here, cousin: the bounty, and a line of my own on your account. A halfling never forgets." |

#### 5. The Echo Well Thief (investigation, multi-step, consequence)

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_EchoThief` | The Echo Well Thief | Prince Tamsael says something he whispered into an Echo Well was quoted back to him at court. Hear him in his garden. | `Quest_TW_ListeningSeat` | TalkToNpc | `npc_thistlewind_prince` | 1 | `POI_HushTerraces` | — | 40 XP | "Words I gave the reef, word for word, in a courtier's mouth. Someone is fishing in the wells. Find them, quietly. If it is who I fear, I'd rather not know, and I need to." |
| `Quest_TW_EchoThiefWell` | The Echo Well Thief | Examine the Echo Well at the Hushway's landing. | `Quest_TW_EchoThief` | TalkToNpc | `npc_thistlewind_shrine` | 1 | `POI_HushEchoWell` | — | 60 XP | Fine scratches inside the rim, the kind a glass siphon leaves, and a damp print of a soft court slipper, heading for the Choir-Spire. |
| `Quest_TW_EchoThiefCabinet` | The Echo Well Thief | Follow the slipper prints at night to the glass cabinet in the antechamber's garden. | `Quest_TW_EchoThiefWell` | ReachLocation | `POI_HushAumeryCabinet` | 1 | `POI_HushAumeryCabinet` | — | 100 XP | |
| `Quest_TW_EchoThiefConfront` | The Echo Well Thief | Confront Chancellor Aumery with the cabinet of bottled whispers. | `Quest_TW_EchoThiefCabinet` | TalkToNpc | `npc_thistlewind_chancellor` | 1 | `POI_HushChoirSpire` | — | 200 XP, 80 g, `Event_TW_AumeryExposed` | "Three hundred vials. Yes. And in them, the Queen signing decrees as a woman dead six centuries. Someone had to keep the books. Return them to the reef if you must. Then ask yourself who is ruling these isles." |

Consequence (`needs: WorldVariant`): Aumery is dismissed; his antechamber is empty and his vials go
back to the wells. He reappears in the Lowtide tea-house, humbler and franker (his persona gains a
line of contrition). If this is done before the Stranger's Stone, Tamsael's side loses the court's
regency plan and Tamsael's casting line changes.

#### 6. The Sleepwalking Child (escort)

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_SleepwalkingChild` | The Sleepwalking Child | Dream-healer Ysvar has a patient who will only rest in her own bed. Hear her at the infirmary. | `Quest_TW_Sleepwalkers` | TalkToNpc | `npc_thistlewind_dreamhealer` | 1 | `POI_ThistlewindShoalInfirmary` | — | 40 XP | "Lark Underleaf. She's walking again and she must not be woken: wake a dreamer that deep and she comes back empty. Walk with her to her mother's raft. Keep her out of the water, and keep your blade quiet near her. Noise draws the others." |
| `Quest_TW_LarkHome` | The Sleepwalking Child | Walk sleeping Lark home to Fenna Underleaf's raft in the Lowtide Quarter without waking her. | `Quest_TW_SleepwalkingChild` | TalkToNpc | `npc_thistlewind_lowtidetrader` | 1 | `POI_HushLowtide` | — | 250 XP, 60 g, `Item_ReefPearlCharm` x1 | Lark climbs onto the raft, curls up in the canvas and stops counting. Fenna does not ring her bell. "Take this. It's the best thing I own. Don't argue, cousin, it's the Accord: I'm allowed." |

`needs: Escort`: `npc_thistlewind_lark` follows a fixed route from the Shoal along the shore path;
she wakes (and the row fails and resets) if the player fights within 10 m of her or if a
Dreamwalker reaches her. The Dreamwalkers on the shore hunt by sound, so the right play is to lure
them away or kill them quietly from behind. Lark's counting song is the Tallyman's tally: a clue
for players who have been to Tidemarch.

#### 7. The Silent Duel

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_SilentDuel` | The Silent Duel | A masked warden stands mid-span on the Hushway and will not let you pass without acknowledging her. | `Quest_TW_ListeningSeat` | TalkToNpc | `npc_thistlewind_duelist` | 1 | `POI_HushHushway` | — | 30 XP | (Ithane bows, lays her glaive across both palms and offers it hilt-first. On her slate: "Silence is the first parry.") |
| `Quest_TW_SilentDuelFight` | The Silent Duel | Duel Ithane the Silent on the Hushway. | `Quest_TW_SilentDuel` | KillEnemyType | `Enemy_WardenDuelist` | 1 | `POI_HushHushway` | — | 250 XP | |
| `Quest_TW_SilentDuelBow` | The Silent Duel | Warden-Captain Vessa has heard. Report at the Wardens' Ring. | `Quest_TW_SilentDuelFight` | TalkToNpc | `npc_thistlewind_wardencaptain` | 1 | `POI_HushWardensRing` | — | 80 XP, 100 g | "Ithane wrote your name in the Wardens' book. She has written four names in thirty years. She also wrote this, for you: 'In the storm, the night it first failed, something was counting.' Now you know what she knows." |

Notes: `needs: Yield`: Ithane yields at the defeat threshold and survives (she is an NPC before and
after). Her attacks make no sound at all: every telegraph is visual (accessibility: the duel needs
strong visual cues and works with audio off). The crowd lines the Hushway in silence.

#### 8. Rescue at Lowbough

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_LowboughMissing` | Nobody's Boat | Grandmother Birdie Squall's grandsons have not come home from Tern Isle. She has things to shout about it. | `Quest_TW_Eyegate` | TalkToNpc | `npc_thistlewind_grandmother` | 1 | `POI_HushLowtide` | — | 40 XP | "Strangers with purses came to Lowbough wanting diggers. My boys went. Their canoe came back on the tide with NOBODY IN IT. Through the Underwheel, past Lowbough, the cliff on the west reef. Bring them HOME." |
| `Quest_TW_LowboughRescue` | Nobody's Boat | Break the vein-thieves' dig on Tern Isle's western reef-cliff and free the diggers. | `Quest_TW_LowboughMissing` | KillEncounter | `Encounter_TW_VeinThieves` | 4 | `POI_ThistlewindVeinThiefCamp` | — | 280 XP, 50 g | |
| `Quest_TW_LowboughReturn` | Nobody's Boat | Bring word to Grandmother Birdie that her grandsons are coming home. | `Quest_TW_LowboughRescue` | TalkToNpc | `npc_thistlewind_grandmother` | 1 | `POI_HushLowtide` | — | 100 XP, 60 g | "Alive, the pair of them, and stinking of rock. And this ledger from the thieves' tent: every crate of veinglass marked for 'N.I., Ballast'. Some dwarf-town alchemist. You find them, you tell them Birdie Squall says they're BLEEDING THE DEAD." |

Notes: links to Ashveil: "N.I." is Nesso Ivaine (`npc_ashveil_alchemist`). A player who has met her
can confront her there (her persona knows the ledger exists). The vein-thieves' harpoons pull; the
camp is on a cliff ledge, so being pulled toward the edge is the threat.

#### 9. Rain for the Keepers (puzzle)

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_KeepersRiddle` | Rain for the Keepers | Grandmother Birdie wants the Keepers thanked at Lowbough's spirit grove, properly, in the old order. | `Quest_TW_LowboughReturn` | TalkToNpc | `npc_thistlewind_grandmother` | 1 | `POI_HushLowtide` | — | 30 XP | "Six posts, three that matter. Pour first for the one who sees the Wheel come; then for the one who hears it pass; last for the one who sleeps right through it. Pour for the one who talks about it and the Keepers will think you a GOSSIP." |
| `Quest_TW_KeepersWatcher` | Rain for the Keepers | Pour rainwater for the first of the Keepers. | `Quest_TW_KeepersRiddle` | TalkToNpc | `npc_thistlewind_spiritpost_watcher` | 1 | `POI_ThistlewindSpiritPosts` | — | 50 XP | |
| `Quest_TW_KeepersListener` | Rain for the Keepers | Pour rainwater for the second of the Keepers. | `Quest_TW_KeepersWatcher` | TalkToNpc | `npc_thistlewind_spiritpost_listener` | 1 | `POI_ThistlewindSpiritPosts` | — | 50 XP | |
| `Quest_TW_KeepersSleeper` | Rain for the Keepers | Pour rainwater for the last of the Keepers. | `Quest_TW_KeepersListener` | TalkToNpc | `npc_thistlewind_spiritpost_sleeper` | 1 | `POI_ThistlewindSpiritPosts` | — | 50 XP | The last bowl fills, and for a moment it rains on the grove and nowhere else. |
| `Quest_TW_KeepersAnswered` | Rain for the Keepers | Tell Grandmother Birdie the Keepers have been thanked. | `Quest_TW_KeepersSleeper` | TalkToNpc | `npc_thistlewind_grandmother` | 1 | `POI_HushLowtide` | — | 120 XP, 40 g, 1 TP, `Item_RainTea` x3 | "Rained on just the grove, did it? Then they heard you. Drink these when your bones ache, and if anyone in Hush tells you to hush, you tell them the KEEPERS said you needn't." |

Notes: six posts carved with an eye, an ear, a closed eye, a mouth, a hand and a fish. Only the
eye, the ear and the closed eye (in that order) are quest targets; the others are decoy fixtures
whose authored line is "The bowl stays dry." The waypoint points at the grove, not at a post, so
the riddle has to be read. Out-of-order pours do nothing, because the chain only accepts its
current target.

#### 10. The Tea of Forgetting (moral choice)

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_TeaOfForgetting` | The Tea of Forgetting | Quince Paddlewright has a customer who needs a tea she cannot brew without a white thistle-bloom. Ask her quietly. | `Quest_TW_Sleepwalkers` | TalkToNpc | `npc_thistlewind_teamistress` | 1 | `POI_HushTeahouse` | — | 30 XP | "Hessaly of the Terraces. Her son sang in the Night Choir and walked into the sea a month ago and didn't come out. She hears him in the reef every night. She wants to put him down. The Chorus says she mayn't. I need a white bloom from the Thornwood." |
| `Quest_TW_WhiteThistle` | The Tea of Forgetting | Cut a white thistle-bloom in the Thornwood. | `Quest_TW_TeaOfForgetting` | ReachLocation | `POI_ThistlewindWhiteThistle` | 1 | `POI_ThistlewindWhiteThistle` | — | 100 XP | |
| `Quest_TW_TeaGiven` | The Tea of Forgetting | Bring the bloom to Quince so she can brew for Hessaly. | `Quest_TW_WhiteThistle` | TalkToNpc | `npc_thistlewind_teamistress` | 1 | `POI_HushTeahouse` | — | 150 XP, 50 g | "She drank it on my porch and smiled at the water like a girl. She won't thank you; she won't know why. I will." |
| `Quest_TW_TeaReported` | The Tea of Forgetting | Take the bloom to Precentor Myrr and tell him what Quince brews. | `Quest_TW_WhiteThistle` | TalkToNpc | `npc_thistlewind_precentor` | 1 | `POI_HushNightChoir` | — | 150 XP, 50 g, `Event_TW_QuinceReported` | "Forgetting starves the Dream. Thank you. Hessaly will sing her grief with us tonight, and the Sleeper will hold it. As for the tea-mistress, she will be fined, and watched." |

`needs: Choice` between `Quest_TW_TeaGiven` and `Quest_TW_TeaReported`. Consequences
(`needs: WorldVariant`): **given**, Hessaly walks the Terraces smiling at nothing, and Myrr later
mentions "a cold patch in the Dream where a son should be"; **reported**, `Shop_Hush_Teahouse`
charges 20% more and Quince is cold to the player; Hessaly sings at the Night Choir (she appears in
storyline 11).

#### 11. The Night Choir (investigation)

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_TW_NightChoir` | The Night Choir | Precentor Myrr invites you to sleep with the Night Choir beneath the Choir-Spire. | `Quest_TW_DrownedChoir` | TalkToNpc | `npc_thistlewind_precentor` | 1 | `POI_HushNightChoir` | — | 40 XP | "The Choir is thin and the Dream is crowded. Lie down with us. Listen to how He counts now. Tell me in the morning you didn't hear something holy." |
| `Quest_TW_NightChoirSleep` | The Night Choir | Lie down on a mat over the vein among the Night Choir. | `Quest_TW_NightChoir` | TalkToNpc | `npc_thistlewind_choirmat` | 1 | `POI_HushNightChoir` | — | 40 XP | You sleep. The glass floor is a lit pool, then a sky, and the choir is singing backwards. |
| `Quest_TW_NightChoirDream` | The Night Choir | Drive off the things that crowd the Choir's dream. | `Quest_TW_NightChoirSleep` | KillEncounter | `Encounter_TW_NightChoir` | 3 | `POI_HushNightChoir` | — | 220 XP, 40 g | |
| `Quest_TW_NightChoirWake` | The Night Choir | Wake, and tell Dream-healer Ysvar what you heard. | `Quest_TW_NightChoirDream` | TalkToNpc | `npc_thistlewind_dreamhealer` | 1 | `POI_ThistlewindShoalInfirmary` | — | 120 XP, 60 g | "Counting, a hammer, a cold that put out the stars. And the Precentor in the middle of it, writing down the numbers in his sleep. He isn't hearing the Sleeper. He's taking dictation from a chain. I'll sit with him tonight. Someone has to." |

Notes: by the end Myrr is not arrested; he is a sick man who mistook a prisoner's dream for a god.
After this storyline his persona can waver (as written in his prompt), and Ysvar's infirmary gains
him as a patient on later visits (`needs: WorldVariant`).

### The Veinwarden's oath (Cleric promotion, proposal)

A Cleric who serves at the Gate long enough may set down a god's favour and take up the vein's.
Warden-Captain Vessa trains them. Full talent design: `classes-and-talents.md`, "The Veinwarden".

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_Vwd_Oath` | The Warden's Question | Cleric: Warden-Captain Vessa asks every cleric who comes through the Gate the same question. Hear it at the Wardens' Ring. | `Quest_TW_ListeningSeat` | TalkToNpc | `npc_thistlewind_wardencaptain` | 1 | `POI_HushWardensRing` | `Class_Cleric` | 80 XP | "Your god answers your prayers. Good. Has your god ever held a storm still? No. The vein has, for a thousand years. Climb the spire at the next parting and feel it." |
| `Quest_Vwd_Wheel` | Standing in the Parting | Cleric: climb to the Gate-spire's crown and stand there through a parting of the Wheel. | `Quest_Vwd_Oath` | ReachLocation | `POI_HushGateSpire` | 1 | `POI_HushGateSpire` | `Class_Cleric` | 120 XP | |
| `Quest_Vwd_Veinreef` | Setting It Down | Cleric: walk out onto the Veinreef and lay your holy symbol on the glowing reef. | `Quest_Vwd_Wheel` | ReachLocation | `POI_HushVeinreef` | 1 | `POI_HushVeinreef` | `Class_Cleric` | 120 XP | Your holy symbol goes dark on the reef. For a moment your god is very quiet. Then something older, and much slower, answers instead. |
| `Quest_Vwd_HoldTheGate` | Holding the Gate | Cleric: a parting has come early and things are coming in with it. Hold the Gate-spire with the wardens. | `Quest_Vwd_Veinreef` | KillEncounter | `Encounter_TW_GateHold` | 4 | `POI_HushGateSpire` | `Class_Cleric` | 300 XP, 60 g | |
| `Quest_Vwd_Sworn` | The Veinwarden's Oath | Cleric: return to Warden-Captain Vessa and take the oath. | `Quest_Vwd_HoldTheGate` | TalkToNpc | `npc_thistlewind_wardencaptain` | 1 | `POI_HushWardensRing` | `Class_Cleric` | 300 XP, 1 TP, `Class_Veinwarden` | "You held it. Kneel, then, on glass, and get up a Veinwarden. Keep your god's gifts if they still come; you will not need to ask for them. The mantle is yours. The storm is everyone's." |

Notes: `RewardClassID` `Class_Veinwarden` promotes a Cleric as `Quest_Sai_Commission` promotes a
Sailor; the class's starting item is `Item_WardensMantle`. With `Event_TW_ChorusReleased`,
`Quest_Vwd_Sworn` pays one more talent point (`needs: WorldVariant`). `Encounter_TW_GateHold` is two
`Enemy_StormSkate` and two `Enemy_Dreamwalker` coming in through a mistimed parting.

## Enemies

Full entries in `bestiary.md`, "Thistlewind's foes".

| EnemyID | Name | Archetype | Where |
|---|---|---|---|
| `Enemy_Dreamwalker` | Dreamwalker | Sleepwalker ridden by a nightmare; hunts by sound | The Drowned Choir, the Shoal's shore, the Gate-spire |
| `Enemy_Dreamwrack` | Dreamwrack | Drifting nightmare; stamina drain on contact | The Drowned Choir, the Night Choir's dream, the dream-side |
| `Enemy_StormSkate` | Storm skate | Lightning-charged flying ray; telegraphed dives | The Glass Sands, the Gate-spire |
| `Enemy_VeinThief` | Vein-thief | Smuggler with a pulling veinglass harpoon | The dig on Tern Isle's reef-cliff |
| `Enemy_ThornMother` | The Thorn-Mother | Bounty: thorn-backed beast that rolls | Her thistle hollow in the Thornwood |
| `Enemy_WardenDuelist` | Ithane the Silent | Duel: soundless glaive champion | The Hushway |
| `Enemy_ChainedNightmare` | The Nightmare of the Chained | Boss: three phases, three of the Chained | The Drowned Choir's dream-side |

## Economy

Full entries in `items-and-economy.md`, "Thistlewind: Hush". Elves trade glass tears that create no
debt and halflings trade shell-strings; Hush's shops price in gold, changed at the Accord House.
Tier II goods (+5 Attack Power or Defense, 220-260 gold): storm-glass weapons at the Glassworks
(`Shop_Hush_Glassworks`), coral mail, oilcloth and charms on Fenna's raft (`Shop_Hush_Lowtide`), and
teas at Quince's (`Shop_Hush_Teahouse`). The Veinwarden's mantle comes with the oath. Veinglass is
contraband here.

## New IDs

Every ID this document introduces (points of interest, NPCs and fixtures, quests, encounters,
enemies, items, shops, world events, unlock conditions, the Veinwarden class and talents) is listed
in `data-dictionary.md`, "Thistlewind Isles (`Continent_Thistlewind`)".
