# Vertical-slice level blockout: Emberfall Vale

The playable region is built **at runtime** into the empty
`Content/Maps/Continent_01/Continent_01_P.umap`, from engine basic shapes: it is the site
`FShadowGodsSite_Valcrest` (`Source/ShadowGods/Private/World/Valcrest/ShadowGodsSite_Valcrest.cpp`),
which `UShadowGodsSliceWorldSubsystem` builds at startup (see "Sites" below). It runs on any game
world without a `PlayerStart`, so it needs no hand-built level and plays the same in the editor
(Play), standalone (`-game`), and on a dedicated server. Pass `-NoShadowGodsSlice` to disable it.
See `GDD/continents/continent-01-valcrest.md` for the narrative this blockout expresses.

## Sites

The world holds every continent as a **site** far from the others, each built lazily per machine
and per layer (`Docs/kingdoms-implementation-plan.md`, sections 1 and 2):

- `IShadowGodsContinentSite` (`Public/World/ShadowGodsContinentSite.h`) is one site: its frame
  (origin), bounds, points of interest, moorings, transfers and spots, its layers (collision,
  gameplay, lights and art), its routes, ambience, footsteps and review shots. A site registers
  itself from its own `.cpp` with a `FShadowGodsSiteRegistrar`; there is no central list.
