# Vertical-slice level blockout: Emberfall Vale

The playable region is built **at runtime** by `UShadowGodsSliceWorldSubsystem`
(`Source/ShadowGods/Private/World/ShadowGodsSliceWorldSubsystem.cpp`) into the empty
`Content/Maps/Continent_01/Continent_01_P.umap`, from engine basic shapes. It runs on any game
world without a `PlayerStart`, so it needs no hand-built level and plays the same in the editor
(Play), standalone (`-game`), and on a dedicated server. Pass `-NoShadowGodsSlice` to disable it.
See `GDD/continents/continent-01-valcrest.md` for the narrative this blockout expresses.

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

**Agents without a navmesh** (a network client's autoplay bot) follow `GetRouteToLocation`. Its
waypoints go through the gate on the nearest road, along the main streets and round the crag on
the street about it; legs across the square that would clip a stall, a cart, the fountain or the
shrine go by its open middle, and outside the town legs that would cross it go round it. The bot
replans every couple of seconds, so a route recomputed from any point on the way must lead on:
waypoints the agent has already passed are dropped. `ShadowGods.World.FallbackRoutesClearTheTown`
sweeps the routes against the blockout and walks them the way the bot does, replanning as it goes.

Static geometry and lights are spawned on every machine (they don't replicate); enemies, NPCs and
the player start are spawned only by the server and replicate. The navmesh is generated at runtime
for the walled area (`UShadowGodsNavigationSystem`).

## Moving to an authored level

When art direction is decided, build the real level in the editor (File > New Level > "Open
World"), keeping the encounter IDs (`Encounter_*`), NPC quest IDs (`npc_*`) and enemy classes.
Adding a `PlayerStart` switches the runtime builder off for that map. Quest waypoints and respawn
points currently come from the builder's point-of-interest table, so an authored map also needs
an equivalent (for example, tagged target-point actors read by the same subsystem).
