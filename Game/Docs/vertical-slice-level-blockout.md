# Vertical-slice level blockout: Emberfall Vale

Target asset: `Content/Maps/Continent_01/Continent_01_P.umap`, a World Partition level (enable
World Partition when creating it: File > New Level > "Open World"). This is a small rural
borderland region, not a whole continent's terrain - see `GDD/continents/continent-01-valcrest.md`
for the narrative detail this blockout should express.

## Layout (rough, ~500x500m playable area)

```
                         [Duskwatch Tower - Cultist camp]
                                     |
[Player Start] --- [Millhaven village: vendor NPC + npc_eric_herald] --- [Thornhollow Wood: Undead + Beastkin Alpha]
                                     |
                         [Ashgrave Barrow - dungeon POI]
```

- **Player Start**: one `PlayerStart` actor near Millhaven's edge.
- **Millhaven (hub)**: a handful of blockout buildings (BSP or basic static meshes). Place:
  - One NPC actor with `UShadowGodsVendorComponent` (`ShopID = Shop_Vale_General`) - implement
    `OnInteract_Implementation` on its Blueprint (parent `AShadowGodsNPCActor` or a plain actor
    with the vendor component, whichever you prefer) to open a shop UI once one exists; for now,
    calling `ServerRequestPurchaseItem` from a debug console command is enough to test the flow.
  - One `BP_NPC_EricHerald` (parent `AShadowGodsNPCActor`), `NpcControlPlaneId = npc_eric_herald`
    - this must match the seeded row the Control Plane creates on first run (see
    `ControlPlane/README.md`). Interacting triggers the full LLM round-trip end to end.
- **Thornhollow Wood**: 2-3 `BP_Enemy_Undead` placed among tree blockouts, 1 `BP_Enemy_Beastkin`
  as a mini-boss in a small clearing.
- **Duskwatch Tower**: 1-2 `BP_Enemy_CultistCaster` on a raised platform/tower blockout, so their
  kiting behaviour has room to work.
- **Ashgrave Barrow**: a simple interior blockout (a few rooms) as the one dungeon-style point of
  interest - no unique mechanics required this phase, just a distinct space with a slightly harder
  enemy mix (e.g. 2 Undead + a Cultist).

## Required non-visual setup

- A `NavMeshBoundsVolume` covering the whole playable area (AI navigation won't work without one).
- `Continent_01_P` set as `GameDefaultMap` / `ServerDefaultMap` / `EditorStartupMap` in
  `Config/DefaultEngine.ini` (already done) - if you rename the map, update that file too.
- A `PostProcessVolume` covering the level (unbound) is optional but recommended once you start
  tuning the look; not required for functional testing.

## What this blockout deliberately skips

No terrain sculpting, foliage, or lighting pass, no unique architecture per POI, no ambient
audio/music - grey/placeholder blockout geometry is enough to validate movement, combat, AI
aggro, the vendor flow, and the NPC-LLM flow end to end. Visual pass is a separate, later task
once character/environment art direction is decided (see `GDD/overview.md`'s scope box).
