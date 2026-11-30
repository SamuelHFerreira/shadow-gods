# Data, content and first-run setup

The vertical slice runs straight from a fresh clone: there is **no editor import step**. This
guide explains where each piece of content comes from and how to replace the code-built
defaults with editor assets later.

Requirements: Unreal Engine 5.8 (set in `ShadowGods.uproject`) and Visual Studio 2022 with the
"Desktop development with C++" and "Game development with C++" workloads, a Windows 11 SDK and the
.NET Framework 4.8 SDK (Unreal Build Tool needs it).

## 1. First compile

1. Right-click `ShadowGods.uproject` > "Generate Visual Studio project files", open the `.sln`,
   build `Development Editor`. Or from a command prompt:
   `<UE_5.8>\Engine\Build\BatchFiles\Build.bat ShadowGodsEditor Win64 Development -Project="<path>\ShadowGods.uproject"`.
2. Only the `ShadowGodsEditor` and `ShadowGods` (Game) targets build with a launcher-installed
   engine. `ShadowGodsServer` needs a source-built engine; until then, run a dedicated server from
   the editor binary - see `control-plane-integration.md`.
3. Open the project. `Continent_01_P` loads (empty in the editor - see section 4); press Play.

## 2. DataTables: the CSVs are the source of truth

`UShadowGodsDataSubsystem` loads every table at startup. For each table it uses the imported
asset `/Game/Data/<Name>` if one exists, otherwise it builds the table at runtime from
`Content/Data/<Name>.csv`. Packaged builds stage the CSVs (`DirectoriesToAlwaysStageAsUFS` in
`Config/DefaultGame.ini`).

| CSV | Row struct |
|---|---|
| `DT_Races.csv` | `FST_RaceDefinition` |
| `DT_Classes.csv` | `FST_ClassDefinition` |
| `DT_Talents.csv` | `FST_TalentDefinition` |
| `DT_UnlockConditions.csv` | `FST_UnlockCondition` |
| `DT_Items.csv` | `FST_ItemDefinition` |
| `DT_Shop_Starting.csv` | `FST_ShopEntry` |
| `DT_Continents.csv` | `FST_ContinentDefinition` |
| `DT_Quests.csv` | `FST_QuestDefinition` |

CSV rules that are easy to get wrong (the `ShadowGods.Data.*` automation tests catch all of them):

- **Array cells must be in parentheses**: `(Talent_War_ShieldBlock)`, `(A,B)`. A bare value imports
  as an *empty* array without any error - this silently disabled every talent prerequisite before
  it was fixed.
- Class columns (`GrantedAbilityClass`, `StartingAttributesEffect`, ...) take a class path:
  `/Script/ShadowGods.GA_War_HeavySlash` for a native class, or a Blueprint's generated class path.
- Every `QuestID` and every quest/world-event `TargetID` must be a registered gameplay tag in
  `Config/DefaultGameplayTags.ini`.

If you prefer editing tables in the DataTable editor, import a CSV into `Content/Data/` with the
same name and row struct; the asset then wins over the CSV. Use the DataTable editor's
"Reimport" after editing the CSV rather than deleting and recreating the asset.

### Quest rows from the GDD (`Tools/gdd_to_csv.py`)

The continent documents in `GDD/continents/` (and `GDD/world-map.md`) write their quests as
markdown tables in `DT_Quests.csv`'s order. `Tools/gdd_to_csv.py` turns them into CSV rows with
`DT_Quests.csv`'s exact header (standard library only, no build needed):

```text
python3 Game/Tools/gdd_to_csv.py GDD/continents/continent-03-ashveil.md \
    --new-columns --out Game/Content/Data/Continents/Ashveil/Quests.csv
```

- Rows are written in document order; tables under a "Main thread" or "world thread" heading get
  `bOptional=False`, every other table `True` (`--main-sections` changes the pattern).