- `UShadowGodsSliceWorldSubsystem` keeps its name and API and is the site host: it registers every
  site's points of interest at `Initialize` (each belongs to one site), builds Valcrest whole at
  startup, builds other sites on demand (`EnsureSiteBuilt(ContinentID, Layer)`; `ReleaseSiteArt`
  takes a site's look away again), dispatches routes, ambience and footsteps to the site a
  location lies on (`GetSiteAt`), and gives each site its own navigation bounds.
- `FShadowGodsBlockoutBuilder` places a site's blocks and collision meshes in the site's own space
  through its frame; `FShadowGodsArtBuilderBase` does the same for its art (`FShadowGodsSliceArt`
  is Valcrest's).
- NPCs and enemies of the new sites are data: rows of `Content/Data/DT_Roster.csv` and
  `DT_Encounters.csv` (`FST_NpcSpawn`, `FST_EncounterSpawn` in `Public/World/ShadowGodsRosterTypes.h`)
  anchored on a site's spots. A row with `RequiredWorldEvents` or `BlockedByWorldEvents` is a world
  variant: the server spawns every row, and each machine shows or hides it
  (`UShadowGodsWorldVariantComponent`) when `AShadowGodsGameState::OnWorldStateTagsChanged` fires.
  Valcrest's NPCs stay in code.
- **AI dormancy:** on the server, a site's characters sleep (no ticks, AI paused) once no player
  has been on the site for 10 s, and wake as soon as one arrives.
- **The Proving** (`Private/World/Proving/ShadowGodsSite_Proving.cpp`) is a 200 m test island
  300 km south of Valcrest: a landing on a deck with its keeper (whose ferry goes back to
  Millhaven's mast), a shrine in a walled court, the Warden by an obelisk, and an encounter of two
  wights. It is the spike for coordinates far from the origin, the voyage test bed and the
  template for the continents: its routes come from an `FShadowGodsSitePlan` (corridors, areas and
  blockers, Dijkstra plus clear lines), its people from `DT_Roster.csv`, its look from an art
  builder on `FShadowGodsArtBuilderBase`, and its review shots are `-SGArtReview=proving`.

Tests: `ShadowGods.World.ValcrestBuildUnchanged` (Valcrest's blocks, NPCs, enemies and points of
interest equal the counts recorded before the refactor), `SitesRegisterWithoutCollisions`,
`RosterTablesLoad`, `VariantRowsFollowWorldEvents`, `EmptySitesSleep`, `ProvingBuildsFarOut` and
`Proving.RoutesClearTheIsland` (`Private/Tests/ShadowGodsSiteTests.cpp`).

**Far from the origin** (development builds): `-SGSiteSpike` builds the Proving in a live game,
waits for the runtime navmesh, walks a character along it with an AI controller and drops a crate,
on the Proving and at Valcrest's start for the control, and logs `Site spike:` lines;
`-SGSiteSpikeExit` quits when done, and `-SGProvingKm=<km>` moves the island. Headless:
`-game -nullrhi -benchmark -fps=30 -skipmenu -SGSiteSpike -SGSiteSpikeExit`. Rendered:
`-SGArtReview=proving`. Measured on 2026-11-30, 300 km out:

| | Proving (300 km) | Valcrest (origin) |
|---|---|---|
| Navmesh path (runtime, dynamic) | found 17 s of game time after the bounds were added: 6 points, 174.8 m for 169.3 m straight | found: 2 points, 76.1 m |
| AI walk | arrived, 173.4 m in 38.7 s, height spread 0.00 cm, 431-450 cm/s | arrived, 74.6 m in 16.7 s, 0.00 cm, 450 cm/s |
| Crate dropped 2 m | rests 50.00 cm above the floor (its half height), speed 0 | 49.99 cm, speed 0 |
| Build on a client | collision 18 blocks + art 13,276 triangles: 0.016 s | (startup) |
| Rendering | virtual shadow maps and Lumen correct; the sky dome (a 200 km sphere round the origin) does not cover the view there: the director must follow the site (P1-S) | correct |

Recast keeps one tile pool for both boxes (10,659 tiles, 988 cm each); the Proving's tile index is
(30364, -12), well inside int32. A goal on an NPC's spot is unreachable by navmesh queries (its
capsule cuts a hole): route to the spot beside it.

## Layout (about 540 x 540 m, walled)

+X is north, +Y is east. The origin is the centre of Millhaven's citadel, where the roads meet.
Each encounter keeps its own size; the land between them, the town and the wilderness grew.

```text
                                [Duskwatch Tower - 2 Cultist Warlocks on a raised platform]
                                              |  north road (ramp from the south)
[Player Start] -- west road -- [west gate] [square][citadel on its crag] [east gate] -- east road --
                                     Millhaven, walled                    [Thornhollow Wood: 2 Wights,
                                              |  south road                Beastkin Alpha in a clearing]
                                [Sunken Field: 3 Wights among graves]
                                              |
                                [Ashgrave Barrow: antechamber (2 Wights), side chamber (Cultist),
                                 burial hall (Barrow Warden)]
```

| Point of interest | Location (cm) | Contents |
|---|---|---|
| `POI_PlayerStart` | (0, -11500) | The only `PlayerStart`, on the western road facing the town's west gate |
| `POI_Millhaven` | (0, -3900) | The square before the citadel's stair, at the end of the western main street |
| `POI_Herald` | (-760, -3350) | `npc_eric_herald` - quest giver, LLM-voiced through the Control Plane |
| `POI_Trader` | (1750, -3550) | `Shop_Vale_General` vendor (potions first), at the trader's stall |
| `POI_MillhavenShrine` | (-1450, -4300) | Checkpoint: rest to heal, refill potions, set the respawn point |
| `POI_SunkenField` | (-12500, 0) | `Encounter_SunkenField` |
| `POI_Thornhollow` / `POI_ThornhollowClearing` | (0, 14000) / (0, 20700) | `Encounter_Thornhollow`; the east road runs through the wood to the clearing |
| `POI_Duskwatch` / `POI_DuskwatchTop` | (16400, 0) / (18000, 0, 500) | `Encounter_Duskwatch` (side quest) |
| `POI_AshgraveEntrance` / `POI_AshgraveHall` | (-16600, 0) / (-19000, 0) | `Encounter_AshgraveBarrow`; roofless, single doorways |
| `POI_FerryVale` | by the mooring mast at (9300, -2900) | The ferry's Vale landing; `npc_ferry_vale` takes players up to Galeport |
| `POI_Galeport*`, `POI_Overlook*` | Greyspire's summit, centre (17500, -16500), 95 m up | Galeport's places, people and encounters - see `galeport.md` |

**The ground** is level wherever people walk - the town and its surroundings, the four roads and
the encounter grounds - and rolls into hills of up to about 13 m between them, rising into the
Vale's wooded sides towards the boundary (a saddle where the western road comes in).
`ShadowGodsSliceLayout::GetGroundHeight` defines it for every machine; the blockout gives the hills
collision as procedural-mesh chunks (so the navmesh covers them), and the art layer's terrain,
trees and props follow the same function.

**Millhaven** is a walled market town about 150 m across. A sixteen-sided wall with round towers
has a gatehouse on each road. Inside, four main streets run from the gates to the street round
the citadel's crag, and a ring street, lanes and a lane along the wall divide the town into
districts. `ShadowGodsSliceTown` fits rows of houses along every street frontage (deterministic,
about 120 buildings), after the square's guildhall and tavern and the chapel. The square has the
trader's stall and three more, the fountain and the shrine.

**The citadel** stands on a crag 7 m high in the middle: a curtain wall 20 m square with round
corner towers and a gatehouse facing west. A grand stair climbs from the square to the terrace
before the sealed gate; terrace and stair can be walked, while the walls and towers are solid and
nothing inside them can be reached.

**Agents without a navmesh** (a network client's autoplay bot) follow `GetRouteToLocation`, which
hands Valcrest's routes to `FShadowGodsSite_Valcrest::GetRoute`. Its
waypoints go through the gate on the nearest road, along the main streets and round the crag on
the street about it; legs across the square that would clip a stall, a cart, the fountain or the
shrine go by its open middle, and outside the town legs that would cross it go round it. The bot
replans every couple of seconds, so a route recomputed from any point on the way must lead on:
waypoints the agent has already passed are dropped. `ShadowGods.World.FallbackRoutesClearTheTown`
sweeps the routes against the blockout and walks them the way the bot does, replanning as it goes.

Static geometry and lights are spawned on every machine (they don't replicate); enemies, NPCs and
the player start are spawned only by the server and replicate. The navmesh is generated at runtime
for the walled area (`UShadowGodsNavigationSystem`, one box per site).

## Moving to an authored level

When art direction is decided, build the real level in the editor (File > New Level > "Open
World"), keeping the encounter IDs (`Encounter_*`), NPC quest IDs (`npc_*`) and enemy classes.
Adding a `PlayerStart` switches the runtime builder off for that map. Quest waypoints and respawn
points currently come from the builder's point-of-interest table, so an authored map also needs
an equivalent (for example, tagged target-point actors read by the same subsystem).
