# Shadow Gods — Bestiary

Three enemy archetypes and one boss ship in the vertical slice, all placed on `Continent_Valcrest`. Each
is written to carry lore weight rather than exist as a generic damage sponge — see
`continents/continent-01-valcrest.md` for where each one is encountered.

The four kingdoms beyond Valcrest (`world-map.md`) add their own foes and bosses, from
"Ashveil's foes" on. They are designed, not built: no `EnemyID` there has a data row yet.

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

## Ashveil's foes (proposal)

Ashveil's enemies are the Foreman's leftovers: his worshippers, his machines, and the things that grow in his ash. Placement and quests: `continents/continent-03-ashveil.md`.

| EnemyID | Name | Archetype | Where |
|---|---|---|---|
| `Enemy_ClockedZealot` | Clocked zealot | Melee cultist; combos synced to a whistle | Vent Halls, Slagside rail, the Bench |
| `Enemy_ShiftCaller` | Shift-Caller | Elite support: whistles commands, restores zealots' poise | The Fourth Engine (Osk Bellows), the Bench approach |
| `Enemy_Ashcrawler` | Ashcrawler | Burrowing pack beast of fused ash and bone | The Ashfields (ash-blizzards) |
| `Enemy_BellowsGolem` | Bellows golem | Runaway steam construct; area denial | The Lungs, the proving yard, the Bellows Tier if the Nail is tapped |
| `Enemy_SlagWyrm` | The Slag Wyrm | Bounty: molten slag eel | The slag channels below Slagside |
| `Enemy_PanChampion` | Durrow "the Anvil" Smelt | Duelist on a tipping arena | The Pan, Ballast's Guild Tier |
| `Enemy_ForemansHand` | The Foreman's Hand | Boss: a god's work-glove animated through his Nail | The Bench Forge |

### `Enemy_ClockedZealot` — Clocked zealot

**Silhouette.** A dwarf in soot-black work leathers with brass tally-tags sewn across the chest like
scale-mail, an ash-mask with its filters removed (they want to breathe the work), a long-hafted
riveting hammer in both hands and hot-rivet tongs on the belt. Moves in step with the others.

**Attacks and telegraphs.** A two-hit hammer combo (wind-up over the shoulder, 0.6 s); a thrown hot
rivet at mid range (a small orange projectile, telegraphed by the tongs dipping to the belt); a
shoulder-check when the player is close and guarding. **The shift**: when a whistle blows (a
Shift-Caller's, or the eldest zealot's own), every zealot in earshot starts the same three-hit combo
in unison 0.8 s later. The whistle is the telegraph; the danger is three hammers landing on one beat.

**Weaknesses.** After the shift combo they "clock out": a 1.5 s pause with their poise halved, when
any heavy hit staggers them. Separated from the group they lose the shift entirely and fight like
tired labourers.

**Where.** The Vent Halls (`Encounter_AV_ClockedShift`), the Slagside rail terminus
(`Encounter_AV_SoupRail`), the Bench approach (`Encounter_AV_BenchShift`), the Fourth Engine beside
Osk.

**Lore.** Dwarves who believe they were never so whole as when the Foreman worked them. They mark
every valve they open with a brass tag stamped with hours, and they sing the old work-chant slowed to
a perfect, joyless tempo.

### `Enemy_ShiftCaller` — Shift-Caller

**Silhouette.** A neat dwarf among scruffy ones: combed beard, clean leathers, a brass-shod gauge-rod
as long as he is tall, and a brass whistle on a chain at the throat. Stands behind the zealots.

**Attacks and telegraphs.** Rod sweeps and a lunging jab (0.5 s, the rod drawn back level). **Call the
shift**: the whistle raised to the lips (0.6 s) starts every nearby zealot's synced combo. **Overtime**:
a long whistle (1.2 s, the cheeks puffing) restores the poise of every zealot within 8 m.

**Weaknesses.** Hitting him while the whistle is raised cancels the call. Breaking his poise silences
the whistle for 10 s, and zealots without a call fight out of step. Low health; he relies on the line.

**Where.** The Fourth Engine (`Encounter_AV_ShiftCaller` for `Quest_AV_ShiftCaller`, where Osk Bellows
fights as one, flanked by two zealots) and the Bench approach.

**Lore.** The Clocked's foremen. Osk Bellows is the first of them, and his whistle is the one the
others copy.

### `Enemy_Ashcrawler` — Ashcrawler

**Silhouette.** A low quadruped 1.6 m long, grey as the drifts, a shell of fused ash over a skeleton
borrowed from whatever died in the fall: goat, dwarf, pine-marten. No eyes; a split jaw lined with
pumice teeth. Seen first as a moving hump in the ash.

**Attacks and telegraphs.** **Burst**: it erupts from a drift in a lunge (telegraph: the hump stops,
the ash hisses and sinks for 0.7 s). **Bite and drag**: a held bite that pulls the player 2 m toward
the pack. **Shake**: it shakes its shell, throwing a cloud of ash that greys the screen for 1.5 s
(telegraph: the shell rattles). Hunts in packs of three to five, circling under the ash.

**Weaknesses.** It cannot burrow in hard ground: on rail ties, rock or a cart it must fight in the
open. Its shell is brittle: one heavy hit breaks its poise outright. It flinches from fire and
ember glows (torches and fire auras keep it surfaced).

**Where.** The Ashfields, during ash-blizzards; the rail camp (`Encounter_AV_AshBlind`).

**Lore.** The ash remembers what it buried. The Vent-Wardens say the Foreman's Bench poured so much
heat into the mountains that even the fall-out learned to work.

### `Enemy_BellowsGolem` — Bellows golem

**Silhouette.** A 3 m steam construct: a riveted boiler-belly on short braced legs, piston arms ending
in clamp-hands, a stack venting from its back, gauges for eyes. Its pressure valve is a brass wheel
between the shoulder blades.

**Attacks and telegraphs.** **Piston punch** (the arm retracts with a hiss, 0.7 s, then fires straight).
**Steam vent**: a cone of scalding steam that lingers 3 s as area denial (telegraph: valves whistle and
the belly glows). **Charge**: a straight-line rush of 10 m (telegraph: the stack blasts black smoke
and the legs brace).

**Weaknesses.** The pressure valve on its back: a hit there vents it in a long stagger (3 s), after
which it moves at half speed for 4 s. It turns slowly, so circling to its back is the fight.

**Where.** The Lungs and the Bleeding Gallery approach, the proving yard (`Encounter_AV_RuneTrial`),
and the Bellows Tier itself if Torsk is weighed monarch and taps the Nail (`Encounter_AV_Tapped`).

