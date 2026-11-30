# Plan: four kingdoms across the oceans in Shadow Gods

How the four kingdoms designed in `GDD/world-map.md` and `GDD/continents/` (Ashveil, Thistlewind,
Tidemarch, the Sunwound) become playable. Written from a read of the code on 2026-11-30.

**Decisions taken on section 7's questions** (defaults; revisit if needed):
1. Co-op players may stand on different continents at once (architecture D).
2. World variants follow global world events: in co-op the first choice wins, and the HUD says so.
3. A minimal save game (P2-SAVE: PlayerState, world tags, killed spawn IDs as JSON in `Saved/`) joins
   Phase 2.
4. `integration` merges into main before Phase 0 starts.
5. Per-site budget target: 60 fps at 1280x720 on the development machine (RTX 4070 Ti SUPER, Ryzen 7
   2700), so a render thread of at most 12 ms on the review tour.
6. One-way closing (found by `gdd_to_csv.py` on Ashveil's Weighing): besides the symmetric
   `ExclusiveWithQuestIDs`, P0-B adds `ClosesQuestIDs`: completing the quest closes the listed
   quests, but completing those does not close it.

Abbreviations used below for paths:
- `REPO` = <repo> (branch main)
- `SG` = <repo>/Game/Source/ShadowGods
- `DATA` = <repo>/Game/Content/Data
- `SGDE` = <repo>/Game/Tools/shadow-god-design-engine
- `INT` = <integration worktree> (branch `integration`)

## 0. What I checked in the code, and what drives the plan

1. **The world is built at runtime into an empty map.** `REPO/Game/Content/Maps/Continent_01/Continent_01_P.umap` has no PlayerStart.
   - `UShadowGodsSliceWorldSubsystem::EnsureBuilt` builds the blockout on every machine.
   - Lighting and art (`FShadowGodsSliceArt`) are built on clients only.
   - `SpawnGameplayActors` and `SpawnGaleportActors` (NPCs, enemies, PlayerStart) run on the server only.
   - `AShadowGodsGameMode::ChoosePlayerStart` calls `EnsureBuilt`.
2. **Points of interest are one map** (`PointsOfInterest`), filled in `Initialize` from Valcrest constants and `ShadowGodsGaleport::GetPlan().Places`. The quest test checks every `ObjectiveLocationID` against it.
3. **Routes are hand-written** for the Vale, the barrow, the tower and Galeport, with the ferry as the only transfer (`GetRouteToLocation`).
4. **Moorings are a static list** in `UShadowGodsVoyageSubsystem::GetMoorings`. A voyage is `TeleportTo` plus `ClientSetCameraFade`. A ferry keeper with no ship travels immediately, without opening a menu.
5. **Quests** (`SG/Private/Quests/ShadowGodsQuestSubsystem.cpp`):
   - A quest activates only when all of its prerequisites are complete.
   - `NotifyTalkedTo` completes every active talk quest for an NPC, iterating over a snapshot. Once Choice exists, this would complete two exclusive quests on the same NPC: it must re-check the live state.
   - `TickLocationObjectives` uses `Dist2D`. That is wrong for Ballast's vertical shaft, where the Sump lies 300 m under the rim.
   - `GetTrackedQuest` returns the first active required quest in table order.
6. **Data.**
   - `UShadowGodsDataSubsystem::LoadTable` reads one CSV per table.
   - Every QuestID and world event must be a tag in `REPO/Game/Config/DefaultGameplayTags.ini`.
   - `DT_Quests.csv` has 40 rows today. The four documents add 199 rows, and `world-map.md` adds 4 more.
7. **Nothing persists.**
   - There is no save game, no seamless travel and no `CopyProperties`. The ability system component lives on the pawn.
   - `AShadowGodsGameState::WorldStateTags` lasts one session.
   - `UShadowGodsWorldTravelSubsystem::TravelToContinent` does a plain `ServerTravel`, and nothing calls it.
8. **Combat.**
   - Each enemy archetype is a class, with its attacks in `ShadowGodsNativeAbilities.h/.cpp`.
   - Death runs `UShadowGodsCoreAttributeSet::PostGameplayEffectExecute` → `HandleDeath` → `AShadowGodsGameMode::HandleEnemyKilled` → quest credit.
   - `AShadowGodsAIControllerBase::FindVisibleTarget` attacks any hostile `AShadowGodsCharacterBase`, so an escort on team `Players` will be attacked with no AI change.
9. **Single-file hot spots.**
   - Character looks are an if/else chain in `SG/Private/Art/ShadowGodsCharacterArtComponent.cpp`.
   - Personas are inline in `REPO/ControlPlane/src/services/db/index.ts`.
   - `generate_textures.py`, `generate_audio.py` and `SGDE/blueprint/*.json` are single files each.
10. **Art.**
    - Every `FShadowGodsSliceArt::Spawn` creates one `UProceduralMeshComponent` with one section per surface. That is where the ~2,300 sections on the render thread come from.
    - SGDE kit meshes load through `UShadowGodsArtSubsystem::GetStaticMesh`. On main (SM5), Nanite is off and its fallback meshes are drawn.
    - `INT` moves to DX12 SM6 with hardware ray-traced Lumen and virtual shadow maps.
11. **`INT` and main have diverged in the same files.** `integration` rewrites `BuildLighting` (spawns `AShadowGodsSkyDirector`), `ShadowGodsSliceArt*`, `ShadowGodsArtReviewDirector.cpp` and `AShadowGodsGameState` (clock, one `FShadowGodsWeatherState`). It lacks main's SGDE horizon (`BuildHorizon`). **The refactor must start after `integration` is merged into main**, or it conflicts in every file it touches.
12. **The autoplay bot is slice-specific.** It hard-codes Millhaven and Galeport for its shrine, trader and ferry, and stops at `bCompletedVerticalSlice`.
13. **I do not know today's build times or memory use.** The subsystem logs "blockout built (%d blocks) in %.2f s" and "dressed the slice (%d triangles) in %.2f s". P0-A records these as the baseline (done: see P0-A's status in 5.2; memory use is still unmeasured).

## 1. Architecture decision

| Criterion | A: one world, every continent built at start | B: one map per continent, `ServerTravel` | **D: one world, continents as sites far apart, each built lazily per machine and per layer** |
|---|---|---|---|
| Build time | Valcrest plus four capitals at load: several times today's time, on every client | One continent per load, plus the engine's map-load hitch | One continent per arrival, hidden under the voyage fade |
| Memory and render | All art resident: impossible at today's cost per section | One continent | One continent's art on a client; its art is released on leaving |
| Multiplayer | Players can be on different continents | **Everyone travels together.** Separate continents would need one server per continent plus persistence between servers | Players can be on different continents. Far actors are never relevant to a client (beyond net cull distance) |
| Persistence | Free | Needs seamless travel, `PlayerState::CopyProperties` (quest log, kill credits, moorings, inventory), re-applied race, class and talents on the new pawn, world tags and clock held in the GameInstance, and per-continent "already killed" lists (enemies come back on reload) | Free (same GameState and PlayerState) |
| Autoplay and tests | Unchanged model | Bot state is lost on travel; automation tests cannot easily cover `ServerTravel` | The bot keeps one session; tests can build any single site in a test world |
| Lighting and sky | One mood for every continent | Trivial: one per map | One client-side director that switches to the local site's profile during the fade |
| Ocean | Must hide the others | Per map | Per site: ocean, coast and panorama built with the site's art |
| Numeric risk | Coordinates far from the origin | None | Coordinates far from the origin (spike below) |

