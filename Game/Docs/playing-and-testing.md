# Playing and testing the vertical slice

## Play it

- **In the editor:** open `ShadowGods.uproject` (it starts on `Continent_01_P`) and press Play.
  The start menu asks for a difficulty, a class and a race (number keys).
- **Standalone:** `"<UE_5.8>\Engine\Binaries\Win64\UnrealEditor.exe" "<path>\Game\ShadowGods.uproject" -game -windowed -ResX=1600 -ResY=900`.
  Skip the menu with `-skipmenu -difficulty=easy -class=Class_Warrior -race=Race_Human`.

| Input | Action |
|---|---|
| WASD / mouse | Move / camera |
| Left mouse | Attack (class light attack; costs stamina, has a short wind-up) |
| Right mouse (hold) | Block (every class) - frontal hits cost stamina instead of most of the health; a shield blocks best, a buckler less, a weapon or staff least. Raise it just before a hit for a perfect block (no damage); an empty stamina bar means a guard break |
| Left Shift (tap) | Dodge roll - brief invulnerability, costs stamina |
| Left Shift (hold) | Sprint - 1.6x speed, drains stamina while moving; any action ends it |
| F | Drink a healing potion (takes a moment; a stagger interrupts it) |
| G | Drink a stamina tonic (refills stamina; sold by the trader) |
| E | Talk / trade / rest at the shrine / take the ferry or sail (voyage menu: number keys) |
| Q, R, 1, 2 | Class abilities (Ability1-4) as talents unlock them |
| Middle mouse | Lock on to the nearest enemy in view |
| T | Talent menu (spend points from levels and quests) |
| Space | Jump |

**Goal:** speak with Eric's Herald in Millhaven, put down the dead on the Sunken Field, hunt the
Beastkin Alpha in Thornhollow Wood, destroy the Barrow Warden in Ashgrave Barrow, then return to
the Herald. The audience ends the slice (completion screen with time, deaths and level).
Duskwatch Tower is an optional side quest; Clerics also get the Trial of Faith.

**Galeport:** after the Herald, the ferry master at the mooring mast outside Millhaven's north
gate takes you up the Greyspire to Galeport, the sky-harbour. It has twelve side storylines (its
mayor, the harbour, the pirates of the Black Gannet), and the ferry brings you back down. Pick the
**Sailor** (cutlass and alchemical pistol) to follow the Sailors' Guild's chain there and be
promoted to **Captain**. See `galeport.md`.