**Lore.** Load-carriers built to haul in the Lungs where no dwarf can breathe. When their governors
fail they keep working, and anything in the way is load.

### `Enemy_SlagWyrm` — The Slag Wyrm

**Silhouette.** A 14 m eel of molten slag under a black crust that cracks orange as it moves; a blunt
head with no eyes and a jaw full of swallowed rail. Only its back shows above the channel until it
strikes.

**Attacks and telegraphs.** **Leap**: it bursts from the slag across a rail bridge (telegraph: the
channel bubbles brighter under the bridge for 1 s). **Slag spray**: a cone of molten slag that leaves
burning puddles for 6 s (telegraph: the head rears and the throat glows). **Tail lash** along the
channel's lip. **Coil**: if the player stands on the lip for long, it wraps the lip and crushes.

**Weaknesses.** After every spray its crust cools grey and cracks for 3 s: hits in that window deal
bonus damage and heavy poise damage, and a poise break pins it on the bridge for a further 4 s. It
cannot leave the slag except for a leap.

**Arena.** The slag channels below Slagside: three parallel channels 6 m wide, crossed by iron rail
bridges every 15 m. Fighting from the bridges is safe until it leaps.

**Where.** `POI_AshveilSlagChannel` (`Quest_AV_SlagWyrm`).

**Lore.** It eats rail because iron is the only thing in the slag that tastes of anything. The Assay
pays by recovered weight, and most of it is in the Wyrm.

### `Enemy_PanChampion` — Durrow "the Anvil" Smelt

**Silhouette.** A broad dwarf in rust-red, bare-armed, a pot helm, a two-handed maul with an anvil-shaped
head he calls the Anvil. Favours his left leg if you look closely.

**Attacks and telegraphs.** **Overhead slam** (0.9 s, the maul behind his head). **Rim-swing**: a wide
horizontal sweep that pushes the player toward the pan's edge. **Plant**: he stamps both feet with a
clang and the pan tips up to 8 degrees toward him, sliding the player in; his next slam follows. **Bash**:
a shoulder-charge after a dodge.

**Weaknesses.** His bad left knee: hits to his left side after an overhead slam drop him to one knee
(a 2.5 s stagger). He is heavy, so circling keeps the pan tipped toward the low side away from you.

**Arena.** The Pan: an iron scale-pan 14 m across hung on four chains over the shaft. The pan tilts
toward the heavier side; the rim is waist-high but a heavy hit near it can knock a light character
over (a fall to the gallery's net, ending the duel in a loss, not death).

**Where.** `POI_BallastPan` (`Quest_AV_PanFight`). He should yield at about 20% health (`needs: Yield`).

**Lore.** Champion of the Pan eleven seasons. His cousin Bodra wants him beaten before a real killer
does it.

### `Enemy_ForemansHand` — The Foreman's Hand

**Silhouette.** A colossal armoured gauntlet, 8 m tall, walking on its fingertips like a spider: iron
plates riveted over black iron, the gilt of its knuckles stripped centuries ago, five rune-plates on
the knuckles glowing veinglass blue, and in the palm a closed iron eye that opens with frost-light.
Frost smokes off its wrist, where a chain trails into the plateau toward the Kettle.

**Arena.** The Bench Forge: the top of the Foreman's anvil, a slab 60 x 40 m under the open ash-sky,
hammer-pocked into shallow hollows. A broken forge-hearth at the east end, where the Clocked laid the
stolen patterns; the anvil's horn at the west end; a 6 m drop to ash all round (falling off is not
death: a ramp of slag leads back up, but it is a long climb with the Hand waiting).

**Attacks and telegraphs.**
- **Palm slam**: it rises onto its fingertips (0.8 s, the palm-eye flickering), then slams flat. Roll
  out from under the palm.
- **Finger-sweep**: a backhand across half the arena (telegraph: it plants its thumb and the fingers
  draw back). Jump or roll through.