- Prerequisites and class restrictions become array cells (`(A,B)`). Rewards ("600 XP, 200 g, 1 TP,
  `Talent_...`, `Event_...`", "`Item_X` x3", "`Class_X`") fill the reward columns,
  `RewardClassID` and `CompletionWorldEventID`. A quoted completion line loses its quote marks,
  and markdown emphasis and backticks are removed.
- `needs: Choice` becomes `ExclusiveWithQuestIDs` (symmetric), from a cell's "excludes `Quest_X`"
  or from the notes under a table: quest IDs named there, "the last two rows", or the rows that
  share their prerequisites. `needs: AnyOf` ("`A` or `B`") becomes `AnyPrerequisiteQuestIDs`.
  Both columns arrive with P0-B, so they are written only with `--new-columns` or once the header
  has them. Without them, exclusions are dropped with a warning and AnyOf rows are dropped with an
  error, since with no prerequisite they would be active from the start.
- `needs: Escort` and `needs: Timer` rows are already written in the GDD's fallback form (an
  existing objective type), so they are converted as written and listed in the report for P1-F.
- The report on stderr lists the choice groups it found and how, the AnyOf rows, the fallback
  rows, and every problem. A row with a cell it cannot read (an unknown objective type, reward
  text it cannot parse, a duplicate QuestID) is dropped and the exit status is 1; `--strict` also
  fails on warnings. Review the inferred choice groups before committing a part.
- Tests: `python3 -m unittest discover -s Game/Tools -p "test_gdd_to_csv.py"`.

## 3. Effects and abilities are native classes

Every effect and ability the CSVs reference is a C++ class with its tuning in the constructor, so
nothing has to be authored as a Blueprint:

- `Source/ShadowGods/Public/Abilities/ShadowGodsNativeEffects.h` - damage (routes through
  `UExecCalc_Damage`), heal, per-class starting attributes, race modifiers, auras, beastform, the
  Beastkin's second phase, passive talents.
- `Source/ShadowGods/Public/Abilities/ShadowGodsNativeAbilities.h` - one class per talent
  (`GA_War_HeavySlash`, `GA_Cle_LayOnHands`, ...), every enemy attack, and `GA_DrinkPotion`.

To replace one with a Blueprint (for animation montages, VFX, sounds): create a Blueprint child of
the native class, adjust it, and point the CSV cell at the Blueprint's class path. Everything
else keeps working.

## 4. The level is built at runtime

`Content/Maps/Continent_01/Continent_01_P.umap` is deliberately empty. When a game world has no
`PlayerStart`, `UShadowGodsSliceWorldSubsystem` builds the Emberfall Vale blockout into it at
runtime from engine basic shapes - see `vertical-slice-level-blockout.md` for the layout. The map
was created with `Tools/create_slice_map.py`; re-run that script if it is ever deleted.

The navmesh is generated at runtime too: `UShadowGodsNavigationSystem` (set as the project's
navigation system class in `Config/DefaultEngine.ini`) registers the slice's walled area as
navigable bounds, and `RecastNavMesh` uses dynamic runtime generation.

An authored level replaces the runtime one automatically: place a `PlayerStart` (plus a
`NavMeshBoundsVolume`) in a map and the builder stays out of the way. Quest waypoints and respawn
points are named points of interest (`UShadowGodsSliceWorldSubsystem::POI_*`); an authored map
will need an equivalent registry.

## 5. Characters, enemies and AI

- `AShadowGodsGameMode` spawns `AShadowGodsPlayerCharacter` and builds placeholder visuals from
  engine shapes. Point `DefaultPawnClass` at a Blueprint child once a skeletal mesh exists.
- Enemy archetypes (`AShadowGodsEnemy_Undead`, `_Beastkin`, `_CultistCaster`, `_BarrowWarden`)
  define their stats (`BaseStats`) and movesets (`AttackAbilities`) in their constructors; the
  difficulty scales them at spawn. `DefaultAttributesEffect` is still applied on top if set.
- `AShadowGodsAIControllerBase` runs a native combat brain unless `BehaviorTreeAsset` is set - see
  `behavior-trees-spec.md` if you want to move enemy AI into Behavior Trees.