**Ships:** the shipbroker at Galeport's shipyard sells airships, one of each class (the frigate
and the galleon to Captains only; Captains pay a quarter less), and a Captain's first command is
a ship. Your best ship moors at a berth on Galeport's piers, where every player sees it. With a
ship, talking to a ferry master or a dockhand opens the **voyage menu**: `[1]` takes the ferry
where one runs, the other numbers sail your ship to any mooring you have found (the Grand Pier,
Hob's mast below Millhaven, the masts by Duskwatch and by Ashgrave Barrow). Walk up to a mooring,
or talk to its keeper, to find it.

**Reading enemies:** a raised, glowing weapon and a red "!" over the head mean an attack is
winding up - dodge, block, or step out of reach before it lands. A yellow body means staggered
(free hits). Dying returns you to the shrine with full health and potions; the enemies that were
fighting you also recover (Souls-like reset); anything you killed stays dead.

## Difficulty

| | Easy | Normal | Hard |
|---|---|---|---|
| Enemy health | x0.7 | x1 | x1.25 |
| Enemy damage | x0.5 | x1 | x1.25 |
| Enemy poise damage | x0.6 | x1 | x1.2 |
| Telegraph (wind-up) time | x1.4 | x1 | x0.9 |
| Punish window after enemy attacks | x1.4 | x1 | x0.9 |
| Enemies attacking you at once | 1 | 2 | 3 |
| Free potions at the shrine / on respawn | 5 | 3 | 3 |
| Perfect-block window | 0.35 s | 0.25 s | 0.2 s |
| Potion heal | 50% | 40% | 35% |
| Experience | x1.5 | x1 | x1 |

Source: `Source/ShadowGods/Private/Core/ShadowGodsDifficulty.cpp`. The automation test
`ShadowGods.Difficulty.EasyIsEasierThanNormalIsEasierThanHard` keeps every knob ordered.

## Autoplay: a simulated player

`UShadowGodsAutoPlayComponent` plays the slice end to end through the **same inputs a human
uses** (movement input, `PressAbilityInput`, interact, lock-on): it follows the HUD's tracked
quest, paths with the navmesh, fights whatever engages it, shops for potions, rests, and spends
talent points. It is a model of a player, not an aimbot:

| Profile | Reaction time | Reads a telegraph | Badly timed | Greed | Heal discipline |
|---|---|---|---|---|---|
| masher | 0.60 s +/- 0.15 | 15% | 50% | 60% | 20% |
| novice | 0.45 s +/- 0.12 | 55% | 35% | 35% | 40% |
| average | 0.33 s +/- 0.08 | 75% | 20% | 20% | 70% |
| skilled | 0.25 s +/- 0.05 | 92% | 8% | 5% | 90% |

It also *learns* each enemy move's timing: the first time it sees an attack it dodges on
reaction (too early against slow swings, as real first-timers do), afterwards it waits for the
swing.

Run one game by hand:

```text
UnrealEditor-Cmd.exe <path>\ShadowGods.uproject /Game/Maps/Continent_01/Continent_01_P -game -nullrhi -benchmark -fps=30
    -difficulty=easy -autoplay=average -class=Class_Warrior -seed=1 -AutoPlayReport=myrun
```

`-benchmark -fps=30` runs a fixed 30 fps timestep as fast as the CPU allows (a 10-minute
playthrough simulates in about 30 seconds). The JSON report lands in `Saved/AutoPlay/myrun.json`:
result (`completed` / `timeout` / `stuck`), deaths and what caused them, damage taken per enemy
type, potions, level, quest completion times, blocks (attempted, landed, perfect, guard breaks),
seconds spent sprinting, every dialogue line the HUD showed (`dialogue`) and an event log. The bot
sprints on long trips out of combat, and blocks more readily with a shield than with a weapon. `-AutoPlayDialogueWait=<seconds>` makes the bot wait at an NPC that's composing an
LLM-voiced reply (real time), like a player reading it. To watch it play, use
`UnrealEditor.exe ... -game -windowed` instead of `-nullrhi`; add `-AutoPlayScreenshotEvery=5` for
periodic screenshots in `Saved/Screenshots`. In an interactive session, the console command
`SGAutoPlay average` hands your character to the bot.

Batch runs and a summary table: `python Tools/run_playtests.py --engine <UE_5.8 root> --difficulty easy normal --profile novice average --class Class_Warrior Class_Cleric --seeds 1 2 3`.

## Automated tests

`Tools\run_tests.bat <UE_5.8 root>` runs every `ShadowGods.*` automation test headless (also
available in the editor under Tools > Session Frontend > Automation):

- `ShadowGods.Data.*` - every CSV loads without problems, class paths resolve, array cells import
  every entry, cross references (talents, prerequisites, unlock conditions, quests, items, tags)
  exist, every class starts with an attack.
- `ShadowGods.Combat.*` - damage formula and floor, difficulty multiplier, blocking / guard break
  / attacks from behind, guard tiers per class, perfect blocks, sprint speed and stamina, i-frames,
  stagger, death and revive, team hostility.
- `ShadowGods.Enemies.*`, `ShadowGods.Progression.*`, `ShadowGods.Quests.*`,
  `ShadowGods.World.*` - archetype stats and AI-usable attacks, character creation and talent
  purchase rules, the XP curve, the main quest chain to the ending, the Sailor's promotion to
  Captain (and kills counting for quests opened later, and the Wren's Lantern), the runtime slice
  build (Galeport's people and encounters too, every mooring's keeper) and its fallback routes
  through Millhaven and Galeport and round the mooring masts, the berths' clearance, and voyages
  (ship, chart and keeper's reach; the ferry unchanged without a ship).
- `ShadowGods.Items.*` - buying ships (gold, one of each, Captains-only classes, the Captain's
  price), the flagship and the berths' assignment. `ShadowGods.Data.VesselsResolve` checks the
  ship catalogue against the CSVs.

## Multiplayer smoke test (dedicated server + autoplay client)

With a launcher engine the dedicated server runs from the editor binary (see
`control-plane-integration.md`):

```text
UnrealEditor-Cmd.exe <path>\ShadowGods.uproject /Game/Maps/Continent_01/Continent_01_P -server -difficulty=easy -log
UnrealEditor-Cmd.exe <path>\ShadowGods.uproject 127.0.0.1 -game -nullrhi -autoplay=average -AutoPlayReport=mpclient
```

Don't use `-benchmark` here: server and client must both run in real time. The client gets the
start menu from the server (class options on the client command line aren't sent at login), and
the bot answers it with the number keys like a player. `-class=`/`-race=` on the client command
line choose (default Human Warrior). This exercises every client-to-server path the slice has:
movement, predicted abilities, interaction, the shop, talents, quest and message replication,
death and respawn. A Sailor client that becomes a Captain also exercises the voyage menu (the bot
picks the ferry from it) and the replicated chart of moorings.

To include the LLM-voiced NPC dialogue in this test, with agents standing in for the model, see
`agent-npc-test-mode.md`.

## Packaging a standalone build

Verified on UE 5.8.2 (Development, Win64):

```text
<UE_5.8>\Engine\Build\BatchFiles\Build.bat ShadowGods Win64 Development -Project="<path>\ShadowGods.uproject"
<UE_5.8>\Engine\Build\BatchFiles\RunUAT.bat BuildCookRun -project="<path>\ShadowGods.uproject" -noP4 -platform=Win64
    -clientconfig=Development -nocompileeditor -cook -stage -pak -archive -archivedirectory="<output folder>"
```

(`-build` instead of the separate `Build.bat` step also works, unless an editor with Live Coding
is open.) The result is `<output folder>\Windows\ShadowGods.exe` (about 0.9 GB); the CSVs are
staged into the pak, and the packaged game accepts the same switches as above (`-difficulty=`,
`-autoplay=`, `-skipmenu`, ...).

## Art review

With the ShadowGodsArt plugin mounted (`art-pipeline.md`), `-SGArtReview` lines up every class,
race and enemy, flies a camera through the slice's locations, saves screenshots to
`Saved/Screenshots/<platform>/artreview_*.png`, logs the average frame time, and quits:

```text
UnrealEditor.exe <path>\ShadowGods.uproject -game -windowed -ResX=1280 -ResY=720 -skipmenu -SGArtReview
```

`-SGArtReview=<filter>` keeps only the shots whose names contain the filter: `galeport` (the
summit city, its piers, landmarks, the cliffs from the Vale, the ferry mast, and the Sailor,
Captain and Galeport enemies on its square), `town`, `castle`, `horizon`, `death`...
`berths` and `masts` show the players' berths and the Vale's two new mooring masts. Nobody owns a
ship in a review, so fill the berths with `-SGBerthPreview=<ItemID,...>` (four IDs, berth order),
e.g. `-SGArtReview=berths -SGBerthPreview=Vessel_Albatross,Vessel_Skua,Vessel_Petrel,Vessel_WrensLantern`.
A ship's kit mesh is used once the art plugin has it; until then the log says which stand-in
was drawn.

## Sound

With the ShadowGodsArt plugin built with its sounds (`art-pipeline.md`, "Audio"), the game has
music that follows the fight (exploration, combat, boss), ambience by area, and sounds for
footsteps, swings, hits, blocks, creatures, spells, stingers and menus. Volumes are console
variables: `sg.Audio.MusicVolume` (default 0.75), `sg.Audio.AmbienceVolume` (0.8),
`sg.Audio.EffectsVolume` (1) and `sg.Audio.InterfaceVolume` (0.8).

- `-SGAudioLog` logs every sound the game triggers (`[Audio] play Swing_Light at ...`), also in
  `-nullrhi -nosound` autoplay runs, so a headless playthrough shows whether sounds fire when they
  should.
- `-SGAudioCapture=<seconds>` (rendered, with sound) records the game's whole audio output from
  three seconds in to `Saved/AudioCaptures/<-SGAudioCaptureName, default capture>.wav`, for
  checking the mix: loudness over time, clipping, music against effects.

## Debug console commands (development builds)

`SGCompleteQuest <QuestID>`, `SGGiveXP <n>`, `SGTeleport <POI_*>`, `SGDifficulty easy|normal|hard`,
`SGGod` (invulnerable), `SGAutoPlay <profile>`.
