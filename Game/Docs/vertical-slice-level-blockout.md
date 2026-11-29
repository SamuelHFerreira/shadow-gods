# Vertical-slice level blockout: Emberfall Vale

The playable region is built **at runtime** by `UShadowGodsSliceWorldSubsystem`
(`Source/ShadowGods/Private/World/ShadowGodsSliceWorldSubsystem.cpp`) into the empty
`Content/Maps/Continent_01/Continent_01_P.umap`, from engine basic shapes. It runs on any game
world without a `PlayerStart`, so it needs no hand-built level and plays the same in the editor
(Play), standalone (`-game`), and on a dedicated server. Pass `-NoShadowGodsSlice` to disable it.
See `GDD/continents/continent-01-valcrest.md` for the narrative this blockout expresses.

## Layout (about 180 x 180 m, walled)

+X is north, +Y is east. The origin is the centre of Millhaven's citadel, where the roads meet.

```text
                      [Duskwatch Tower - 2 Cultist Warlocks on a raised platform]
                                              |  (ramp from the south)
[Player Start] - arch - [square: Herald, trader, shrine] [citadel] ---- [Thornhollow Wood: 2 Wights,
                                              |                       Beastkin Alpha in a clearing]
                      [Sunken Field: 3 Wights among graves]
                                              |
                      [Ashgrave Barrow: antechamber (2 Wights), side chamber (Cultist),
                       burial hall (Barrow Warden)]
```

| Point of interest | Location (cm) | Contents |
|---|---|---|
| `POI_PlayerStart` | (0, -3600) | The only `PlayerStart`, on the western road facing the town |
| `POI_Millhaven` | (0, -1600) | The square before the citadel's gate; fifteen houses along four streets, a mill, a well, the market stall |
| `POI_Herald` | (-300, -1480) | `npc_eric_herald` - quest giver, LLM-voiced through the Control Plane |
| `POI_Trader` | (700, -1730) | `Shop_Vale_General` vendor (potions first) |
| `POI_MillhavenShrine` | (-820, -1560) | Checkpoint: rest to heal, refill potions, set the respawn point |
| `POI_SunkenField` | (-3200, 0) | `Encounter_SunkenField` |
| `POI_Thornhollow` / `POI_ThornhollowClearing` | (0, 5000) / (0, 6900) | `Encounter_Thornhollow`; a cleared path runs along the road |
| `POI_Duskwatch` / `POI_DuskwatchTop` | (4400, 0) / (6000, 0, 500) | `Encounter_Duskwatch` (side quest) |
| `POI_AshgraveEntrance` / `POI_AshgraveHall` | (-4800, 0) / (-7200, 0) | `Encounter_AshgraveBarrow`; roofless, single doorways |

**Millhaven's citadel** stands where the roads cross: a curtain wall 20 m square and 9 m high,
with round towers on its corners and a gatehouse facing the western road. Wall and towers are
solid; the keep inside rises above them and can't be reached. The streets run round it on a
cobbled ring, and the bot's fallback route (`GetRouteToLocation`, used when there's no navmesh
path) goes round on the same ring.

Static geometry and lights are spawned on every machine (they don't replicate); enemies, NPCs and
the player start are spawned only by the server and replicate. The navmesh is generated at runtime
for the walled area (`UShadowGodsNavigationSystem`).

## Moving to an authored level

When art direction is decided, build the real level in the editor (File > New Level > "Open
World"), keeping the encounter IDs (`Encounter_*`), NPC quest IDs (`npc_*`) and enemy classes.
Adding a `PlayerStart` switches the runtime builder off for that map. Quest waypoints and respawn
points currently come from the builder's point-of-interest table, so an authored map also needs
an equivalent (for example, tagged target-point actors read by the same subsystem).