- **The grab**: the palm-eye opens wide for 1 s, then the hand closes on the player (crushing damage
  over 2 s; mash to struggle free, or a teammate's hit on the eye frees them).
- **Clock-in** (phase 2): it stands on its thumb and stamps down three times, each stamp sending an
  expanding shockwave ring across the anvil on a 1-2-3 beat, like a shift whistle. Roll through the
  rings on the beat.
- **Rivet flick** (phase 2): it flicks a spray of hot rivets from its fingertips in a fan (telegraph:
  the fingers curl and glow).

**Weaknesses.** The **palm-eye** when it opens before the grab: one hit cancels the grab and the Hand
topples onto its back for 4 s (its whole underside exposed). The **knuckle rune-plates**: five plates
that each break after enough damage; every broken plate shortens the slam's reach, and with all five
gone it can no longer clock-in.

**Phases.**
1. 100-60%: slams, sweeps and the grab. The Clocked at the hearth chant; the music is their slowed
   work-chant.
2. Below 60%: the chant quickens; frost runs down its chain and frost patches spread on the anvil
   (standing in one stops stamina regeneration, `needs: NewEffect`). It adds clock-in and rivet flick.
3. Below 25%: it overreaches and its fingers begin to break off one at a time; it crawls faster and
   more desperately, but its palm-eye stays half-open, so the window to topple it is wider.

**Where.** `POI_AshveilBenchForge` (`Quest_AV_ForemansHand`).

**Lore.** The Foreman's own work-glove, left on his Bench when Eric's alliance chained him. With the
stolen Fetter patterns laid on the anvil as a conduit, the Clocked let the god's will run back up his
chain and fill it. When it falls, the Nail in Ballast hums half a tone lower: proof, for anyone
listening, that the god can still move metal from his prison.

## Thistlewind's foes (proposal)

The Isles' enemies (`continents/continent-04-thistlewind.md`): nightmares of the Chained leaking
through the Veinreef, the storm's own creatures, the vein-thieves and two named champions.

| EnemyID | Name | Archetype | Where |
|---|---|---|---|
| `Enemy_Dreamwalker` | Dreamwalker | Sleepwalker ridden by a nightmare; hunts by sound | The Drowned Choir, the Shoal's shore, the Gate-spire (`Encounter_TW_DrownedChoir`, `Encounter_TW_GateHold`) |
| `Enemy_Dreamwrack` | Dreamwrack | Drifting nightmare; drains stamina on contact | The Drowned Choir, the Night Choir's dream, the dream-side (`Encounter_TW_DrownedChoir`, `Encounter_TW_NightChoir`) |
| `Enemy_StormSkate` | Storm skate | Flying ray charged with lightning; telegraphed dives | The Glass Sands, the Gate-spire (`Encounter_TW_GlassSands`, `Encounter_TW_GateHold`) |
| `Enemy_VeinThief` | Vein-thief | Smuggler with a pulling veinglass harpoon | The dig on Tern Isle's western reef-cliff (`Encounter_TW_VeinThieves`) |
| `Enemy_ThornMother` | The Thorn-Mother | Bounty: thorn-backed beast that curls and rolls | Her thistle hollow in the Thornwood, Tern Isle |
| `Enemy_WardenDuelist` | Ithane the Silent | Duel: soundless glaive champion (yields) | Mid-span on the Hushway |
| `Enemy_ChainedNightmare` | The Nightmare of the Chained | Boss: three phases, each echoing one of the Chained | The Drowned Choir's dream-side |

### `Enemy_Dreamwalker` — Dreamwalker

**Silhouette.** An elf or halfling in wet night-gauze, eyes shut, head tilted as if listening,
arms hanging loose; a drifting, unhurried walk that breaks into sudden lunges. Silt to the knees.
They murmur numbers.

**Attacks and telegraphs.** A two-handed clutch that grabs and drains stamina while held (mash to
break); a flailing three-swipe string; and the **count-lunge**: the murmured counting rises in
volume and on "nine" it lunges 6 m. They do not see: aggro comes from **noise**. Walking draws them
from 4 m, sprinting, dodging, attacking or drinking a potion from 12 m. A Dreamwalker that heard
something turns its head sharply toward the sound first (0.6 s).

**Weaknesses.** Slow to turn and deaf to stillness: approached at a walk from behind, they are open
to backstabs and heavy strikes. Low poise; a staggered Dreamwalker drops to its knees for 2 s.

**Where.** The Drowned Choir's galleries; the shore path of the Shoal (the escort); the Gate-spire
when a parting comes early.

**Lore.** Sleepers lost too long on the dream-side, until the nightmare has the whole of them. The
counting is the Tallyman's tally; the healers pull the lucky ones out of the lagoon before it
finishes.

### `Enemy_Dreamwrack` — Dreamwrack

**Silhouette.** A translucent bell 2 m tall drifting at head height, trailing ribbon-tendrils
printed with faint columns of figures and links of chain; a cold light pulsing inside.

**Attacks and telegraphs.** Contact drains stamina (12 per second) and blocks regeneration while it
lasts; a tendril lash at 3 m, telegraphed by the bell contracting for 0.5 s; in groups they drift
to surround.

**Weaknesses.** Fragile (low health) and slow; a heavy attack bursts the bell outright. Their drain
punishes guarding, so they are meant to be struck, not blocked.

**Where.** The Drowned Choir, the Night Choir's dream, the dream-side.

**Lore.** Loose fragments of the Chained's dreams, drifting where the Plane of Dreams touches the
reef. The script on the tendrils is not elvish; Tidemarch's notaries would recognise the columns.

### `Enemy_StormSkate` — Storm skate

**Silhouette.** A flying ray with a 3 m wingspan, slate-grey with seams that glow white along the
wing-edges and spine, a long whip tail; circles in pairs 8-12 m up.

**Attacks and telegraphs.** The **dive**: a crackle, then its seams glow white for 0.8 s, then it
drops onto the player's position and bursts in a 3 m lightning splash. After a dive it skims low
for 2 s; close in, a tail-whip.

**Weaknesses.** The 2 s low skim after a dive: grounded, slow and open to heavy attacks. Spent
skates (seams dark) cannot dive again for 6 s.

**Where.** The Glass Sands (they nest in the dunes' lee); the Gate-spire during mistimed partings.

**Lore.** Storm creatures that drink lightning; they follow the Wheel's strikes, so since lightning
began striking inside the Eye they have followed it in.

### `Enemy_VeinThief` — Vein-thief

**Silhouette.** Mixed races (elven exiles, halfling outcasts, a few unguilded dwarves) in dark
oilcloth with smoked-glass goggles, rock-dust to the elbows; a harpoon tipped with veinglass that
glows blue-white (`#9fd3ff`) on a coiled line.

**Attacks and telegraphs.** The **pull**: the thief winds up (0.7 s, the tip brightens) and throws;
a hit hauls the player 5 m toward the thief and into a knife jab. Knife string at close range.
Thieves at the cliff edge try to pull the player toward the drop.

**Weaknesses.** The line flies straight: a sidestep beats it. A missed throw leaves the thief
reeling in for 2 s, open to attack.

**Where.** The dig cut into Tern Isle's western reef-cliff (`Quest_TW_LowboughRescue`).

**Lore.** They dig veinglass where the Sleeper's vein runs near the surface: "bleeding the dead
twice". Their buyer signs "N.I., Ballast" (`continents/continent-03-ashveil.md`).

### `Enemy_ThornMother` — The Thorn-Mother

**Silhouette.** A thistle-boar sow 3 m at the shoulder, her back a crest of thistle-spines up to
1 m long, purple-tipped; heavy tusks; moves low and fast.

**Attacks and telegraphs.** A tusk gore and a charge (head lowered, forefoot scrapes twice); a
**spine shake** that throws spines in a 6 m ring (she rattles for 0.8 s first); and the **thorn
roll**: she curls with a long rattle (1 s) into a 4 m spiked ball and rolls in a straight line at
where the player stood when she curled, rebounding once off thistle trunks.

**Weaknesses.** A roll that hits a thistle trunk stops dead: she uncurls slowly for 3 s, belly
exposed for double damage. Fighting among the trunks is the answer; open ground favours her.

**Where.** Her thistle hollow in the Thornwood, Tern Isle (`Quest_TW_ThornMother`).

**Lore.** Thistle-boars grow huge on the vein-touched isles. She began overturning canoes when the
vein-thieves' digging soured the creeks.

### `Enemy_WardenDuelist` — Ithane the Silent

**Silhouette.** Tall and narrow in storm-glass scales bound in felt; a white mask over the lower
face; a glaive with an almost clear blade.

**Attacks and telegraphs.** Long-reach sweeping arcs; a thrust-lunge from 5 m, telegraphed by a
slow overhead pose; and **the Parting**, the wardens' rite as a technique: she plants the glaive
and sweeps both sides in one turn (her mask's glass catches the light for 0.6 s before it). She
makes no sound at all: every telegraph is visual, so the duel must read with audio off.

**Weaknesses.** Elven poise: she staggers sooner than the Isles' other champions. The Parting
commits her: a long recovery afterwards.

**Where.** Mid-span on the Hushway (`Quest_TW_SilentDuelFight`); she yields at the defeat threshold
and survives (`needs: Yield`).

**Lore.** The Veinwardens' champion, silent since the night the Wheel first faltered and she heard
something counting inside the storm.

### `Enemy_ChainedNightmare` — The Nightmare of the Chained

**Silhouette.** One shifting body made of the dreams of the gods Eric chained: grey, wax-like
dream-matter in which faces and tools surface and sink. It changes shape twice. Inside it, always
visible as a moving glow, is a humming pearl: the Ninth Voice the Chorus lost.

**Arena.** The Drowned Choir's dream-side: the choir-hall turned over, its dome a ribbed bowl
50 m across for a floor; overhead, where the lagoon's floor should be, the surface glows silver
like a sky with the Night Choir's sleepers floating in it like stars. Fallen choir-stalls give
low cover. Reached by sleeping on the drowned Listening Seat (`npc_thistlewind_drownedseat`).

**Phases.**
- **The Foreman (100-66%).** It walks bent on four limbs like a labourer, its right arm a
  forge-hammer the size of a door hung with iron tally-tags. A hammer slam (the tags ring 0.8 s
  before); **clock-in**, a stamp that sends three concentric shockwave rings across the bowl (dodge
  through the gaps); a dragging sweep that pulls debris. The pearl glows in its chest.
- **The Tallyman (66-33%).** It unfolds into a gaunt 7 m figure wrapped in drowned paper and chain,
  a pair of scales for a head. Ledger-chains lash in lines (a page-turn sound telegraphs each);
  every hit the player takes adds a **debt mark**, and at three marks it "collects": a chain grab
  that deals heavy damage. Marks fade after 8 s without being hit. The pearl glows in its open
  ledger.
- **The Shroud (33-0%).** It becomes a floating veil 10 m tall with no body, and the arena darkens
  steadily until only the pearl's glow and the player's own light remain. Folds of the shroud fall
  on the player out of the dark; each fold's edge glows faintly for 0.7 s before it falls. The
  pearl glows at the hem.

**Attacks and telegraphs.** As per phase above. Between phases it collapses into a heap of dream
for 3 s (a free window).

**Weaknesses.** **The pearl's glow.** Striking it staggers the Nightmare and deals bonus damage; in
the third phase it is the only target you can see. Holders of `Talent_Shared_UmbralSight` (on a
replay) see the shroud's folds earlier.

**Where.** The Drowned Choir's dream-side (`Quest_TW_ChainedNightmare`).

**Lore.** The prisoners in the Umbra dream, and their dreams seep into Mozaira's Plane of Dreams,
which touches Tera at the Veinreef. As the eclipse thins the seals, the dreams have crowded into
one shape: the Foreman's labour, the Tallyman's tally and the cold of a death-god the Chorus will
not name. The Ninth Voice's excised memory had sunk to the bottom of the Dream, and the Nightmare
grew round it like a pearl round grit.

## Tidemarch's foes (proposal)

The enemies of `Continent_Tidemarch` (`continents/continent-06-tidemarch.md`): the drowned tithes of a god who is owed, the Church that keeps his books, and the things that come in with the moon-tides.

| EnemyID | Name | Archetype | Where |
|---|---|---|---|
| `Enemy_Tithed` | The Tithed | Undead, slow, grabbing; drains stamina | Saltgrave (`Encounter_TM_Saltgrave`); the High Heath (`Encounter_TM_ShrikeShade`); the Tallyman's Bailiff's second phase |
| `Enemy_LedgerWarden` | Ledger Warden | Halberdier with a flash lantern | The Tithe Docks (`Encounter_TM_TitheDocks`); Low Town at night after `Event_TM_PageTorn` |
| `Enemy_FlatsCrawler` | Flats crawler | Pack scavenger that burrows | The Flats, the saltwort beds, the Saltwives' Crossing, Saltgrave's sands |
| `Enemy_DykeGnawer` | The Dyke-Gnawer | Bounty: giant lamprey | The Ring-Dyke's south-west revetment at the night flood |
| `Enemy_Debtrunner` | Debtrunner | Quick, nets in pairs | The drowned pump-mill on the Polders (`Encounter_TM_Debtrunners`) |
| `Enemy_BoardingChampion` | Captain Morwen Hale | Duel: axe and hook-shield | The *Low Bow*'s deck in Moonhythe's basin |
| `Enemy_TallymansBailiff` | The Tallyman's Bailiff | Boss: debt marks and collection | Saltgrave's counting-floor |

### `Enemy_Tithed` — The Tithed

**Silhouette.** Human-sized and hunched, as if still kneeling on the tide-steps. Bodies crusted white with salt like rimed statues, cracked open at the joints to show dark, preserved flesh; hair like wet weed; loops of tithe-coin chain round the wrists and neck that clink when they move. They drip brine and leave a white trail.

**Attacks and telegraphs.**
- *Chain swing*: a wide, slow horizontal arc with the coin-chain; the coins rattle and the chain is drawn back across the body for a full half-second first.
- *Collection*: the signature grab. The Tithed stops, straightens and holds out both hands palm-up, as if asking for payment; then lunges. On a hit it holds the player and drains stamina for 2 s (mash to break free early). Blocking does not stop it; dodging does.
- *Slump*: a falling body-slam at close range when the player stays behind it.

**Weaknesses.** The salt crust breaks under heavy blows: heavy attacks deal +50% poise damage. A missed Collection leaves it stumbling forward for about a second, back exposed. Slow on dry stone and sand; noticeably faster in water (Saltgrave's flooded floors, the boss's flooded arena).

**Where.** Saltgrave's tide-steps and flooded lower floors (four in `Encounter_TM_Saltgrave`); one at the Shrike debt-stone on the High Heath (the named "Shrike shade", `Encounter_TM_ShrikeShade`); risen in pairs by the Tallyman's Bailiff in its second phase.

**Lore.** For five hundred years Tidemarch's tithe was chained on Saltgrave's tide-steps once a year, and in bad years it included nine people chosen by lot. The tide took them; the Tallyman's claim and the salt kept them. They still collect: they reach for coin, for breath, for anything owed. Tidemarch's Church calls them "the paid", and will not say it aloud near the sea.

### `Enemy_LedgerWarden` — Ledger Warden

**Silhouette.** Tall in ink-black coats to the shin over brigandine, white notary bands, broad-brimmed hats; a halberd in the right hand and a storm lantern on a short pole in the left. Moves in measured steps, lantern held high.

**Attacks and telegraphs.**
- *Thrust*: long-reach halberd thrust; telegraphed by the lantern lifting high as the weight goes back.
- *Sweep*: a low halberd sweep at mid range that trips (knock-down); the warden plants its back foot and turns its shoulders first.
- *Flare*: the warden raises the lantern and snaps its shutter open: a flash that staggers a player facing it. Telegraph: an audible shutter click and the lantern swung to eye level. Turning the camera (and the character) away avoids it.

**Weaknesses.** The lantern: a hit on it shatters it, spilling burning oil at the warden's feet (brief damage over time) and removing the Flare for the rest of the fight. Inside halberd reach the warden can only shove. Low resistance to backstabs (the coat hides no plate at the back).

**Where.** The Tithe Docks, guarding the *Full Measure*'s gangway (`Encounter_TM_TitheDocks`, four; three with `Event_AV_ShacklesEmbargoed`); the Tallyhouse; Low Town's lanes at night, hostile on sight, after `Event_TM_PageTorn`.

**Lore.** The Church of the Great Ledger's armed servants, who walk the Notaries home and guard the Tallyhouse. Their lantern is a symbol before it is a weapon: "the Ledger sees by its own light."

### `Enemy_FlatsCrawler` — Flats crawler

**Silhouette.** Crab-like scavengers about 1.2 m across the shell, mud-grey and barnacled, with one oversized pincer and stalked eyes; packs of three to five scuttle in with every tide.

**Attacks and telegraphs.**
- *Snap*: a fast, short pincer snap; the big claw opens with a wet click first.
- *Scuttle charge*: a sideways rush across 6-8 m that knocks the player down; the crawler sinks low and its legs blur before it goes.
- *Ambush*: a buried crawler erupts beneath the player; telegraphed by a ring of bubbles in the mud 1 s before.
- *Double pincer*: rears up on its back legs and brings both claws down.

**Weaknesses.** Rearing for the double pincer exposes the soft underside (triple damage, guaranteed stagger). Slow and clumsy on salt crust and dry stone; they avoid the causeways. A pack retreats into the mud when one is killed with a heavy blow.

**Where.** The Flats; the saltwort beds (`Encounter_TM_SaltwortBeds`, ambient); the Saltwives' Crossing (`Encounter_TM_SaltwivesAmbush`); the sands round Saltgrave.

**Lore.** They feed on whatever the moon-tides leave, and Tidemarch's moon-tides leave a great deal. Flats-walkers say a crawler can feel the tide turning before any almanac can, and that a pack heading inland means run.

### `Enemy_DykeGnawer` — The Dyke-Gnawer

**Silhouette.** A giant lamprey 14 m long and 1.4 m thick: pale grey-green, eyeless, a row of gill-pores along each flank and a round rasping mouth 1.2 m across ringed with concentric teeth. It lives in the bores it cuts in the dyke's revetment; mostly the player sees a mouth and 6 m of body.

**Attacks and telegraphs.**
- *Latch*: it withdraws into its bore and the water at the mouth of the bore bulges for 1 s, then it lunges out across the revetment. On a hit it latches and drains health until shaken off (mash).
- *Rasp*: it grinds its mouth against the stone, throwing a cone of stone chips; telegraphed by a rising grinding shriek.
- *Body slam*: it heaves its length across the revetment's slope; the body coils above the water first.
- *Dive and resurface*: it vanishes into one bore and comes out of another; the bores it will use bubble.

**Weaknesses.** A missed Latch leaves it stuck half out of its bore for 2 s with its gill-pores open: critical hits there. Lamplight disorients it (it shies from a lantern or a lit torch dropped on the revetment). Heavy blows on its head as it withdraws stagger it.

**Where.** The Ring-Dyke's south-west revetment at the night flood (`POI_MoonhytheDykeBreach`). The fight starts with the water low on the revetment; the night flood rises during it, shrinking the footing as the minutes pass (level behaviour, not a timer).

**Lore.** Lampreys this size live in the deep channels of the Grey Reach and feed on whales. This one found the dyke: something in the old revetment stone tastes of the salt it likes. Every ring it bores is a fathom of weakness under four streets of Low Town (`Event_TM_DykeHeld`).

### `Enemy_Debtrunner` — Debtrunner

**Silhouette.** Ragged oilskins, knitted caps, faces masked with pages torn from ledgers and tied on with twine; light, fast and always in pairs. One carries a weighted net, the other a cudgel and a knife.

**Attacks and telegraphs.**
- *Net*: the netter twirls the net overhead twice, then throws; a hit roots the player for 1.5 s (a light attack cuts free early).
- *Pair strike*: while the player is netted, the partner closes for a knife combo.
- *Cudgel*: a quick two-hit cudgel combo, low poise damage.
- *Run*: at low health a debtrunner breaks and runs for the nearest dyke or ditch.

**Weaknesses.** Very low poise: any heavy blow staggers. Killing or staggering the netter first ends the pair's best trick. Runners can be caught; they don't fight back while fleeing.

**Where.** The drowned pump-mill on the Polders (`POI_TidemarchDebtrunnerMill`, four in `Encounter_TM_Debtrunners`), the Bailiff chain's target.

**Lore.** Debtors who ran rather than pay, and who now rob the polder carts to live. The Torn Page calls them heroes; the Bailiffs call them a writ. Their masks are their own pages, torn out.

### `Enemy_BoardingChampion` — Captain Morwen Hale

**Silhouette.** A tall, broad-shouldered woman in a salt-stained navy coat with saffron facings, a boarding axe in her right hand and a small round **hook-shield** (a buckler with a hooked iron rim) on her left forearm. Fights barefoot on wet planks.

**Attacks and telegraphs.**
- *Axe chops*: a two-hit chop combo, then a pause.
- *Hook*: she draws the shield back to her hip, then hooks the player's guard (or weapon) and yanks: a guard-break that pulls the player toward her. Telegraph: shield at hip level, a short step in.
- *Shoulder barge*: a running barge across the deck; she lowers her head first.
- *Deck slide*: when the *Low Bow* lists, she slides downhill into an axe sweep.

**Weaknesses.** A missed Hook leaves her over-extended for a second. A perfect block on her overhead chop staggers her. She is slower going uphill on the listing deck: fight from the high side.

**Where.** The deck of the *Low Bow*, Admiral Wake's frigate in Moonhythe's inner basin (`POI_MoonhytheLowBow`). The ship lists a few degrees with the tide every 20 s. She is beaten, not killed (`Quest_TM_WagerDuel`; `needs: Yield` would let her concede on screen).

**Lore.** The navy's deck champion for six years and the Admiral's oldest friend. She has never been tithed, never owed, and fights like it.

### `Enemy_TallymansBailiff` — The Tallyman's Bailiff

**Silhouette.** A gaunt figure 4 m tall, stooping even under the counting-floor's high roof. Its coat is made of drowned paper: ledger pages plastered layer on layer, the ink running in grey streaks. Where a face should be there is a blank disc of black wax stamped with the Tallyman's mark. In one hand it carries a pair of scales whose pans are crusted with coins; from its belt an open ledger a metre tall hangs on a chain; a second chain ends in an iron hook.

**Arena.** The Counting-Tower's top floor on Saltgrave (`POI_TidemarchSaltgraveShrine`): a round counting-floor 30 m across, inlaid with tally lines in pewter, with open arches on all four sides to the sea and tide-steps going down from each arch. The lectern with the Tithe Compact stands at the north arch. Pillars between the arches give cover from the Hook.

**Attacks and telegraphs.**
- *Scale slam*: it raises both pans level, pauses as if weighing, then brings them down; a ring shock 4 m round the impact.
- *Hook*: it whirls the hook-chain overhead three times, then throws; a hit drags the player to its feet. Break line of sight behind a pillar.
- *Ledger swipe*: it swings the chained ledger like a flail in a wide arc at mid range.
- *Assessment*: it points at the player and lifts its open ledger in front of its chest to "read" for 2 s.
- **Debt marks.** Every hit the player takes adds a debt mark (ink tally strokes shown over the player's health bar). At five marks it performs **Collection**: it shuts the ledger with a boom and opens both hands palm-up (the Tithed's gesture, much larger), then grabs: an unblockable hold dealing heavy damage per mark, after which the marks clear. A perfect block clears one mark.

**Weaknesses.** The open ledger during Assessment: a hit there clears one mark and staggers it. Its paper coat takes heavy poise damage; three heavy hits in a row knock it to one knee. After a Scale Slam its pans are stuck in the floor for 1.5 s.

**Phases.**
1. *Counting* (100-50% health): the moveset above, Collection at five marks.
2. *The tide comes in* (below 50%): the sea floods the counting-floor to the knee through all four arches. Movement is 15% slower and dodges shorter; two `Enemy_Tithed` climb the tide-steps every 30 s (at most four alive); Collection now needs only four marks. The Bailiff's two-note brass motif drops a fourth.

**Where.** Saltgrave's counting-floor, the objective of `Quest_TM_TallymansBailiff`. When it falls, the sea drains out of its coat and the Tithe Compact can be taken from the lectern.

**Lore.** The Tallyman's servant on Tera, the one who took delivery of the tithe for five hundred years. When its god was chained it went on counting, because nobody had told it to stop. The Compact on its lectern is the original, with the clause about the Seat That Is Empty that Tidemarch forgot it had signed.

## The Sunwound's foes (proposal)

The God-King's continent (`continents/continent-07-sunwound.md`): his servants gone feral, his
guards, his old skin and the God-King himself; light and shade decide most of these fights.

| EnemyID | Name | Archetype | Where |
|---|---|---|---|
| `Enemy_Slough` | Slough (feral) | Small, fast swarmer; scale-flick projectile; clings and drains stamina | The Moltings, Hathrel's Fall, the Scorch road; shed by both bosses |
| `Enemy_KindledGuard` | Kindled guard | Halberdier with a short ember-breath cone | The Unkept Hills, Ossiveth's eyrie, the Eyries |
| `Enemy_GlassDrake` | The Glass Drake | Mini-boss: a living-glass drake that focuses light into a beam | Its nest on the Scorch (bounty) |
| `Enemy_Glassed` | The Glassed | Glass ghosts of Vesk that shatter and reform | The Melted City of Vesk |
| `Enemy_KindledDuelist` | Lady Imra of the Twelfth Drop | Duelist (sabre, ember feints); yields at 25% | The Ring of Glass |
| `Enemy_GreatSlough` | The Great Slough | Boss: Arkhmuth's 300-year-old shed skin | The Slough Hall, the Moltings |
| `Enemy_ArkhmuthCrowned` | Arkhmuth, the Crowned Aspect | Boss: the God-King himself; a yield fight | The Crown of Teeth |

### `Enemy_Slough` — Slough (feral)

**Silhouette.** 1.1 m, lizard-built, head low, moving in quick scuttles and freezes. Plated in its
dead dragon's scale pattern, plates lifting at the edges; a crumbled limb or two. Eyes dull, no
harness cord.

**Attacks and telegraphs.**
- *Claw flurry*: two quick swipes; telegraph: it rears onto its hind legs for 0.4 s.
- *Scale flick* (ranged, 12 m): it tears a plate off its own body and flicks it; telegraph: a twist of
  the body and a glint as the plate catches the light, 0.6 s.
- *Pounce and cling*: a leap onto the player that latches on and drains stamina until shaken off with a
  dodge; telegraph: it flattens and wiggles its hindquarters, 0.7 s.
- *Crumble burst*: on death it bursts into scale shards (small area); telegraph: cracks glow along its
  plates for 1 s before it falls apart.

**Weaknesses.** Each flicked plate leaves a bare patch that takes double damage. Very low poise: any
heavy hit staggers it. Slow to turn after a pounce misses.

**Where.** Feral Sloughs: Hathrel's Fall (`Encounter_SW_FeralSloughs`, 4), the Scorch road
(`Encounter_SW_CaravanRaid`, 4), ambient in the Moltings (`Encounter_SW_MoltingsFerals`, uncounted).
Sloughs are also shed in waves by the Great Slough and by Arkhmuth in the King's Bite. Healthy Sloughs
are citizens and never hostile.

**Lore.** Sloughs quicken from a dragon's shed scales and live as long as it does. When their dragon
dies they crumble; past a certain point they lose the dragon's memories and go feral. Since Ossiveth
killed Hathrel the Lean, his orphans have been crumbling round the crater where he fell.

### `Enemy_KindledGuard` — Kindled guard

**Silhouette.** 2 m, upright, a tall horned helm and a long gilt-headed halberd; malachite-lacquered
scale-plate; ember-ringed eyes behind the visor; scale patches at the throat.

**Attacks and telegraphs.**
- *Halberd sweep*: a wide horizontal arc; telegraph: the halberd drawn back over the shoulder, 0.8 s.
- *Thrust lunge*: a long straight thrust with a step; telegraph: the guard lowers the point and sets its
  back foot, 0.6 s.
- *Ember breath*: a short cone of ember (4 m); telegraph: the throat glows white-gold through the gorget
  for 0.8 s and the guard plants its feet.

**Weaknesses.** After the ember breath it coughs for 1.2 s: a safe punish window. Slow to turn; attacks
from the side and back land freely. Newly dropped guards (Ossiveth's army) have a shorter cone and cough
longer.

**Where.** The Unkept Hills (`Encounter_SW_RunawayHunters`, 3), Ossiveth's eyrie
(`Encounter_SW_OssivethsDrops`, 4), a Kindled house in the Eyries (`Encounter_SW_WithheldTribute`, 3).

**Lore.** Kindled of ten drops or more breathe ember; the guard is the Sunwound's soldier. Rank shows in
the helm's horns: two for the Tenth Drop, more above it.

### `Enemy_GlassDrake` — The Glass Drake

**Silhouette.** A 12 m lesser drake with a long neck and short wings, its body turned to translucent
black-green glass with a dim light moving inside; a crest of glass fins along its back like a row of
lenses.

**Attacks and telegraphs.**
- *Focused beam*: it rotates its dorsal fins to catch the sun and the Wound's glow and focuses them into
  a beam; telegraph: a bright spot appears on the ground near the player and tracks them for 1.5 s, then
  the beam fires along the spot's path for 2 s.
- *Tail sweep*: telegraph: the tail lifts and its glass clinks, 0.7 s.
- *Spike burst*: glass spikes erupt round it; telegraph: its legs lock and its body brightens, 1 s.
- *Shatter* (once, at 30% health): its armour cracks and flies off in shards (heavy area damage);
  telegraph: a loud crack and a web of light across its body, 1.5 s.

**Weaknesses.** It cannot beam in shade: the nest has rock overhangs and passing cloud shadows, and the
beam fizzles there. Heavy hits (heavy slashes, shield bashes, rune detonations) crack its glass; a
cracked patch takes double damage. After the shatter it has no armour left but moves faster.

**Where.** Its nest on the Scorch (`POI_SunwoundGlassDrakeNest`), the target of
`Quest_SW_GlassDrake`.

**Lore.** Wild drakes are degenerate lines of the Brood. This one basked on the Scorch's glass so long
its scales fused into it. It teaches the Sunwound's rule before the King does: light hurts, shade saves.

### `Enemy_Glassed` — The Glassed

**Silhouette.** Human-sized glass statues with grey smoke moving inside: people of Vesk caught in the
moment the city melted, still in the poses they died in (a woman shielding a child, a man mid-shout).
They move in sudden jerks with long stillnesses between.

**Attacks and telegraphs.**
- *Grasp*: a two-handed grab; telegraph: they go perfectly still for 1 s, then lunge.
- *Wail*: a whistling cry that slows the player's stamina regeneration nearby; telegraph: the smoke
  inside rises to the head, 1.2 s.
- *Shatter-burst*: on death they explode into shards (small area); telegraph: cracking sound, 0.5 s.

**Weaknesses.** Brittle: low health, high poise damage taken. On death they leave a pile of shards that
crawls back together into a new Glassed in 6 s, unless the pile is struck once or walked through (the
player's own movement grinds it to sand). The encounter counts a Glassed as killed when its shards are
destroyed.

**Where.** The streets of Vesk (`Encounter_SW_Vesk`, 4), ambient through the city.

**Lore.** Vesk refused the Keeping four hundred years ago because it already paid the Tallyman, one
child in seven. Arkhmuth breathed on it. Its people never stopped standing where they were.

### `Enemy_KindledDuelist` — Lady Imra of the Twelfth Drop

**Silhouette.** A lean Kindled duelist in malachite half-plate, a long scale-edged sabre, scale along
the jaw and forearms, twelve gold beads at the cuff; she fights side-on, very upright.

**Attacks and telegraphs.**
- *Riposte*: if the player attacks into her guard she parries and counter-cuts; telegraph: her sabre
  held low and still (the guard stance), 1 s windows.
- *Lunge*: a long straight thrust; telegraph: she draws the sabre back to her ear, 0.6 s.
- *Ember feint*: her throat glows as if for an ember breath, then she lunges instead; the real breath
  (short cone) comes only after two feints; tell: a real breath plants her feet, a feint does not.
- *Three-cut string*: rising, falling, rising; telegraph: a step back first.

**Weaknesses.** She never blocks from the back-left (her sabre side is the right); her lunge leaves her
open for 1 s if dodged sideways. She will not attack a player who is drinking a potion (the Rite).

**Where.** The Ring of Glass (`POI_SunwoundRingOfGlass`), `Quest_SW_ImraDuel`.

**Lore.** The Sunwound's champion of the Rite of the Yield. She yields at 25% health (`needs: Yield`):
she kneels, lowers the sabre, and stays in the game as the Dragon-sworn trainer.

### `Enemy_GreatSlough` — The Great Slough

**Silhouette.** A 30 m dragon-shaped skin, hollow and translucent like old parchment held to a lamp,
lit from inside by Wound-light; empty eye-holes; limbs that lag behind the body as if worked by strings.
Along the spine run torn **seams**, where the skin split when Arkhmuth shed it, leaking white-gold light.

**Arena.** The Slough Hall in the Moltings (`POI_SunwoundGreatSlough`): a cavern 80 m long, 50 m wide,
30 m high; a crack in the far wall lets in a shaft of Wound-light; the floor is covered in drifts of shed
scale, knee-deep in three patches (slowing the player), and broken by two rock spines the Slough lies
draped over when the fight begins.

**Attacks and telegraphs.**
- *Collapse lunge*: the whole skin falls forward like a curtain over a 15 m strip; telegraph: it inflates
  with light and its head rises to the ceiling, 1 s.
- *Wing-buffet*: a skin wing slaps the floor on one side; telegraph: the wing fills like a sail, 0.8 s.
- *Tail drag*: the tail sweeps a low arc behind it; telegraph: the drifts of scale ripple toward the tail,
  0.7 s.
- *Scale-swarm*: patches of its skin flake off and quicken into three `Enemy_Slough`; telegraph: a patch
  rattles and darkens, 1.5 s. Once every 40 s.

**Phases.**
- *Phase 1 (100-50%)*: the moves above, slowly; it pauses after each lunge with its back lowered.
- *Phase 2 (50%)*: "it molts again". It collapses into a heap (3 s, invulnerable), then an inner layer
  stands up: 18 m, brighter, faster, seams wider. New moves: *light-gout* (light bursts from every seam
  in a ring; telegraph: the seams flare and a rising hum, 1.2 s; dodge outward or get behind a rock
  spine) and *triple snap* (three bites in a row, each 0.4 s apart after a 0.6 s head-pull).

**Weaknesses.** The seams: hits on the light-leaks deal double damage and heavy poise damage; they are
reachable when its back is lowered after a collapse lunge, along the flanks, and everywhere in phase 2
when the seams are wide. Breaking its poise folds it flat for 3 s. Fire does nothing; it is already
light.

**Where.** `Quest_SW_TrialOfTeeth`.

**Lore.** Arkhmuth's own skin, shed three hundred years ago and animated by his will: the Trial of Teeth
is fought against what he was. When it falls, his voice comes from the walls: "That was me, three
hundred years ago. I was slower then."

### `Enemy_ArkhmuthCrowned` — Arkhmuth, the Crowned Aspect

**Silhouette.** The God-King himself, about 160 m: in this fight only his head (14 m), neck and
forelimbs, then his forequarters, are on the ledge; the rest of him hangs down the Wound's wall. Burned
ivory scale with soot edges, white sun-blind eyes, tattered wings, the **Collar-Scar** glowing white-gold
round the base of his neck.

**Arena.** The Crown of Teeth (`POI_GildmawCrownOfTeeth`): a basalt ledge 120 m wide along the lip and
90 m deep, 40 m below the rim's crest on the Wound's face. 24 basalt columns 40 m tall and 5-7 m thick:
**14 lip columns** along the Wound edge with 6-8 m gaps between them, and **10 back columns** flanking the
Throat's mouth. The gaps between lip columns are open to the drop (falling is death). The Wound's light
comes from below and beyond the lip, so every lip column throws a long shadow inward across the ledge.
Floor of basalt inlaid with gilt rings; the central ring is where the audience is held and the fight
starts.

**Phases.** A **yield fight** (`needs: Yield`): his health bar shows a gold notch at 60%; reaching it
ends the fight.
- *Phase 1 (100-80%): from the lip.* He grips the lip with both forelimbs; his head rises through the gaps.
- *Phase 2 (80-60%): he comes up.* At 80% he hauls his forequarters onto the ledge (2 s, camera shake,
  invulnerable), filling the front third; the lip columns start to fall.

**Attacks and telegraphs (phase 1).**
- *Bite*: a lunge through one gap between two lip columns, 25 m deep onto the ledge. Telegraph: the head
  sinks below the lip, the two columns beside the gap shiver as his neck brushes them, and a gust of hot
  air blows from that gap, 1.2 s. Counter: leave the gap's line. After the bite his chin rests on the
  ledge for 2 s: the Collar-Scar is exposed.
- *Claw sweep*: a forelimb hooks over the lip and drags 40 m across the front of the ledge. Telegraph:
  talons grip the lip and gouge sparks, 1 s. Counter: dodge through it, or retreat behind the back
  columns.
- *Noon Breath* (signature): he sinks out of sight; the Wound's light swells; then a white-gold beam
  rises from below and sweeps across the ledge from one side to the other over 4 s. Every lip column's
  shadow stretches across the ledge and swings as the beam moves. **Standing in a column's shadow
  protects the player completely**; outside it, heavy damage and a burn. Telegraph: 2.5 s of swelling
  light, the music dropping to the drone, a deep intake of breath, the shadows lengthening. Counter:
  pick a column, stand in its shadow and move with it as it swings. Easy: wider shadows and 3.5 s of
  wind-up.
- *Wing-buffet* (once in phase 1): a wing rises over the lip and beats once; no damage, a strong push
  toward the back of the ledge. Telegraph: the wing's shadow covers the ledge, 1.5 s. Counter: brace
  (guard) or stand behind a back column.

**Attacks and telegraphs (phase 2).** Bite, claw sweep and Noon Breath continue, plus:
- *Tail lash*: the tail rises over the lip at one end and sweeps the whole front half of the ledge at
  waist height. Telegraph: the tail tip appears above the lip at one side for 1.5 s with a scale-rattle.
  Counter: dodge through it (it is one sweep), or be behind a back column. Each lash **breaks one lip
  column**: the shadows to hide in during Noon Breath run out.
- *Crown stamp*: a forelimb slams the ledge; a shockwave ring 20 m across. Telegraph: the forelimb lifts
  high and his head turns away, 1 s. Counter: dodge through the ring as it passes. After the stamp the
  Collar-Scar is exposed for 2 s.
- *Slough tide*: every 30 s four `Enemy_Slough` pour from his scales onto the ledge. Telegraph: his
  flank plates lift and rattle, 1 s. Counter: clear them before the next Noon Breath, or they cling.
- *Noon Breath, late*: with columns falling, the safest shadow left is **his own**: his body on the ledge
  throws a long shadow toward the Throat, and it moves when he does. "Stand in the shadow" is the
  Shadow candidate's lesson.

**Weaknesses.** **The Collar-Scar**, Belor's leash wound, at the base of his neck: hits there deal
triple damage and triple poise damage. It is exposed after a bite (2 s), after the crown stamp (2 s), and
for the last second of Noon Breath's wind-up in phase 2, when his neck arches over the lip. Breaking his
poise drops his chin onto the ledge for 4 s: the big punish window. Elsewhere his scale shrugs off most of
the damage; a player who never finds the Scar will not reach the notch.

**The yield.** At 60% health he stops, lowers his head to the ledge and laughs; the ledge shakes. Line:
"Enough. You have teeth. Go home, little lock. I will see you at the feast." The fight ends and counts as
the kill for `Quest_SW_KingsBite`. If the player dies, they respawn at the Shine Altar; the fight resets.

**Where.** The Crown of Teeth, only on the refusal path (`Quest_SW_Refusal` → `Quest_SW_KingsBite`).

**Lore.** Arkhmuth is a god and is not killed here (`cosmology.md`, section 10: true gods cannot easily
be killed); the Rite of the Yield is the Sunwound's way of answering a refusal with respect. **The
death-fight is the eclipse finale's**, if the player refused him: then the Wound's light dims with the
suns, Noon Breath fails, and he fights on the wing. That encounter is future content.

## Future bestiary directions (not committed this phase)

The reference art under `.sources/images/` (particularly `Inimigos/`, `Undead/`,
`Cenarios/`, and `Eventos/`) leans into a much wider dark-fantasy/steampunk
bestiary than the vertical slice needs: dragons (multiple color/material variants,
per `armadura_aurora.txt`'s dragon-scale/bone crafting materials), devas and other
angelic beings (echoing `Talent_Cle_InvokeDeva`), gnoll war-bands, sea monsters and
aquatic horrors, elemental and construct enemies, and larger "colossus/giant"-class
threats. None of this is scoped or specified further — it is noted purely as
direction for whoever plans the bestiary for `Continent_Duskmere` (undead-heavy,
per its stub summary) and `Continent_Kharsad` (desert Beastkin tribes and
forbidden-magic cultists, a natural expansion of `Enemy_Cultist_Warlock`'s
tradition) once those continents move past stub status. Ashveil, Thistlewind,
Tidemarch and the Sunwound now have designed bestiaries above; the Sunwound's
Brood and the Glass Drake are this document's first dragons.
