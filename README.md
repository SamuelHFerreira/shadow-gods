# Shadow Gods

Third-person action-RPG (Unreal Engine 5, Dark Souls/Elden Ring-style combat) set in a
dark-fantasy world of warring gods. This repo is the **foundation + vertical slice** phase, not a
finished game - see `GDD/overview.md` for the full scope box (what's built now vs. what's future
work), and `.claude/plans/` in this checkout's history for the architecture plan this was built
from.

## Repo layout

```
/Game            Unreal Engine 5.4 project (client + dedicated server). Compile/run on Windows
                 or another machine with UE5 installed - this scaffold was authored without a
                 local Unreal install, see Game/Docs/data-import-guide.md before your first build.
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
2. **Unreal project**: see `Game/Docs/data-import-guide.md` for the required one-time editor setup
   (DataTable imports, GameplayEffect/GameplayAbility Blueprints, character Blueprints), then
   `Game/Docs/vertical-slice-level-blockout.md` for building the one playable region, then
   `Game/Docs/behavior-trees-spec.md` for enemy AI, then
   `Game/Docs/control-plane-integration.md` for connecting the dedicated server to the running
   Control Plane and testing a client from a second machine.

## Design docs

Start at `GDD/overview.md`. `GDD/data-dictionary.md` is the canonical ID reference (races,
classes, talents, items, continents, enemies) - both the DataTable CSVs and the Control Plane's
seeded NPC data are meant to stay in sync with it.