**Recommendation: D.** It keeps everything that works today (one GameState and PlayerState, the ferry-style teleport, a continuous bot session) and bounds cost to one continent per client.

**The refactor is the same under B.** Each continent becomes a self-contained site builder. If the spike fails, the fallback is B, built cheaply as `ServerTravel` to the same empty map with `?site=Continent_X`, without rewriting any continent.

How D works:
- **Placement.** Each continent is a site with an origin in a new `DT_Continents.SiteOrigin` column (UE axes: +X north, +Y east).

  | Site | Origin (km) |
  |---|---|
  | Valcrest | (0, 0), unchanged |
  | Ashveil | (+150, +150) |
  | Tidemarch | (+40, −250) |
  | Thistlewind | (−150, −150) |
  | Sunwound | (0, +280) |
  | Proving (tests only) | (−300, 0) |

  Sites are about 200 km apart, so 80 km panoramas never overlap, and no site is more than 300 km from the origin. All site geometry is authored in local coordinates and placed with an actor transform, so large numbers never go into float vertex buffers.
- **Layers.**
  - **Collision** is built on the server for every site visited, and on a client for its current site.
  - **Gameplay** (NPCs, encounters) is built on the server once, the first time a player is sent to the site. It is never torn down, because dead enemies stay dead.
  - **Lighting and art** are built only on a client whose local pawn is on the site, and released when it leaves.
- **Voyage handshake.**
  1. Server: `EnsureSiteBuilt(Dest, Gameplay)`.
  2. Server → client: `ClientPrepareSite(Dest, LandingID, Card)`. The client fades to black, shows the card ("The Ash Road. Twenty hours out of Galeport."), builds collision, lighting and art, and releases the old site's art.
  3. Client → server: `ServerSiteReady(Dest)`; the server teleports the pawn. A 20 s timeout teleports anyway. Respawning on a shrine on another site uses the same path.
