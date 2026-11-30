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

| CSV | Row struct | Continent part |
|---|---|---|
| `DT_Races.csv` | `FST_RaceDefinition` | — |
| `DT_Classes.csv` | `FST_ClassDefinition` | `Classes.csv` |
| `DT_Talents.csv` | `FST_TalentDefinition` | `Talents.csv` |
| `DT_UnlockConditions.csv` | `FST_UnlockCondition` | `UnlockConditions.csv` |
| `DT_Items.csv` | `FST_ItemDefinition` | `Items.csv` |
| `DT_Shop_Starting.csv` | `FST_ShopEntry` | `Shops.csv` |
| `DT_Continents.csv` | `FST_ContinentDefinition` | — |
| `DT_Lanes.csv` | `FST_SkyLane` (sky-lanes between continents; data only until the voyages read it) | — |
| `DT_Quests.csv` | `FST_QuestDefinition` | `Quests.csv` |

### Continent parts and tag files

Valcrest's rows are the base CSVs above. Every other continent keeps its content in its own
folder, so several people can add continents without touching the same file:

```text
Content/Data/Continents/<DataFolder>/Quests.csv, Items.csv, Shops.csv, Talents.csv,
                                      Classes.csv, UnlockConditions.csv
Config/Tags/<DataFolder>.ini           that continent's quest, world-event and condition tags
```

- `<DataFolder>` is the continent's `DT_Continents.DataFolder`: `WorldThread` (on Valcrest's row:
  the quests that lead from the slice to the other kingdoms), `Ashveil`, `Tidemarch`,
  `Thistlewind`, `Sunwound` and `Proving` (the test site). Every folder has each part with a
  header only, ready to fill.
- `UShadowGodsDataSubsystem::LoadTable` builds the base table and then merges each continent's
  part in `DT_Continents` row order (`UShadowGodsDataSubsystem::GetPartName` lists which tables
  have parts). The quests therefore play in the order Valcrest, the world thread, Ashveil,
  Tidemarch, Thistlewind, the Sunwound. A row name that is already in the table (from the base or
  an earlier part) is a problem, and the first definition stays. A part with no rows is skipped.
- A part has exactly its base CSV's header. When a base header gains a column, run
  `python3 Game/Tools/validate_data.py --fix-skeletons` to copy it into the parts that have no rows
  yet; a part with rows needs the column added by hand.
- The engine reads every `*.ini` under `Config/Tags` as a tag source of its own (UE 5.8's
  `UGameplayTagsManager::ConstructGameplayTagTree` searches `ProjectConfigDir()/Tags`), but only the
  tags under its `[/Script/GameplayTags.GameplayTagsList]` section, written
  `GameplayTagList=(Tag="Quest_AV_Weighed",DevComment="...")` **without a leading `+`**. Such a file
  is read on its own, outside the config hierarchy, where `+` is not an array command: a
  `+GameplayTagList=` line (the form `DefaultGameplayTags.ini` uses) is silently ignored, and so is a
  tag under `[/Script/GameplayTags.GameplayTagsSettings]` (the `+` case was confirmed in a test
  run: the file loads as a tag source, its `+` tags do not register).
  `ShadowGods.Data.EveryQuestAndEventIsATag` checks that every tag file was loaded and every tag it
  lists is registered; `validate_data.py` reports a `+` or a wrong section.

### Quest columns for choices and branches

- `AnyPrerequisiteQuestIDs`: when not empty, the quest also needs at least one of these complete
  (on top of every `PrerequisiteQuestIDs`).
- `ExclusiveWithQuestIDs`: a choice. Completing one quest of the group closes the others for good
  (`Closed`); write the list on every member (symmetric).
- `ClosesQuestIDs`: one way. Completing this quest closes the listed ones; completing them closes
  nothing.
- A locked quest that needs a closed quest, or whose any-of list is all closed, closes too. Closed
  quests are never tracked and count as done for "every required quest is complete". Two exclusive
  quests handed in to the same NPC cannot be chosen between: talking completes the first in table
  order.
- `ObjectiveTimeLimitSeconds` (0) and the `EscortNpc` objective type are reserved for P1-F: write
  escorts and timed rows in the GDD's fallback form until then.
- The autoplay bot takes the first quest of a choice in table order, or the ones given with
  `-AutoPlayChoose=Quest_A,Quest_B`.

### Checking the data without a build (`Tools/validate_data.py`)

```text
python3 Game/Tools/validate_data.py            # [--strict] [--quiet] [--fix-skeletons]
```

It reads the tables the data subsystem loads (base CSVs and parts), their row structs and enums
from `Source/`, the tag files and the native tags, and reports:

- headers (every column of the struct and nothing else; a part's header is its base's);
- rows: duplicate names across the base and the parts, the ID column equal to the row name, cell
  counts, array cells in parentheses, booleans, numbers, enum values (and `EscortNpc`, reserved);
- references: prerequisites, any-of, exclusions (which must be symmetric) and closes; objective
  targets and locations; items, shops, talents, talent trees, classes, races and unlock conditions;
  the continents' folders, respawn points and site origins; the lanes' landings, quests and key
  items;
- tags: every QuestID, quest world event and QuestComplete / WorldEventComplete target;
- choices: a quest that needs one whose completion closes it, exclusive quests handed in to the
  same NPC, prerequisite cycles.

IDs the code defines are found as `TEXT("POI_...")`, `TEXT("npc_...")`, `TEXT("Encounter_...")`,
`TEXT("Enemy_...")` and `TEXT("Shop_...")` literals in `Source/` outside the tests (and in the
`QuestNpcID` and `EncounterID` columns of any loaded table). A reference to an ID that is not built
yet but is proposed in `GDD/data-dictionary.md` (a kingdom's points of interest before its site
exists, `Quest_WM_LongLanes` before the world thread's rows) is listed as **pending**, not as an
error. The exit status is 1 on any error, and with `--strict` on any warning or pending reference
too. Tests: `python3 -m unittest discover -s Game/Tools -p "test_validate_data.py"`.

### CSV rules that are easy to get wrong

The `ShadowGods.Data.*` automation tests and `validate_data.py` catch all of them:

- **Array cells must be in parentheses**: `(Talent_War_ShieldBlock)`, `(A,B)`. A bare value imports
  as an *empty* array without any error - this silently disabled every talent prerequisite before
  it was fixed.
- Class columns (`GrantedAbilityClass`, `StartingAttributesEffect`, ...) take a class path:
  `/Script/ShadowGods.GA_War_HeavySlash` for a native class, or a Blueprint's generated class path.
- Every `QuestID` and every quest/world-event `TargetID` must be a registered gameplay tag in
  `Config/DefaultGameplayTags.ini` (Valcrest) or the continent's `Config/Tags/<DataFolder>.ini`.
- Number cells may not be empty: write `0`.

If you prefer editing tables in the DataTable editor, import a CSV into `Content/Data/` with the
same name and row struct; the asset then wins over the CSV. Use the DataTable editor's
"Reimport" after editing the CSV rather than deleting and recreating the asset.

### Quest rows from the GDD (`Tools/gdd_to_csv.py`)

The continent documents in `GDD/continents/` (and `GDD/world-map.md`) write their quests as
markdown tables in `DT_Quests.csv`'s order. `Tools/gdd_to_csv.py` turns them into CSV rows with
`DT_Quests.csv`'s exact header (standard library only, no build needed):

```text
python3 Game/Tools/gdd_to_csv.py GDD/continents/continent-03-ashveil.md \
    --out Game/Content/Data/Continents/Ashveil/Quests.csv
python3 Game/Tools/validate_data.py
```

- Rows are written in document order; tables under a "Main thread" or "world thread" heading get
  `bOptional=False`, every other table `True` (`--main-sections` changes the pattern).
- Prerequisites and class restrictions become array cells (`(A,B)`). Rewards ("600 XP, 200 g, 1 TP,
  `Talent_...`, `Event_...`", "`Item_X` x3", "`Class_X`") fill the reward columns,
  `RewardClassID` and `CompletionWorldEventID`. A quoted completion line loses its quote marks,
  and markdown emphasis and backticks are removed.
- `needs: Choice` becomes `ExclusiveWithQuestIDs` (symmetric), from a cell's "excludes `Quest_X`"
  or from the notes under a table: quest IDs named there, "the last two rows", or the rows that
  share their prerequisites. Notes that say "Completing (a row) closes (rows)" with
  `needs: Choice` become that row's `ClosesQuestIDs` (one way): the closer is named by QuestID or
  DisplayName ("Completing the Weighing"), the closed rows by QuestID or by their quoted shared
  title ("The Weight of a Voice"). `needs: AnyOf` ("`A` or `B`") becomes
  `AnyPrerequisiteQuestIDs`. For a header older than P0-B's columns (`--header-from`),
  `--new-columns` appends them; without them, exclusions and closings are dropped with a warning
  and AnyOf rows are dropped with an error, since with no prerequisite they would be active from
  the start.
- `needs: Escort` and `needs: Timer` rows are already written in the GDD's fallback form (an
  existing objective type), so they are converted as written and listed in the report for P1-F.
- The report on stderr lists the choice groups and closings it found and how, the AnyOf rows, the
  fallback rows, and every problem. A row with a cell it cannot read (an unknown objective type, reward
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
