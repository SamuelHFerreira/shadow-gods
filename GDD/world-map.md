# Shadow Gods — The World Map

**Status: Designed (not built).** This page places all seven continents of Tera around Valcrest
Reach, names the oceans, currents and sky-lanes between them, gives voyage times, and says how a
player reaches each continent from Galeport's airship harbour and what opens each route. The four
kingdoms it opens are documented in full in their own pages:

| Kingdom | Continent | Page |
|---|---|---|
| The dwarven kingdom (the Anvil-Throne) | `Continent_Ashveil`, Ashveil Peaks | `continents/continent-03-ashveil.md` |
| The elven kingdom (the Listener's Crown) | `Continent_Thistlewind`, Thistlewind Isles | `continents/continent-04-thistlewind.md` |
| The second human kingdom (the Crown of Tidemarch, held in fee) | `Continent_Tidemarch`, Tidemarch (new) | `continents/continent-06-tidemarch.md` |
| The Dragon kingdom of the God-Dragon King Arkhmuth | `Continent_Sunwound`, The Sunwound (new) | `continents/continent-07-sunwound.md` |

`Continent_Duskmere` and `Continent_Kharsad` stay stubs; this page only fixes where they lie.

## Decisions recorded

- **Dwarven kingdom → Ashveil Peaks.** The stub's "guild-hierarchies rather than royal lines"
  survives: the Anvil-Throne is elective. The seven guild-masters weigh the candidates on the Great
  Scale, and the one elected gives up guild and surname to rule as "the Unguilded". Ashveil's
  dwarves hate royal lines because their old kings were the Forge-Princes of their former god.
- **Elven kingdom → Thistlewind Isles.** The elves rule now; the halflings remain a respected
  minority whose rights (the sea-roads, a council seat, freedom from the hush) are fixed by the
  Thistle Accord. The stub's loose druidic confederacy survives as the island Moots, which still
  govern locally under the Listener's Crown.
- **Second human kingdom → Tidemarch, a new continent (continent-06), west of Valcrest.** Valcrest
  fought the gods; Tidemarch paid them. It is cold, coastal and bright where Valcrest is warm,
  hilly and gothic; a young queen under a regency where Valcrest has an ancient king; a church of
  contracts where Valcrest has no faith at all.
- **Dragon kingdom → the Sunwound, a new continent (continent-07), far east.** Arkhmuth is the
  last of Tera's hunger, once leashed by Belor as the Teeth of the gods' Compact; he is bargained
  with and, if refused, fought until he yields.
- **Canon gloss: "the last human kingdom".** Valcrest is the last human kingdom, and Eric the last
  mortal king, in the sense the cosmology means: the last crown that answers to no god. By its own
  law Tidemarch's monarch is "Holder of the Crown in Fee", a tenant of the god it paid, and the
  Kept of the Sunwound have no kingdom at all. `continent-01-valcrest.md` and the data dictionary
  now say "the last free human kingdom".

## The seven continents

| ContinentID | Name | Status | Ruler and capital | From Valcrest | Ocean | Travel map (X, Y) |
|---|---|---|---|---|---|---|
| `Continent_Valcrest` | Valcrest Reach | Playable (vertical slice) | King Eric, Corvane Keep | — | — | (0.50, 0.50) |
| `Continent_Duskmere` | Duskmere | Stub | No king; moot-councils | North-west | the Hollow Sea | (0.30, 0.25) |
| `Continent_Ashveil` | Ashveil Peaks | Designed | The Anvil-Throne (empty: an interregnum), Ballast | North-east | the Ashen Sea | (0.70, 0.20) |
| `Continent_Thistlewind` | Thistlewind Isles | Designed | Queen Oselle, Fortieth Voice of the Chorus, Hush | South-west | the Lantern Sea | (0.20, 0.75) |
| `Continent_Kharsad` | Kharsad Dunes | Stub | Beastkin clans; no crown | South-east | the Brazen Sea | (0.75, 0.70) |
| `Continent_Tidemarch` | Tidemarch | Designed (new) | Queen Maelis Ostrel, "the Unpaid", Moonhythe | West | the Grey Reach | (0.08, 0.40) |
| `Continent_Sunwound` | The Sunwound | Designed (new) | Arkhmuth, the Jaw That Remains, Gildmaw | Far east, past the gap between Ashveil and Kharsad | the Gilt Deep | (0.94, 0.45) |

The travel map's X runs west to east and Y north to south, matching the existing rows in
`DT_Continents.csv`.

## The sky above the sea

Three things in Tera's sky shape every voyage:

- **The moons.** The worlds Tera dragged into its wake circle it as moons (`cosmology.md`, section
  6), a dozen of them visible on a clear night. Their pulls add up unevenly, so tides on Tera are
  large and irregular: **moon-tides** that can rise 12 m in an evening on a shallow coast and
  barely move the next day. Tidemarch lives by tables that predict them. The eclipse moon, the one
  whose shadow will cross the three suns when King Eric dies, is visibly larger this year;
  Tidemarch calls it **the Bailiff**.
- **The three suns** kindled by the Titans. Sailors navigate by which of them is up; no airship
  flies at the Gilt Deep's latitude by day without smoked lenses, because the Sunwound adds a
  fourth light from below.
- **The Titans' ward** sits far above anything that flies. Airships never come near it; it shows
  only as a faint shimmer at dawn.

## Oceans and currents

| Ocean | Between | Character | Current | Hazards |
|---|---|---|---|---|
| **The Grey Reach** | Valcrest and Tidemarch (west) | Cold, grey-green, the biggest moon-tides on Tera, fog banks every morning | **The Cold Wash**, running south along Tidemarch's coast and bending east toward Valcrest's southern shore | Fog, tide-races off the Tidemarch flats, the Dyke-Gnawer's kin |
| **The Hollow Sea** | Valcrest and Duskmere (north-west) | Still, black, under a mist that never lifts | None anyone can measure | No wind: "the mist eats wind". No sky-lane forms over it |
| **The Ashen Sea** | Valcrest and Ashveil (north-east) | Waves skinned with grey ash; rafts of pumice big enough to walk on | **The Pumice Drift**, carrying pumice south-west onto Valcrest's north coast | Ash that sickens aether cells; pumice rafts that foul hulls; sulphur squalls |
| **The Lantern Sea** | Valcrest and Thistlewind (south-west) | Warm, clear, bioluminescent at night | **The Lantern Current**, running north-east toward Valcrest (the reason Thistlewind's driftwood reaches the Vale's rivers) | **The Thistle Gales**: a storm belt across the sea's southern half, with the Wheel at its heart |
| **The Brazen Sea** | Valcrest and Kharsad (south-east) | Hot, glaring, salt-white shallows | The Dry Drift | Sand-squalls blowing off Kharsad |
| **The Gilt Deep** | Valcrest and the Sunwound (far east) | The deepest ocean known; near the Sunwound its water glows faint gold at night from the Wound's light refracted beneath it | **The Inflow**, a surface current running toward the Sunwound's coast | No harbour for foreign hulls: the Sunwound's coast is sheer cliff |

Beyond the seven continents lie the **Outer Waters**, uncharted. Galeport's cartographers mark them
"not yet".

## Sky-lanes

A sky-lane is a steady high wind, 1,500-3,000 m up, that carries an airship far faster than her own
sails and cells. At sea level they are useless; a ship "climbs to the lane" after leaving port and
"drops out" over her destination. Galeport's Sailors' Guild charts them, and Siv Arden's survey of
the winds round the Greyspire (`Quest_GP_Survey`) is the first page of every lane chart.

| Lane | Route | Direction | Character | Who may fly it (own ships) |
|---|---|---|---|---|
| **The Westering** | Galeport → Moonhythe | Westbound | Smooth, cold, reliable; fog below | Tern and larger |
| **The Tide Lane** | Moonhythe → Galeport | Eastbound, lower and slower | Gusty over the Grey Reach | Tern and larger |
| **The Ash Road** | Galeport ⇄ Ballast | Both ways at different heights | Rides the volcanoes' thermal plumes; ash sickens aether cells, so ships carry spare cells and filters | Tern and larger |
| **The Thistle Gales** | Galeport ⇄ Hush | Both ways | A storm lane: fastest and most dangerous; ends at the Wheel, which a ship can only pass through the Eyegate | Kittiwake and larger, or any ship carrying `Item_WayfindersCharm` |
| **The Inflow** | Galeport → Gildmaw | Eastbound, low and fast | Pulled toward the Wound's rising column of hot air | Skua and Albatross, or any ship carrying `Item_ToothToken` |
| **The Outflow** | Gildmaw → Galeport | Westbound, very high | The column's outflow at altitude; only twin-cell warships can climb it unaided | Skua and Albatross, or any ship carrying `Item_ToothToken` (the Brood tows it up) |
| **The Long Gale** | Moonhythe ⇄ Hush | Both ways, round the west | The Thistle Gales' western arm | Kittiwake and larger, or with `Item_WayfindersCharm` |
| **The Rim Lane** | Ballast ⇄ Gildmaw | Both ways | The Brood's own road across the Gilt Deep's north; dragons patrol it | Only with `Item_ToothToken` |
| **The Dry Lane** | Galeport ⇄ Kharsad | — | Closed this plan: the Guild lost two ships to sand-squalls and flies it no more | — |

There is **no lane to Duskmere**: its mist eats the wind. Duskmere is reached by sea or not at all
(a future decision for whoever designs Duskmere).

## Schematic map

```
  W                                                                                      E
  +------------------------------------------------------------------------------------+
  |                                                                                    |
  |                        [DUSKMERE]                       [ASHVEIL PEAKS]            |
  |                       (stub) mist                         Ballast, in the Kettle   |
  |                    ~ Hollow Sea ~ (no lane)        Ashen Sea  /         \          |
  |      Cold Wash                                       Ash Road/           \ Rim     |
  |   [TIDEMARCH]  |                                           /               \ Lane  |
  |    Moonhythe   |  <======= the Westering ========  [VALCREST REACH]          \     |
  |    (ring-dyke) |  -------- the Tide Lane -------->  Galeport (hub)            \    |
  |        |                   ~ Grey Reach ~           Millhaven  == the Inflow ==> [THE SUNWOUND]
  |        |                                            Corvane    <= the Outflow ==  Gildmaw,
  |   the Long Gale                                   /        \     ~ Gilt Deep ~    on the Wound's rim
  |        |                     the Thistle Gales  /           \                      |
  |        |                                       /       ~ Brazen Sea ~              |
  |   [THISTLEWIND ISLES] <-----------------------+          (Dry Lane, closed)        |
  |    Hush, in the eye of the Wheel                          [KHARSAD DUNES]          |
  |          ~ Lantern Sea ~  (Lantern Current runs NE)        (stub)                  |
  |                                                                                    |
  +------------------------------------------------------------------------------------+
     ===>  sky-lane, one way          <--->  sky-lane, both ways          ~ ~  ocean
```

Routes and what opens them:

```mermaid
graph LR
  EA[Quest_EricAudience<br/>end of the vertical slice] --> KL[Quest_WM_KingsLetters<br/>the Herald, Millhaven]
  KL --> LL[Quest_WM_LongLanes<br/>Lanesmaster Dask, Galeport]
  LL -->|Ash Road, the Cinder Swift| AV[Ashveil: Ballast<br/>Quest_AV_Weighed]
  LL -->|Westering, the Dutiful| TM[Tidemarch: Moonhythe<br/>Quest_TM_EnteredInTheLedger]
  LL -->|Thistle Gales, the Lantern Gale| TW[Thistlewind: Hush<br/>Quest_TW_Eyegate]
  AV --> AVW[Quest_AV_Weighing]
  TM --> TMC[Quest_TM_TheClause]
  TW --> TWN[Quest_TW_NinthVoice]
  AVW --> FL[Quest_WM_FourthLetter<br/>the Herald]
  TMC --> FL
  TWN --> FL
  FL -->|Inflow, the Hesper| SW[Sunwound: Gildmaw<br/>Quest_SW_Supplicant]
  SW --> SWS[Quest_SW_Sworn]
  SW --> SWK[Quest_SW_KingsBite]
  SWS --> FC[Quest_WM_FourCrowns<br/>needs: AnyOf]
  SWK --> FC
  FC --> DM[Duskmere arc<br/>future]
```

## Distances and voyage times

Airships fly a lane at 45-60 km/h over the water, allowing for the climb and the drop; sea ships
make about 200 km a day. Times are in-fiction: the voyage itself is a fade, like the ferry, with
a card that names the lane and the time ("The Ash Road. Twenty hours out of Galeport.").

| Route | Ocean | Coast to coast | Lane | By airship | By sea |
|---|---|---|---|---|---|
| Galeport – Moonhythe | the Grey Reach | 900 km | the Westering out, the Tide Lane back | 18 h out, 22 h back | 5 days |
| Galeport – Ballast | the Ashen Sea | 1,000 km | the Ash Road | 20 h each way | 6 days, to Pumice Quay |
| Galeport – Hush | the Lantern Sea | 1,100 km | the Thistle Gales | 22 h, plus up to 6 h waiting for the Eyegate | 7 days, then the Underwheel caves by canoe |
| Galeport – Gildmaw | the Gilt Deep | 1,500 km | the Inflow in, the Outflow back | 26 h in, 40 h back | 10 days; no foreign harbour on the Burnt Coast |
| Moonhythe – Hush | the Grey Reach and the Lantern Sea | 1,300 km | the Long Gale | 30 h | 8 days |
| Ballast – Gildmaw | the Gilt Deep's north | 1,200 km | the Rim Lane | 24 h | — |
| Valcrest – Duskmere | the Hollow Sea | 700 km | none | — | 4 days (closed this plan) |
| Valcrest – Kharsad | the Brazen Sea | 800 km | the Dry Lane (closed) | 16 h (closed this plan) | 5 days (closed this plan) |

No other pair has a lane; a passage between them changes at Galeport.

## Getting there: Galeport's long lanes

Galeport is the hub. Every passage to another continent leaves from the head of its **Grand Pier**,
where a new mooring keeper stands beside Ferrymistress Wren's ferry:

**Lanesmaster Imre Dask** (`npc_galeport_lanesmaster`, `EShadowGodsNpcRole::Ferry`, landing
`POI_GaleportLanes`). A Sailors' Guild officer, lean and weathered, with a satchel of lane charts
and a brass speaking-trumpet he never needs; he talks in winds and hours. He runs the Guild's
long-lane packets and sells nothing: the crown pays for the king's candidate. His line on the
voyage menu is "Passage to `<capital>` aboard `<packet>`". He speaks authored lines only; no
persona is seeded for him.

| Packet | Class | Lane | To | Notes |
|---|---|---|---|---|
| **the Cinder Swift** | Kittiwake (Passenger Packet) | the Ash Road | Ballast | Spare cells in ash-filters along her rails |
| **the Dutiful** | Kittiwake | the Westering | Moonhythe | Her saloon is papered with Tidemarch tide-tables |
| **the Lantern Gale** | Cormorant (storm-rated) | the Thistle Gales | Hush | Waits at the Wheel for the Eyegate |
| **the Hesper** | Albatross (the Guild's own) | the Inflow and the Outflow | Gildmaw | Commodore Isra Calloway flies her herself: no other captain will take a ship into the Wound's air |

Each continent has one landing where the passage arrives and from which it returns:

| Continent | Landing | Keeper (`QuestNpcID`, role Ferry) | Passage back |
|---|---|---|---|
| Ashveil | the Mouth Piers on Ballast's rim, `POI_BallastMouthPiers` | Railmaster Dovrik Rail (`npc_ashveil_railmaster`) | the Cinder Swift |
| Thistlewind | Stormward Quay in Hush, `POI_HushStormwardQuay` | Quaymistress Juniper Bailer (`npc_thistlewind_quaymistress`) | the Lantern Gale |
| Tidemarch | the Mooring Mills on Moonhythe's Ring-Dyke, `POI_MoonhytheMooringMills` | Lockmaster Hendrick Sallow (`npc_tidemarch_lockmaster`) | the Dutiful |
| The Sunwound | Supplicants' Ledge below Gildmaw, `POI_GildmawSupplicantsLedge` | Ninety-Third-of-the-Left-Flank (`npc_sunwound_scenter`) | the Hesper |

### What opens each route

| Route | Opened by | Passage (no ship needed) | Own ship |
|---|---|---|---|
| Ashveil | `Quest_WM_LongLanes` | the Cinder Swift | Tern and larger, once the Mouth Piers are charted |
| Tidemarch | `Quest_WM_LongLanes` | the Dutiful | Tern and larger, once the Mooring Mills are charted |
| Thistlewind | `Quest_WM_LongLanes` | the Lantern Gale | Kittiwake and larger; any ship once the player carries `Item_WayfindersCharm` (`Quest_TW_WayfindersKnotTied`, `Event_TW_WayfinderCharm`) |
| The Sunwound | `Quest_WM_FourthLetter` (the other three kingdoms' main threads done) | the Hesper | Skua or Albatross; any ship once the player carries `Item_ToothToken` (`Quest_SW_ToothToken`, `Event_SW_ToothToken`) |
| Moonhythe – Hush direct | both landings charted | — | as Thistlewind |
| Ballast – Gildmaw direct | both landings charted | — | only with `Item_ToothToken` |
| Duskmere, Kharsad | not in this plan | — | — |

Charting works as it does in the Vale (`Game/Docs/galeport.md`, "Moorings and voyages"): arriving
at a landing, talking to its keeper or walking within 15 m of it charts it. A ship owner then gets
`Sail the <flagship> to <landing>` lines at any keeper for every charted landing their flagship
may fly to. The Petrel never leaves Valcrest: one cell, no range. Captains need nothing extra: the
rules are the ship's, not the class's. Ship ownership is optional everywhere; the packets carry
anyone the crown has vouched for.

## The world thread

These rows join the four kingdoms to the vertical slice's ending. They follow `DT_Quests.csv`
(one objective per row). They are the main campaign after the slice, so `bOptional` is False;
`Quest_EricAudience` keeps `bEndsVerticalSlice`.

| QuestID | DisplayName | ObjectiveText | Prereqs | ObjectiveType | Target | Count | Location | Restrictions | Rewards | CompletionText |
|---|---|---|---|---|---|---|---|---|---|---|
| `Quest_WM_KingsLetters` | The King's Letters | Speak with Eric's Herald in Millhaven: the king has letters for crowns across the sea. | `Quest_EricAudience` | TalkToNpc | `npc_eric_herald` | 1 | `POI_Herald` | — | 150 XP, 50 g | "Four letters under the king's seal. Three go to crowns that owe him nothing: the Anvil-Throne of Ashveil, the Chorus of Thistlewind, the crown of Tidemarch. The fourth is for the dragon of the Sunwound, and you will not carry it until three have answered. Galeport's Guild flies the long lanes. Tell them the king sends you." |
| `Quest_WM_LongLanes` | The Long Lanes | Find Lanesmaster Imre Dask at the head of Galeport's Grand Pier and claim the king's passage. | `Quest_WM_KingsLetters` | TalkToNpc | `npc_galeport_lanesmaster` | 1 | `POI_GaleportLanes` | — | 100 XP | "The king's seal? Then the Guild flies you and bills Corvane Keep. The Cinder Swift for Ashveil, the Dutiful for Tidemarch, the Lantern Gale for the Thistle Gales when the Wheel allows. Pick your lane, and pack for ash, salt or rain." |
| `Quest_WM_FourthLetter` | The Fourth Letter | Three crowns have answered. Bring their answers to Eric's Herald in Millhaven. | `Quest_AV_Weighing`, `Quest_TW_NinthVoice`, `Quest_TM_TheClause` | TalkToNpc | `npc_eric_herald` | 1 | `POI_Herald` | — | 400 XP, 100 g, 1 TP | "Ashveil will bleed the chains anew, if you bleed with them. The Chorus remembers a crown walking into Duskmere. Tidemarch has found a clause. Now the letter I hoped you would never need: the king wrote it to the dragon. Commodore Calloway will fly you. No one else will." |
| `Quest_WM_FourCrowns` | The Answers of Four Crowns | Return to Eric's Herald in Millhaven with the dragon's answer. | `Quest_SW_Sworn` or `Quest_SW_KingsBite` (`needs: AnyOf`) | TalkToNpc | `npc_eric_herald` | 1 | `POI_Herald` | — | 600 XP, 150 g, 1 TP, `Event_WM_FourCrownsAnswered` | "Sworn to the dragon or blooded on him: either way he knows your face now, and so do the gods in their chains. The king read every answer twice. Then he asked for the old maps of Duskmere." |

Design notes:
- **The letters frame the campaign.** Each kingdom's second quest is the delivery of Eric's letter
  to its ruler, and each kingdom's last main quest is its answer. Ashveil answers that the Fetters
  can be re-keyed to the candidate at the eclipse hour (`Event_AV_FettersRekeyable`); Thistlewind
  gives the Ninth Voice's memory (`Event_TW_NinthVoiceHeard`); Tidemarch finds the clause that makes
  a filled Shadow seat the judge of every debt (`Event_TM_ClauseRead`); the Sunwound offers the
  bargain (`Event_SW_BargainSworn` or `Event_SW_BargainRefused`).
- **Order.** Ashveil, Tidemarch and Thistlewind open together, in any order; the Sunwound opens
  last. The recommended order is Ashveil or Tidemarch first, Thistlewind second.
- **The fourth letter is Eric's own hand**, unsealed: "You asked me once for my keys. I said no. My
  successor may say otherwise; I will not bind them." The Herald lets the player read it.
- **`Quest_WM_FourCrowns`' completion line has variants** (`needs: WorldVariant`): if
  `Event_SW_UnkeptFreed` is set, the Herald first mentions the Kept families now camped on
  Galeport's Grand Pier and in Millhaven's square. It is the bridge to the Duskmere arc (future).
- **Every QuestID above becomes a gameplay tag**, as the existing quests are
  (`Config/DefaultGameplayTags.ini`).

## Recommended order and levels

The slice ends near level 7. These kingdoms need a higher cap than the slice's 10
(`needs: LevelCap20`, now built: the cap is 20): the existing curve (each level costs 100 XP more
than the last) puts level 20 at 19,000 XP. Each kingdom's first-pass rewards are about 3,000 XP from its main thread and about
3,000 from its side storylines, before kills.

| Band | Kingdoms | Levels |
|---|---|---|
| I | Ashveil, Tidemarch | 7-11 |
| II | Thistlewind | 10-14 |
| III | The Sunwound | 14-18 |
| (future) | Duskmere, Kharsad | 18-20 |

Gold: the slice gives an average player about 500 gold and a completionist about 2,000. Each
kingdom adds about 600 from its main thread and 700-900 from its side storylines, so a player who
finishes all four can afford a Cormorant, and a Captain a Skua. That is intentional: the Thistle
Gales and the Sunwound reward bigger hulls, and the key items (`Item_WayfindersCharm`,
`Item_ToothToken`) are the route for players who never buy one.

## Threads between the kingdoms

The kingdoms are not sealed boxes. These world events, set in one, change another:

| Set in | World event | Effect elsewhere |
|---|---|---|
| Ashveil, "A Factor's Shackles" | `Event_AV_ShacklesEmbargoed` | Tidemarch: the Settlers' refitted Quiet Fleet has no shackles, and the Drawn Lot rescue faces fewer Ledger Wardens (`needs: WorldVariant`) |
| Ashveil, the elven exile Nesso Ivaine | (story only) | Thistlewind: the vein-thieves holding halflings at Lowbough sell their veinglass to her |
| Tidemarch, "The Arrears Page" | `Event_TM_DebtSold` | The Sunwound: Arkhmuth already owns Tidemarch's debt to the Tallyman; the embassy quest has the player witness the transfer, and his bargain speaks of it |
| Tidemarch, "The Arrears Page" | `Event_TM_PageTorn` | The Tallyman's pull on his Fetter weakens; Tidemarch's Settlers riot (Tidemarch only, for now; the eclipse finale should read it) |
| Tidemarch, the dragon's envoy | (story only) | The Sunwound: Envoy Sarrow and Ambassador Hollen Merrin are the two ends of the same negotiation |
| The Sunwound, "The Unkept" | `Event_SW_UnkeptFreed` | Valcrest: Kept refugee families appear on Galeport's Grand Pier and in Millhaven's square, and the Herald speaks of them (`needs: WorldVariant`) |
| Thistlewind and Ashveil | (story only) | The elves call veinglass-mining "bleeding the dead twice"; Ashveil's runes are cut with it |
| Every kingdom | the main threads' events | `Quest_WM_FourthLetter` and `Quest_WM_FourCrowns` |

Unbuilt but recorded for the eclipse finale: the order the seals fail (the Tallyman's first,
because Tidemarch's recorded arrears pull at his Fetter), whether the candidate re-keys the
Fetters in Ballast, and whether Arkhmuth waits at the Fetters as an ally or as a hunter.

## Features the plan needs

Every quest in these pages uses the four objective types the game has (`TalkToNpc`,
`KillEncounter`, `KillEnemyType`, `ReachLocation`), and puzzles use `Fixture` NPCs as the Dark
Beacon's valve does (`npc_galeport_beacon`). Where a design needs more, the row says
`needs: <feature>`:

| Tag | What it needs | Where it is used |
|---|---|---|
| `needs: ContinentVoyage` | Voyages between continent levels: the Lanesmaster and the landing keepers offer passages and own-ship lines to other continents; travel fades and loads the destination's level at its landing; landings charted as in the Vale; per-lane ship rules and the two key items. Extends `UShadowGodsVoyageSubsystem` across levels and makes the new `DT_Continents` rows playable | All travel on this page |
| `needs: Choice` | Mutually exclusive quests: an `ExclusiveWithQuestIDs` column; when one completes, the others lock for good | Every faction choice; the Sunwound's bargain |
| `needs: AnyOf` | Prerequisites satisfied by any one of a list (an `AnyPrerequisiteQuestIDs` column) | `Quest_WM_FourCrowns`, branch merges |
| `needs: Escort` | An `EscortNpc` objective: an NPC walks a route to `ObjectiveLocationID`, the quest fails and resets if it dies, and the autoplay bot can play it | Soup rail (Ashveil), sleepwalking child (Thistlewind), Saltwives (Tidemarch), cloud-well caravan (Sunwound) |
| `needs: Timer` | An objective time limit; the quest resets when it runs out | The Saltwives' Crossing |
| `needs: Yield` | An enemy that stops at a health fraction, plays a yield and counts as killed for `KillEnemyType` without dying | Arkhmuth in the King's Bite; duels that should end without a death |
| `needs: WorldVariant` | NPC placement, dialogue lines, shop stock and prices, and level dressing switched by world-event tags (`AShadowGodsGameState::WorldStateTags`) | Every consequence listed above |
| `needs: LevelCap20` | `MaxCharacterLevel` 10 → 20 on the same curve | All four kingdoms |
| `needs: NewEffect` | Item and talent effects the native effects don't have yet (resistances, regeneration in light, debt marks) | Items and talents marked so |

## `DT_Continents.csv` rows

Applied, together with each row's data folder, site origin and respawn point (see the data
dictionary, "Continents") and the lanes above in `DT_Lanes.csv`. The first columns of the two new
rows, and the new summaries of the two designed continents, read:

```
Continent_Ashveil,Continent_Ashveil,Ashveil Peaks,,false,The dwarven kingdom of the Anvil-Throne: forge-cities round the Nail of a chained god.,"(X=0.700000,Y=0.200000)"
Continent_Thistlewind,Continent_Thistlewind,Thistlewind Isles,,false,The elven kingdom in the eye of a storm that never ends; halflings by treaty.,"(X=0.200000,Y=0.750000)"
Continent_Tidemarch,Continent_Tidemarch,Tidemarch,,false,The human kingdom that paid the gods: a city below the sea inside a ring-dyke.,"(X=0.080000,Y=0.400000)"
Continent_Sunwound,Continent_Sunwound,The Sunwound,,false,The Dragon kingdom of Arkhmuth on the rim of the wound that killed Tera.,"(X=0.940000,Y=0.450000)"
```

`Continent_Valcrest`'s summary reads "The last free human kingdom - King Eric's domain." to match
the canon gloss above.

## Duskmere and Kharsad

- **Duskmere** lies north-west across the Hollow Sea, 700 km of still black water under a mist
  that eats the wind. No lane, no packet. The Ninth Voice's memory in Thistlewind and Eric's
  request for its maps after `Quest_WM_FourCrowns` point there next.
- **Kharsad** lies south-east across the Brazen Sea. The Dry Lane is closed: the Guild lost two
  ships to its sand-squalls and will not fly it again without a reason.