- **Server CPU.** AI on sites with no players goes dormant: the subsystem turns ticking off for its enemies and controllers.
- **Sky.** There is still one `AShadowGodsSkyDirector`. It reads `Site->GetSky(ViewLocation)`, which gives:
  - a mood (Ballast's shaft uses the proposed `forge` mood, Hush `storm_eye`, Gildmaw `underlit`);
  - an hour offset;
  - a weather remap table (e.g. Ashveil turns Clear into Overcast with ash fall);
  - optional extra lights (the Wound's light from below the eastern horizon).

  The SkyAtmosphere's planet centre is moved under the site's origin (`PlanetCenterAtComponentTransform`). The replicated clock and weather stay global. The remap gives each site its own weather with no new replication.
- **Ocean.**
  - `AShadowGodsOceanActor` is a client-only water disc that follows the camera on a snapped grid, at the site's `SeaLevelZ`, with a new art-plugin material `M_SG_Ocean`. Each sea sets its own parameters: Grey Reach fog grey-green, Lantern Sea clear and glowing at night, Ashen Sea with an ash skin and pumice rafts, Gilt Deep with a gold glow at night.
  - Coastlines come from a new SGDE `coastline` generator.
  - Each site gets its own horizon from `mountain_panorama` extended with a sea level and open-sea bearings.
  - Valcrest is inland and does not change.
  - The voyage stays a fade with a card. A real-time crossing over the ocean is cut (see section 6).
- **Spike, a gate inside P0-A and P0-E.** At the Proving site (300 km out) check:
  - navmesh generation and pathing (Recast);
  - character movement and physics with no jitter;
  - virtual shadow maps and Lumen working;
  - the client's build time for the site under the fade.

  If Recast misbehaves, the fallback is to reduce the spacing to 100 km, which only changes the `SiteOrigin` values.

## 2. The refactor: from "the slice" to N continents

### 2.1 Class split (`SG/...`)

| Today | After |
|---|---|
| `UShadowGodsSliceWorldSubsystem` (1,904 lines) | Keeps its name and public API through Phases 0-1; bot, quests, game mode, voyages and tests use it. It becomes the **site host**: registry, global POI map, `GetSite(FName)`, `GetSiteAt(FVector)`, `GetSiteOfPoint(FName)`, `EnsureSiteBuilt(ContinentID, EShadowGodsSiteLayer)`, `ReleaseSiteArt`, route dispatch across sites, `GetNextWaypoint`, AI dormancy. About 500 lines. |
| `SpawnBlock/SpawnBox/SpawnRamp/SpawnWallSegment/SpawnCosmetic/GetColorMaterial` and `BlockoutActors` | `FShadowGodsBlockoutBuilder` (`Private/World/ShadowGodsBlockoutBuilder.h/.cpp`): one per site, applies the site frame, records its actors |
| `BuildGeometry/Terrain/Citadel/Town/Outskirts/Galeport`, `SpawnGameplayActors`, `SpawnGaleportActors`, namespace `ShadowGodsSliceRoutes`, `IsOpenCountry`, the point lights | `FShadowGodsSite_Valcrest` (`Private/World/Valcrest/ShadowGodsSite_Valcrest.cpp`). The code moves without changes. Valcrest's NPCs stay in code |
| `FShadowGodsSliceArt::Spawn/SpawnStaticMesh/MaterialFor/SpawnLight` | `FShadowGodsArtBuilderBase` (`Private/World/ShadowGodsArtBuilderBase.h/.cpp`), also used by the continents. `FShadowGodsSliceArt` becomes Valcrest's art builder |
| `ShadowGodsGaleport::FPlan` and its `GetRoute` | Unchanged for Galeport. A generic `FShadowGodsSitePlan` (`Public/World/ShadowGodsSitePlan.h`, `Private/World/ShadowGodsSitePlan.cpp`) covers the new capitals: nodes, edges (half-width, end heights), named nodes, places, NPC spots, transfers, buildings; `GetRoute` is Dijkstra plus a clear-line check |
| `ShadowGodsSliceLayout::GetAreaAt/IsStoneUnderfoot`, used by the audio components | `Site->GetAmbienceAt(Location)` returns an FName, and `Site->IsStoneUnderfoot` is added; Valcrest forwards to its existing layout code |
| `UShadowGodsVoyageSubsystem::GetMoorings` (static list) | Built from `Site->GetMoorings` plus `DT_Lanes`. Lane options, rank and key-item rules, the handshake |
| `UShadowGodsNavigationSystem::RegisterRuntimeBounds` (one box) | One box per site (`TMap<FName, FBox>`) |
| `ShadowGodsArtReviewDirector` shot list | Shots come from `Site->GetReviewShots`; `-SGArtReview=<filter>` builds the site a shot belongs to first |
| `FShadowGodsTestWorld(bool bBuildSlice)` | Adds `FShadowGodsTestWorld(FName SiteToBuild)` |

### 2.2 The per-continent builder interface (`SG/Public/World/ShadowGodsContinentSite.h`)

```cpp
enum class EShadowGodsSiteLayer : uint8 { Collision, Gameplay, Art };

struct FShadowGodsSiteContext { UWorld& World; FShadowGodsBlockoutBuilder& Blockout; const FTransform& Frame; };

class IShadowGodsContinentSite
{
public:
    virtual ~IShadowGodsContinentSite() = default;
    virtual FName GetContinentID() const = 0;
    virtual FBox  GetBounds() const = 0;                                   // world: nav bounds, GetSiteAt
    // Pure and cheap, every machine at Initialize (quest waypoints, tests):
    virtual void GetPointsOfInterest(TMap<FName, FVector>& Out) const = 0;
    virtual void GetMoorings(TArray<FShadowGodsMooring>& Out) const = 0;
    virtual void GetTransfers(TArray<FShadowGodsTransfer>& Out) const {} // lifts, canoes, local ferries
    virtual bool FindSpot(FName SpotID, FTransform& Out) const = 0;       // roster and encounter anchors
    // Layers:
    virtual void BuildCollision(FShadowGodsSiteContext& Context) = 0;
    virtual void SpawnGameplay(FShadowGodsSiteContext& Context);           // default: Roster.csv + Encounters.csv
    virtual int32 BuildArt(FShadowGodsSiteContext& Context, UShadowGodsArtSubsystem& Art) { return 0; }
    // Queries:
    virtual void GetRoute(const FVector& From, const FVector& Goal, TArray<FVector>& Out) const = 0;
    virtual FShadowGodsSiteSky GetSky(const FVector& View) const;          // mood, weather remap, hour offset, sea
    virtual FName GetAmbienceAt(const FVector& Location) const;
    virtual bool IsStoneUnderfoot(const FVector& Location) const;
    virtual void GetReviewShots(TArray<FShadowGodsReviewShot>& Out) const {}
};
// In each site's .cpp; no central list to edit:
static const FShadowGodsSiteRegistrar GAshveil(TEXT("Continent_Ashveil"), []{ return MakeUnique<FShadowGodsSite_Ashveil>(); });
```

Transfers are what the router and the bot treat like the ferry:

```cpp
struct FShadowGodsTransfer { FName FromLandingID, ToLandingID, KeeperID; enum class EKind : uint8 { Ferry, Lane, Lift } Kind; FName LaneID; };
```

Add a new value `EShadowGodsNpcRole::Transfer`, appended at the end of the enum. It covers Ballast's tier-lifts, Hush's canoes and Moonhythe's locks: a fade and a teleport with no charting.

### 2.3 Where content lives (code against data)

- **Code (per continent): anything derived from geometry.** The capital's `FShadowGodsSitePlan` (street, ledge and ramp graph, building footprints, spots), ground height, collision and art.
- **Data (per continent): everything an author tunes.**

```
DATA/Continents/<Name>/Quests.csv          (FST_QuestDefinition)
                       Items.csv, Shops.csv, Talents.csv, Classes.csv, UnlockConditions.csv
                       Roster.csv          (FST_NpcSpawn: QuestNpcID, DisplayName, NpcRole, ArtLook, ControlPlaneId,
                                            SpotID, ShopID, MooringID, FerryDestinationID, RespawnPointID,
                                            FallbackLines, RequiredWorldEvents, BlockedByWorldEvents)
                       Encounters.csv      (FST_EncounterSpawn: EncounterID, EnemyClass (soft class path),
                                            SpotID, Offset, Yaw, RequiredWorldEvents, BlockedByWorldEvents)
DATA/DT_Lanes.csv                          (FST_SkyLane: LaneID, DisplayName, FromLandingID, ToLandingID, PacketName,
                                            OpenedByQuestID, VoyageHours, MinVesselRank, KeyItemID, bPassage, VoyageCard)
REPO/Game/Config/Tags/<Name>.ini           (that continent's quest, event and UC tags)
REPO/ControlPlane/src/services/db/personas/<name>.ts
```

`LoadTable` loads `DATA/<Table>.csv` and then, in `DT_Continents` row order, `DATA/Continents/*/<Part>.csv` (new `DT_Continents.DataFolder` column). Rows are merged with `AddRow`, and a duplicate row name is reported as a problem. Quest order therefore becomes: Valcrest, world thread, Ashveil, Tidemarch, Thistlewind, Sunwound.

### 2.4 Naming

- **Short codes:** AV, TM, TW, SW, WM (already used in the GDD IDs).
- **Code:**
  - `FShadowGodsSite_<Continent>` in `Private/World/<Continent>/`.
  - Capital layout namespaces `ShadowGodsBallast`, `ShadowGodsMoonhythe`, `ShadowGodsHush`, `ShadowGodsGildmaw`, in `Public/World/<Continent>/ShadowGods<Capital>Layout.h`.
  - Enemies: `Public|Private/AI/Enemies/ShadowGodsEnemy_<Continent>.h/.cpp`.
  - Abilities: `Public|Private/Abilities/Enemies/ShadowGodsAbilities_<Continent>.h/.cpp`.
  - Looks: `Private/Art/Looks/ShadowGodsLooks_<Continent>.cpp`.
  - Tests: `Private/Tests/ShadowGods<Continent>Tests.cpp`, with names `ShadowGods.World.<Continent>.*`.
- **Art and SGDE:**
  - SGDE specs: `SGDE/specs/<continent>/`.
  - Blueprint fragments: `SGDE/blueprint/{regions,families,lighting}.d/<continent>.json`.
  - Kit meshes: `/ShadowGodsArt/Meshes/<Culture>/SM_<Piece>`.
- **Docs:** `REPO/Game/Docs/<capital>.md`, following `galeport.md`.
- **Rename:** an optional mechanical rename from `Slice` to `World` (`UShadowGodsWorldSubsystem`) comes only at the end of Phase 2, by one owner.

### 2.5 Keeping Valcrest unchanged while refactoring (P0-A commit sequence, each commit green)

1. Record the baseline on main after the `integration` merge:
   - blockout block count, triangle count and build seconds from the log;
   - NPC and enemy counts;
   - the `SGArtReview` default tour screenshots, with stat averages;
   - autoplay reports for `-difficulty=easy -autoplay=average -seed=1..3`, Warrior and Cleric.
2. Extract `FShadowGodsBlockoutBuilder` (no behaviour change).
3. Add the site interface and registry. Move Valcrest's code into `FShadowGodsSite_Valcrest` with an identity frame. The subsystem builds only Valcrest at startup and registers the POIs of every registered site.
4. Build moorings from the sites (same four, same order), dispatch routes through the sites, add the site hooks for ambience and footsteps.
5. Add `FShadowGodsSite_Proving`: a 200 m island 300 km out, with a landing and keeper, a shrine, one NPC, one encounter of 2 enemies and a route. It is the spike target, the voyage test bed and the template for continent agents.
6. Golden checks, which must hold after every commit:
   - **Unchanged tests:** all of them, including `SliceBuildsWithEveryEncounter`, `FallbackRoutesClearTheTown`, `GaleportRoutesClearTheCity`, `VoyagesNeedAShipAChartAndTheKeeper` and `FallbackRoutesRoundTheMasts`.
   - **New test `ShadowGods.World.ValcrestBuildUnchanged`:** block, NPC and enemy counts equal the recorded constants.
   - **Logs:** block and triangle counts are identical.
   - **Autoplay:** the same seeds still finish the slice.

## 3. Per-continent content pipeline

**Layout and routes.**
- Each capital gets an `FShadowGodsSitePlan` whose edges are what the bot walks:
  - Ballast: ledges, the Turn's spiral, and tier-lifts as `Lift` transfers;
  - Hush: ring causeways, coral bridges, the Hushway, and canoes as transfers;
  - Moonhythe: spoke streets, canal bridges, High Walks, the dyke crest and the Saltgate;
  - Gildmaw: terrace streets, Tribute Stair flights, cross-stairs and the Throat.
- The landing is the site's mooring. The keepers are `npc_ashveil_railmaster`, `npc_tidemarch_lockmaster`, `npc_thistlewind_quaymistress` and `npc_sunwound_scenter`.
- Outlying areas join the capital by a walkable road or by a `Transfer` fixture (rail car, canoe, ox-road).
- Test `ShadowGods.World.<C>.RoutesClearTheCapital`: every pair of the site's POIs gets a route; each leg passes a capsule sweep against the built collision (the same method as `GaleportRoutesClearTheCity`).
- Every quest location must use 3D proximity with a vertical tolerance (see P0-B), because of Ballast's tiers and Gildmaw's terraces.

**Art.** The SGDE work is Python, needs no UE build copy, and can start on day 1.
- New generator kinds in `SGDE/sgde/generators/`:
  - `arch_kit`: parametric bays, walls with openings (segmental, pointed, round and oval arches), corbels, parapets, stair flights, columns, domes and roofs;
  - `coastline`: shoreline polyline plus profile per segment (cliff, black beach, revetment or dyke, mangrove, sea stacks); site-space Nanite sectors pinned to the playable edge, like `inner.height_asl_m`;
  - a `sea` extension of `mountain_panorama`: sea level, open-sea bearings, island sectors;
  - optional `sdf_creature` for three hero monsters (Foreman's Hand, Great Slough, Arkhmuth's head, neck and forelimbs).
- Culture kits, as specs per continent taken from the GDD tables:
  - **Ashveil:** tier facade bay, gallery ledge with corbels, Turn ramp module, lift cage, telescoping bridge, pressure tower, guild sign-weight, scale-pan sign, Nail and chain-loop, chain anchor, Slagside shanty, rail and ore car.
  - **Thistlewind:** coral pod-house lobes, ring causeway, coral bridge, Hushway span, lantern-spire, Echo Well, mooring pillar, stilt-house, market raft, outrigger canoe, spirit-post.
  - **Tidemarch:** bow-house, smock pump-mill, Mooring Mill, revetment segment, humpback bridge, High Walk, mitre lock gate, tithe-carrack hull.
  - **Sunwound:** Kept house, Gold Wall panel, battered retaining wall, tooth column, vault door, cloud-well, mooring tower, Kindled lattice screen, Tribute Stair flight.
- Blueprint fragments: the `regions.json` entries already written in each GDD document, plus new families (e.g. `Stone_AshveilBasalt`, `Ground_AshFall`, `Glow_Veinglass`) and moods (`forge`, `storm_eye`, `underlit`).
- The C++ art builder `FShadowGodsArt_<C> : FShadowGodsArtBuilderBase` places kit pieces as instanced static meshes and generates only the unique pieces (the Nail, the Choir-Spire, the Tallyhouse, the Crown of Teeth).
- **Rule:** every kit mesh needs a procedural or blockout fallback. The art plugin lives outside the repository, and headless runs have no art.
- **Proposed per-site budget**, set from P0-F's measurements: render thread ≤ 12 ms on the review tour, ≤ 1,000 draw sections after batching, ≤ 40 shadowless and ≤ 4 shadowed dynamic lights.

**NPCs, looks and personas.**
- About 16 named NPCs per capital, plus fixtures.
- Each is a `Roster.csv` row; its `FallbackLines` are the GDD's quoted lines.
- `ArtLook` resolves through a look registry (P0-C) filled by `ShadowGodsLooks_<C>.cpp`. Dwarves and elves differ through `Look.Scale` and outfits.
- Arkhmuth is not a mannequin: he needs a bespoke boss art actor (see the cut list).
- Personas: copy the GDD persona blocks (`BALLAST_SETTING`, etc.) into `personas/<c>.ts`; they are seeded with `INSERT OR IGNORE` as today.

**Quests.**
- One part file per continent (above). A new `REPO/Game/Tools/gdd_to_csv.py` turns the GDD's markdown quest tables into CSV rows: it parses prerequisites, rewards ("600 XP, 200 g, 1 TP, `Talent_…`, `Event_…`") and restrictions, and maps `needs: Choice` and `needs: AnyOf` to the new columns.
- Rows that need Escort or Timer go in with the GDD's own fallback (e.g. "The Soup Rail" as a KillEncounter) and are switched over once P1-F lands.
- Each part has its own `Config/Tags/<C>.ini`.
- `REPO/Game/Tools/validate_data.py` lets data agents check headers, duplicates, cross-references, symmetric exclusions and tags without a UE build.

**Enemies.**
- Seven archetypes per continent (bestiary), in `ShadowGodsEnemy_<C>.cpp`, with attacks in `ShadowGodsAbilities_<C>.cpp`, following `ShadowGodsEnemy_Galeport.cpp`'s pattern.
- Encounters are `Encounters.csv` rows.
- Stats must be tuned for level bands 7-11 (Ashveil, Tidemarch), 10-14 (Thistlewind) and 14-18 (Sunwound).

**Shops.** `Shops.csv` uses `DT_Shop_Starting`'s schema plus `RequiredWorldEvent` (P0-C). New gear uses the generic `EquipStats` (P0-C) rather than one native GameplayEffect class per item.

**Music and ambience.**
- A per-continent module in `REPO/Game/Tools/audio/kingdoms/<c>.py`: music sets `Music_<C>_Explore/Combat/Boss` and beds `Amb_<Zone>`.
- `UShadowGodsMusicDirector` asks the site for the bed and the music set.
- One audio agent, working sequentially across the four continents, is cheaper than four.
- Cut: the Nail drone as a world-state audio parameter.

## 4. The nine features: build order and smallest correct version

**Build order:**
1. LevelCap20
2. AnyOf
3. Choice
4. Yield
5. NewEffect, core part
6. WorldVariant, core part
7. ContinentVoyage
8. Escort
9. Timer
10. WorldVariant, extended part
11. NewEffect, advanced part

Why this order:
- Steps 1-6 are small, and their data columns must exist before about 200 rows are written.
- Step 7 is the large one and depends on the site refactor.
- Escort and Timer are coupled (the Saltwives' Crossing uses both), and every GDD escort has a fallback.
- The extended WorldVariant and NewEffect parts are mostly cross-continent polish.

1. **LevelCap20** (P0-B).
   - Change: `UShadowGodsProgressionSubsystem::MaxCharacterLevel` from 10 to 20. `ShadowGods.Progression.ExperienceCurve` already loops to the maximum; extend it to check that level 20 needs 19,000 XP.
   - To check: talent point and stat growth per level, and the HUD's XP bar.
2. **AnyOf** (P0-B).
   - New column `AnyPrerequisiteQuestIDs` (TArray<FName>).
   - `RefreshActivation`: all of `PrerequisiteQuestIDs`, and at least one of the "any" list if it is not empty.
   - Test: `ShadowGods.Quests.AnyOfActivatesOnFirst`.
3. **Choice** (P0-B).
   - New column `ExclusiveWithQuestIDs`.
   - New state `EShadowGodsQuestState::Closed`, appended at the end of the enum.
   - `CompleteQuest` closes every quest in either direction of the exclusion.
   - `RefreshActivation` and `GetTrackedQuest` skip Closed quests. `HasCompletedRequiredQuests` counts Closed as satisfied (`Quest_SW_Sworn` and `Quest_SW_Refusal` are both required).
   - Fix `NotifyTalkedTo` so it re-reads the live state inside the loop.
   - Bot: the option `-AutoPlayChoose=<QuestID,…>`; by default it takes the first quest in table order.
   - Tests: `ShadowGods.Quests.ChoiceClosesTheOthers`, and `ShadowGods.Data.ExclusiveQuestsAreSymmetric` in both the automation tests and the validator.
   - Multiplayer: Choice is per player, but the world events it sets are global, so the first player's choice wins the world variant (e.g. who becomes monarch). Document it.
4. **Yield** (P0-C).
   - Enemy: `float YieldHealthFraction` (0 = never), `FText YieldLine`, new native tag `State_Yielded`.
   - In `UShadowGodsCoreAttributeSet::PostGameplayEffectExecute`, when an enemy with a fraction above 0 drops to or below it: clamp Health to the fraction and call `AShadowGodsEnemyCharacterBase::HandleYield(Source)`. It:
     - sets the tag;
     - sets Team to Neutral, so `IsHostileTo` is false for the AI and the bot;
     - stops the AI and broadcasts the line;
     - calls `GameMode->HandleEnemyKilled`, so experience and the `KillEnemyType` credit follow the existing path;
     - walks the enemy home.
   - `ResetEncounterState` leaves yielded enemies alone. A player death resets the fight as today.
   - HUD: a gold notch on the boss bar (optional).
   - Test: `ShadowGods.Combat.YieldStopsAndCredits`.
5. **NewEffect, core** (P0-C).
   - **Generic equip stats.** A new item column `EquipStats` (e.g. `"AttackPower=6;Defense=1"`) drives a single `UGE_Item_Stats` effect through SetByCaller. The equip code in `ShadowGodsPlayerCharacter.cpp` builds the spec and sets the magnitudes.
   - **Generic consumables.** Columns `UseEffect` (Heal, Restore, Buff, HealOverTime), `UseStats` and `UseDurationSeconds`, with `UGE_Consumable_Buff` and `UGE_HealOverTime`. A third quick slot ("use selected consumable") plus a key to cycle it, through a new `UGA_UseConsumable`.
   - Tests: `ShadowGods.Items.GenericEquipStatsApply`, `ShadowGods.Items.TimedConsumableExpires`.
6. **WorldVariant, core** (P0-A for the roster, P0-C for shops).
   - `AShadowGodsGameState` gains `OnWorldStateTagsChanged`: broadcast on the server in `SetWorldStateTag`, and on clients through an `OnRep`.
   - **A variant is an alternate roster or encounter row** with `RequiredWorldEvents` and `BlockedByWorldEvents` (e.g. "Nim Without" against "Nim Hearth", Osk against `Encounter_AV_ShiftCaller`).
   - The server spawns every row and shows or hides each by its tags (hidden, no collision, no interaction). `FindNpcByQuestId` picks the visible row.
   - Shop rows get `RequiredWorldEvent`.
   - Art keeps using the existing `UShadowGodsWorldEventToggleComponent`.
   - Variants key only on **global world events**, never on one player's quest state.
   - Test: `ShadowGods.World.VariantRowsFollowWorldEvents`.
7. **ContinentVoyage** (P0-E). Built on the architecture in section 1.
   - `DT_Lanes.csv` holds the lane data.
   - `FShadowGodsVesselInfo` gains `ClassRank`: Petrel 0, Tern 1, Kittiwake 2, Cormorant 3, Skua 4, Albatross 5. Named ships take their class's rank.
   - `GetOptions` lists:
     - passages ("Passage to Ballast aboard the Cinder Swift") once `OpenedByQuestID` is complete;
     - own-ship lines when the flagship's rank is at least `MinVesselRank`, or the player carries the lane's `KeyItemID`, and the destination is charted.
   - A keeper with more than one option always opens the menu.
   - New in Galeport: Lanesmaster Imre Dask (`npc_galeport_lanesmaster`, landing `POI_GaleportLanes`).
   - The world-thread rows `Quest_WM_KingsLetters` and `Quest_WM_LongLanes` are added now; `FourthLetter` and `FourCrowns` wait for Phase 2.
   - **Quest tracking across sites:**
     - `GetTrackedQuest` prefers quests whose location is on the player's current site;
     - `GetNextWaypoint(From, Goal)` returns the first hop (a local POI, or the keeper of the next transfer), for both the HUD and the bot.
   - **Respawn across sites** goes through the handshake. Arriving on a continent sets `RespawnPointID` to that continent's `DT_Continents.DefaultRespawnID`.
   - **Dev preset `-SGStartAt=<ContinentID>`** (exec `SGStartAt`, not in shipping builds):
     - force-completes the required chain up to that continent's opener;
     - sets the band's level and gold;
     - performs the voyage.
   - **Bot option `-AutoPlayGoal=<QuestID>`:** the run finishes when that quest completes. `REPO/Game/Tools/run_playtests.py` gains `--start-at` and `--goal`.
   - **Tests:**
     - `ShadowGods.World.LanesNeedQuestShipOrKey`;
     - `ShadowGods.World.CrossSiteVoyageBuildsDestination`: the Proving site's gameplay is built once, the traveller arrives and charts the landing, and the respawn point moves;
     - `ShadowGods.World.CrossSiteRoutesUseTransfers`: Millhaven → ferry → Grand Pier → Lanesmaster → Proving landing.
   - **Runs:**
     - autoplay `-SGStartAt=Continent_Proving` completes a test quest on the island;
     - dedicated server plus two autoplay clients on different sites, both finishing.
8. **Escort** (P1-F).
   - New `EShadowGodsQuestObjectiveType::EscortNpc`: the target is the escorted NPC's ID, and `ObjectiveLocationID` is the destination.
   - New `AShadowGodsEscortCharacter` (subclass of `AShadowGodsCharacterBase`, team `Players`, so the AI already attacks it), driven by `AShadowGodsEscortController`:
     - it waits until a player whose escort quest is active talks to it;
     - it follows `Site->GetRoute` at walking speed and pauses when no escorting player is within 15 m;
     - reaching the destination completes the quest for every player within the shared credit radius;
     - if it dies, the quest resets to Active with progress 0, the NPC respawns at its start after 10 s, and the player talks to it again.
   - Bot: talk to it, then stay within 6 m and fight off threats.
   - Tests: `ShadowGods.Quests.EscortCompletesAtDestination`, `ShadowGods.Quests.EscortResetsWhenKilled`, plus an autoplay run of an escort quest on the Proving site.
9. **Timer** (P1-F).
   - New column `ObjectiveTimeLimitSeconds`. `FShadowGodsQuestProgress` gains a replicated `DeadlineServerSeconds`.
   - The deadline starts at activation, or when the escort starts for `EscortNpc`.
   - `TickLocationObjectives` (renamed `TickObjectives`) resets expired quests the same way escorts reset.
   - The HUD shows a countdown.
   - The 8-minute variant with `Event_TM_OrreryMended` comes through the extended WorldVariant part (a time scale per event).
   - Test: `ShadowGods.Quests.TimerResetsOnExpiry`.
10. **WorldVariant, extended** (P1-V).
    - New tables: `ShopModifiers.csv` (ShopID, RequiredWorldEvent, PriceScalePercent, ItemType filter) and `QuestTextVariants.csv` (QuestID, RequiredWorldEvent, CompletionText). Valcrest's Kept refugees use alternate roster rows.
    - Tests: price scale applied, variant completion text picked.
11. **NewEffect, advanced** (P1-X).
    - Resistance attributes (`FireResistance`, `MagicResistance`) in `UShadowGodsCoreAttributeSet`, read by `ExecCalc_Damage` from damage-type tags.
    - Then, cut-able one by one: perfect-block reflect (`Talent_Shared_ArbitersDue`), the slowing aura, the lightning arc proc, writ marks, the Hoard's 10% due, mana regeneration in Wound-light.

## 5. Phased work breakdown

### 5.1 Hot spots and owners

| Shared file(s) | Owner, in sequence | Everyone else |
|---|---|---|
| `SG/.../ShadowGodsSliceWorldSubsystem.*`, `ShadowGodsSliceArt.*`, `ShadowGodsNavigationSystem.*`, `ShadowGodsArtReviewDirector.cpp`, `ShadowGodsMusicDirector.cpp`, `ShadowGodsCharacterAudioComponent.cpp`, `ShadowGodsTestWorld.h` | P0-A → P0-F (art base only) → P2-I | Register sites; never edit these |
| `ShadowGodsQuestTypes.h`, `ShadowGodsQuestSubsystem.*`, `ShadowGodsDataSubsystem.*`, `ShadowGodsContinentTypes.h`, `ShadowGodsProgressionSubsystem.h`, `ShadowGodsDataTests.cpp` | P0-B → P0-E → P1-F → P1-V | Data parts only |
| `ShadowGodsEnemyCharacterBase.*`, `ShadowGodsCoreAttributeSet.cpp`, `ShadowGodsNativeEffects.*`, `ShadowGodsNativeAbilities.*`, `ShadowGodsItemTypes.h`, `ShadowGodsPlayerCharacter.cpp`, `ShadowGodsVendorComponent.cpp`, `ShadowGodsCharacterArtComponent.cpp`, `ShadowGodsGameplayTags.*` | P0-C → P1-X | Per-continent ability, look and enemy files |
| `ShadowGodsVoyageSubsystem.*`, `ShadowGodsNPCActor.*`, `ShadowGodsPlayerController.*`, `ShadowGodsGameMode.cpp`, `ShadowGodsVessels.*`, `ShadowGodsAutoPlayComponent.*`, `ShadowGodsHUD.cpp`, `run_playtests.py` | P0-E → P1-F (bot escort behaviour, timer on the HUD) | Nobody |
| `ShadowGodsSkyDirector.*`, `ShadowGodsWorldClock.*`, the weather part of `ShadowGodsGameState.*` | P1-S (after P0-A's delegate change) | Sites return `FShadowGodsSiteSky` |
| `ShadowGods.Build.cs` | P0-F only (MeshDescription modules) | — |
| `DT_Quests.csv`, `DT_Continents.csv`, `DT_Items.csv`, `DT_Shop_Starting.csv` headers | P0-B for quests and continents; P0-C for items and shops (headers land in their **first** commit) | Continent `Continents/<C>/*.csv` |
| `ControlPlane/src/services/db/index.ts`, `generate_textures.py`, `generate_audio.py`, `SGDE/sgde/blueprint.py` | P0-D (splits into per-continent modules) | Their own module or fragment |
| `REPO/Game/Tools/art/import_art.py` | P1-S (`M_SG_Ocean`) | — |

Running the SGDE import (`build_art.bat`) starts a UE editor process. **It counts against the limit of about 3 concurrent UE processes.**

### 5.2 Packages

Sizes: S < 300 lines, M 300-1,000, L 1,000-3,000, XL > 3,000. "Build" means the package needs one of the UE build copies.

- **P−1, merge (you).** Merge `integration` into main, then record the baseline from 2.5, step 1. Nothing else starts before this.
- **P0-A, world sites (build).**
  - Goal: 2.1, 2.2 and 2.5, the roster and encounter spawner with variant gating, per-site nav bounds and AI dormancy, the site hooks for audio and review shots, the Proving site, and the spike for coordinates far from the origin.
  - Owns the first hot-spot row, plus new `ShadowGodsContinentSite.h`, `ShadowGodsSitePlan.*`, `ShadowGodsBlockoutBuilder.*`, `ShadowGodsRosterTypes.h`, `ShadowGodsRosterSpawner.cpp`, `Valcrest/ShadowGodsSite_Valcrest.cpp`, `Proving/ShadowGodsSite_Proving.cpp`, `ShadowGodsArtBuilderBase.*`, and `ShadowGodsGameState.*` (the delegate only).
  - Acceptance:
    - golden checks;
    - `ShadowGods.World.SitesRegisterWithoutCollisions` (POI and mooring IDs unique; each site's POIs inside its bounds);
    - `ShadowGods.World.ProvingBuildsFarOut` (navmesh path found at 300 km; capsule placement clear);
    - a rendered review shot of the Proving site;
    - client build time of the Proving site logged.
  - Size: L.
  - **Status (2026-11-30): done** on its branch, in the 2.5 sequence (baseline test, blockout
    builder, Valcrest as a site, dispatch, art base, roster and encounters with variants, AI
    dormancy, the Proving). Baseline recorded on main and unchanged after every commit: headless
    blockout 2,035 blocks (2,037 with the eclipse), 76 hill chunks, 20 NPCs, 31 enemies, 39 points
    of interest; with the art plugin 1,232 blocks and 3,654,063 triangles (art 4.1-4.4 s, blockout
    0.5-0.7 s). Autoplay (Easy, average, seed 1, Warrior) identical before and after: completed in
    324.7 s, 0 deaths, level 7. The spike passed at 300 km (navmesh path, AI walk, physics, VSM and
    Lumen; client build of the Proving 0.016 s); the one failure is the sky dome, a 200 km sphere
    round the origin, which P1-S must move with the site. Numbers in
    `vertical-slice-level-blockout.md`, "Sites". Proving's rows live in `DT_Roster.csv` and
    `DT_Encounters.csv` until P0-B's parts loader moves them to `Continents/Proving/`; its landing
    is not yet a mooring (P0-E, with the lanes).
- **P0-B, quests and data (build).**
  - Goal: data parts loading, `Config/Tags`, the new `DT_Continents` columns and rows (all four continents plus Proving), `DT_Lanes.csv`, the new quest columns (`ExclusiveWithQuestIDs`, `AnyPrerequisiteQuestIDs`, `ObjectiveTimeLimitSeconds`; `EscortNpc` enum value reserved), Choice, AnyOf, LevelCap20, 3D `ReachLocation` (`|dz| < 400 cm`), `validate_data.py`.
  - Owns the second hot-spot row, `DATA/DT_Quests.csv`, `DATA/DT_Continents.csv`, `DATA/DT_Lanes.csv`, the `DATA/Continents/*` skeleton with headers, `REPO/Game/Config/Tags/*.ini` skeletons, `REPO/Game/Tools/validate_data.py`, `Docs/data-import-guide.md`, and new `Tests/ShadowGodsQuestFeatureTests.cpp`.
  - Acceptance: the tests in section 4 (items 1-3); `ShadowGods.Data.QuestPartsMergeInContinentOrder`; `ShadowGods.Data.EveryQuestAndEventIsATag`; the validator passes on the current data; slice autoplay unchanged.
  - To verify first: that `Config/Tags/*.ini` files are picked up in this engine version.
  - Size: M.
- **P0-C, combat, items and looks (build).**
  - Goal: Yield; the core NewEffect part; shop `RequiredWorldEvent`; the look registry (move `FLook` and its enums to a new `SG/Public/Art/ShadowGodsCharacterLook.h`, add `ShadowGodsLooks::Register`).
  - Owns the third hot-spot row, plus the `DT_Items.csv` and `DT_Shop_Starting.csv` headers.
  - Acceptance: the tests in section 4 (items 4-5); `ShadowGods.Art.LookRegistryResolves` (every existing archetype still resolves); `ShadowGods.Data.CrossReferencesExist` extended to `EquipStats`; slice autoplay unchanged.
  - Size: M.
- **P0-D, tooling split (no build).**
  - Goal: the splits in the last rows of 5.1, plus `gdd_to_csv.py`.
  - Acceptance: SGDE unit tests pass; ControlPlane `npm test` passes and the seeded NPCs are unchanged; `generate_audio.py --selftest`; `gdd_to_csv.py` on Ashveil yields 50 rows that pass the validator once P0-B lands.
  - Size: S-M.
- **P0-E, ContinentVoyage (build; after P0-A and P0-B are merged).**
  - Goal: section 4, item 7; the generalised bot (role-based shrine and potion vendor on the current site, transfers, 3D proximity, Choice policy, goal quest); the HUD voyage card and cross-site waypoint; the `Transfer` role.
  - Owns the fourth hot-spot row, plus `DATA/Continents/WorldThread/*`.
  - Acceptance: the tests and runs in section 4, item 7.
  - Size: L.
- **P0-F, render-thread performance (build; after P0-A).**
  - Goal: `FShadowGodsMeshBuilder::CommitStatic`, which turns builder output into a runtime `UStaticMesh` (`BuildFromMeshDescriptions`, fast build), and `FShadowGodsArtBatcher`, which merges builder output per material in roughly 50 m cells. Use them for Valcrest's static art; moving parts stay procedural meshes.
  - Owns `SG/Public|Private/Art/ShadowGodsMeshBuilder.*`, new `ShadowGodsArtBatcher.*`, the art base's `Spawn`, and `ShadowGods.Build.cs`.
  - Acceptance:
    - on the review tour (stat averages from `INT`), render-thread time at most 50% of the baseline;
    - triangle count within 1%;
    - shots visually equivalent;
    - the art build no more than 20% slower;
    - an agreed per-site budget written into `Docs/art-pipeline.md`.
  - To verify in the spike: runtime static mesh build works in your `-game` runs and with hardware ray tracing.
  - Size: M.
- **P1-K0, SGDE generators (no build; can start in Phase 0).** `arch_kit`, `coastline`, the panorama `sea` extension and, optionally, `sdf_creature`. Acceptance: unit tests including determinism, and preview sheets. Size: L.
- **P1-S, sky per site and ocean (build; after P0-A and the merge).**
  - Goal: `FShadowGodsSiteSky`, the director's per-site profile, moving the planet centre, the weather remap, hour offset, extra lights, `AShadowGodsOceanActor`, `M_SG_Ocean`, and the moods in `SGDE/blueprint/lighting.d/`.
  - Owns the sky hot-spot row, new `ShadowGodsOceanActor.*`, and `import_art.py`.
  - Acceptance: `ShadowGods.World.SkyProfilePerSite`; review shots `proving_ocean_{dawn,noon,night}`; no change to Valcrest's shots.
  - Size: M-L.
- **Per continent `<C>` ∈ {AV, TM, TW, SW}: four packages.**
  - **`<C>-D`, data (no build).** Quests, items, shops, talents, classes and unlock conditions CSVs; `Roster.csv`; `Encounters.csv`; `Tags/<C>.ini`; `personas/<c>.ts`; `Docs/<capital>.md`. Acceptance: the validator; `ShadowGods.Data.*` once merged. Size: M.
  - **`<C>-K`, kit (no build, plus one art import).** Culture specs, the panorama and coastline specs, blueprint fragments, texture families. Acceptance: SGDE previews reviewed; import succeeds. Size: M-L.
  - **`<C>-G`, gameplay site (build).**
    - Covers: `FShadowGodsSite_<C>`, the capital plan, ground and collision, POIs, the mooring and transfers, enemies and abilities, looks, tests, review shots on the blockout.
    - Owns only `World/<C>/`, `ShadowGodsEnemy_<C>.*`, `ShadowGodsAbilities_<C>.*`, `ShadowGodsLooks_<C>.cpp`, `ShadowGods<C>Tests.cpp`.
    - Acceptance:
      - `ShadowGods.World.<C>.BuildsWithEveryEncounter` (the `SliceBuildsWithEveryEncounter` checks per site: roster placed, encounter counts equal to their KillEncounter quests, KillEnemyType targets exist, NPCs clear of walls, every waypoint on the site);
      - `ShadowGods.World.<C>.RoutesClearTheCapital`;
      - autoplay `-SGStartAt=Continent_<C> -AutoPlayGoal=<last main quest> -difficulty=easy`, seeds 1-3, Warrior and Cleric, all finishing;
      - one completionist run (`bDoOptionalQuests`) with no stuck reports.
    - The last main quests are `Quest_AV_Weighing`, `Quest_TM_TheClause`, `Quest_TW_NinthVoice` and `Quest_SW_KingsBite`, or `Quest_SW_Sworn` with `-AutoPlayChoose`.
    - Size: L.
  - **`<C>-A`, art (build; after `<C>-G`, P0-F, P1-S and `<C>-K`).** `FShadowGodsArt_<C>`. Acceptance: `-SGArtReview=<capital>`: about 8-12 shots from the GDD's arrival beats, within the per-site budget; client build of the site within 5 s. Size: XL.
- **P1-F, Escort and Timer (build).** Section 4, items 8-9; the GDD's fallback rows then switch to `EscortNpc` (data agents). Size: M-L.
- **P1-V, WorldVariant extended (build).** Section 4, item 10, plus the cross-continent consequence rows. Size: M.
- **P1-X, NewEffect advanced (build).** Section 4, item 11, one effect at a time. Size: M.
- **P1-B, Arkhmuth (build, optional).**
  - Boss art actor: head, neck and forelimbs over the lip, the column shadows for Noon Breath (trace from the Wound light).
  - Needs Yield and `sdf_creature`.
  - Size: L.
- **P1-AU, audio (no build).** Four kingdom modules. Size: M.
- **P2-I, integration (build, one owner).**
  - The rest of the world thread (`Quest_WM_FourthLetter`, `Quest_WM_FourCrowns` with AnyOf).
  - Cross-continent events (`Event_AV_ShacklesEmbargoed` → Tidemarch, `Event_SW_UnkeptFreed` → Galeport and Millhaven).
  - A balance pass with full-campaign autoplay (`-AutoPlayGoal=Quest_WM_FourCrowns`, novice, average and skilled).
  - A performance pass, docs, and the optional rename.
  - Size: L.

### 5.3 Build-slot schedule (3 slots; copy 4 is yours for verifying merges)

| Wave | Slot 1 | Slot 2 | Slot 3 | No build (parallel) |
|---|---|---|---|---|
| 0.1 | P0-A | P0-B | P0-C | P0-D, P1-K0, persona copying, `gdd_to_csv` drafts |
| 0.2 | P0-E | P0-F | P1-S | AV-D, TM-D, AV-K, TM-K, P1-AU |
| 1.1 | AV-G → AV-A | TM-G → TM-A | P1-F → P1-X | TW-D, SW-D, TW-K, SW-K |
| 1.2 | TW-G → TW-A | SW-G → SW-A | P1-V → P1-B | Audio, docs |
| 2 | P2-I | Fixes | Fixes | Balance tables |

- The continents' `-G` packages can start before P0-E merges. Before then, `-SGStartAt` only teleports; the voyage arrives with P0-E.
- Ashveil and Tidemarch go first because they are band I and open first. The Sunwound opens last.
- Merge order inside a wave: the package that owns a hot spot merges before anyone who rebases on it.

## 6. Risks and where to cut

| Risk | Mitigation |
|---|---|
| **Scope.** 203 quest rows (5× today's 40), about 64 NPCs, 28 enemy archetypes, about 50 items, 4 promotions: roughly four slices of content | The tiered cut below; data agents in parallel with no build; `gdd_to_csv.py` |
| **Render thread** (30-40 ms today with about 2,300 procedural sections) | P0-F gates all continent art; only one site's art per client; kits as instanced static meshes; a per-site budget in every `<C>-A` acceptance |
| Coordinates far from the origin (navmesh, physics, shadows at 300 km) | The P0-A spike at the farthest site; the fallback is smaller spacing, or B with the same site builders |
| Hitch while a site builds on arrival | Hidden under the fade with a card; 5 s budget; if over, spread the art build across frames (the builder already works in chunks) |
| Merge conflicts | The 5.1 ownership; registrars and data parts instead of central lists |
| Bot in vertical and water capitals | 3D proximity, transfers, route tests per capital |
| Co-op choices change the world for everyone | Global world events; documented as "first one wins" |
| **No save game.** A campaign through five continents is many hours in one session | `-SGStartAt` covers testing. I recommend a follow-up P2-SAVE (PlayerState, world tags, killed spawn IDs as JSON in `Saved/`) before anyone plays the whole campaign |
| The art plugin is outside the repository | Every kit mesh has a fallback; headless tests never need art |
| Unknowns I could not measure | Today's build seconds and memory, and the render cost per section on SM6 with Lumen (`INT`): P0-A and P0-F measure them first |

**Cut plan for a playable first version of all four kingdoms.**

- **Tier A (ship):**
  - each capital, its landing, and the 2-3 areas the main thread needs;
  - the full main thread;
  - every side storyline whose rows use the existing objective types plus Choice, AnyOf and Yield (all in Phase 0), with fallbacks for Escort and Timer;
  - every named NPC, with authored lines and a persona;
  - 4-5 enemy archetypes per continent (bosses and the main-thread regulars);
  - shops with generic-stat gear.
- **Areas to keep:**
  - **Ashveil:** Ballast (rim, Bellows, Guild and Hearth tiers, Sump), Slagside with its slag channels, one cave set for the Lungs (Vent Halls, Bleeding Gallery, Deep Vein, collapsed gallery), the Bench Forge.
  - **Tidemarch:** Moonhythe (dyke, Tide Hall, locks, Tallyhouse, Low Town, Almanac), Saltgrave, Sallowmere and the Flats.
  - **Thistlewind:** Hush (rings, Hushway, Choir-Spire, Lowtide, Stormward Quay, Gate-spire), the Sleepers' Shoal, the Drowned Choir and its dream-side arena.
  - **Sunwound:** Gildmaw (Supplicants' Ledge, Tribute Stair, terraces, Tithe-Market, Gilt Court, Throat, Crown of Teeth), the Moltings, the Cloud-Wells and Scorch road.
- **Set-pieces made static in v1:** the Counterpoise docked at the Guild Tier (lifts as transfers), the Pan without tilt, Moonhythe without moon-tides, canoes as transfers.
- **Tier B (next):**
  - real escorts and timers;
  - the remaining outlying areas and the storylines that live there: candidates are Ashveil's Ashfields and Pumice Quay, the Glass Sands, Vesk, the Eyries and the Unkept Hills (check each against its storyline before cutting);
  - the remaining archetypes;
  - the four promotions and the Dragon-sworn talents (they need the advanced NewEffect part);
  - the full Arkhmuth boss art (in Tier A he can be a scaled stand-in at the lip).
- **Tier C (polish):**
  - the extended WorldVariant part and the cross-continent consequences (`Quest_WM_FourCrowns` still ships in A, through AnyOf);
  - moving set-pieces (Counterpoise ride, telescoping bridges, tides);
  - the Nail's drone parameter, bioluminescent nights, the dream-side colour inversion;
  - a real-time voyage scene;
  - dragons flying overhead.

## 7. Questions for you

1. Should co-op players be able to stand on different continents at once? D allows it; B forbids it.
2. Do you accept the global "first choice wins" rule for world variants in co-op?
3. Can P2-SAVE (a minimal save) join the plan? Without it, a full campaign cannot survive a crash.
4. When will `integration` merge into main? Phase 0 is blocked until it does.
5. What render-thread target and hardware should the per-site budget use? P0-F proposes numbers from its measurements.

### Critical Files for Implementation
- <repo>/Game/Source/ShadowGods/Private/World/ShadowGodsSliceWorldSubsystem.cpp
- <repo>/Game/Source/ShadowGods/Private/World/ShadowGodsVoyageSubsystem.cpp
- <repo>/Game/Source/ShadowGods/Private/Quests/ShadowGodsQuestSubsystem.cpp
- <repo>/Game/Source/ShadowGods/Private/Data/ShadowGodsDataSubsystem.cpp
- <repo>/Game/Source/ShadowGods/Private/Testing/ShadowGodsAutoPlayComponent.cpp
