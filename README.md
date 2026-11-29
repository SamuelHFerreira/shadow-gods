# Shadow Gods

Third-person action-RPG (Unreal Engine 5, Dark Souls/Elden Ring-style combat) set in a
dark-fantasy world of warring gods. This repo is the **foundation + vertical slice** phase, not a
finished game - see `GDD/overview.md` for the full scope box (what's built now vs. what's future
work).

## Repo layout

```
/Game            Unreal Engine 5.8 project (client + dedicated server). Compile/run on Windows
                 with UE 5.8 and Visual Studio 2022 ("Game development with C++" workload) -
                 see Game/Docs/data-import-guide.md before your first build.
/ControlPlane    Node.js/TypeScript admin backend: live game-balance tuning + LLM-driven NPC
                 management. Runs anywhere Node 20 runs (this includes this dev environment).
/GDD             Game design docs synthesized from .sources/ (cosmology, races, classes/talents,
                 bestiary, items, continents) - the source of truth for IDs used across the
                 DataTables in Game/Content/Data/*.csv and the Control Plane's NPC lore tags.
/.sources        Original tabletop-RPG lore/reference material this game is based on. Gitignored
                 (mostly images, ~640MB) - kept locally, not versioned.
```

## Getting it running

1. **Control Plane** (works right now, in this environment or anywhere with Node 20+):
   see `ControlPlane/README.md`.
2. **Unreal project**: build `ShadowGodsEditor` (see `Game/Docs/data-import-guide.md`), open
   `Game/ShadowGods.uproject` and press Play. No editor setup is needed: DataTables load from
   `Game/Content/Data/*.csv`, effects/abilities/enemy AI are native C++, and the Emberfall Vale
   blockout is built at runtime. For the dressed look (textures, buildings, trees, armoured
   characters) and the sound (music, ambience, effects), build the art plugin outside the repo and point `UE_ADDITIONAL_PLUGIN_PATHS` at
   it - see `Game/Docs/art-pipeline.md`; without it the game shows the blockout and plays the
   same. `Game/Docs/playing-and-testing.md` has the controls, the
   difficulty table, the autoplay bot and the automated tests;
   `Game/Docs/control-plane-integration.md` covers the dedicated server, the Control Plane and
   testing a client from a second machine.

## Status

The Emberfall Vale vertical slice is playable start to finish (about 5-10 minutes) as any of the
four classes, single-player or on a dedicated server, with Easy / Normal / Hard difficulty. It is
tested by 17 automation tests and by an autoplay bot that plays through the real inputs:
in 144 simulated playthroughs every player profile - down to a button-masher - finished Easy with
every class. See `Game/Docs/playtest-report.md` for the numbers, the bugs the playtests found, and
the open items. The art - procedural dark-fantasy PBR textures, generated level meshes and the
UE5 mannequin dressed per class and enemy - is a visual layer over that same blockout, and the
synthesised music, ambience and sound effects come from the same plugin
(`Game/Docs/art-pipeline.md`).

## Design docs

Start at `GDD/overview.md`. `GDD/data-dictionary.md` is the canonical ID reference (races,
classes, talents, items, continents, enemies) - both the DataTable CSVs and the Control Plane's
seeded NPC data are meant to stay in sync with it.
