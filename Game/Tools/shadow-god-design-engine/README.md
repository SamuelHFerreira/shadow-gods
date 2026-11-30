# shadow-god-design-engine (SGDE)

SGDE is Shadow Gods' offline asset toolkit. It replaces the game's runtime boxes and primitives
with generated static meshes, built from a style blueprint and analysed reference images:
- smooth SDF forms (rocks, organic shapes);
- parametric lofts, lathes, sweeps and bevelled parts (props, rigging, trim);
- eroded terrain (the true-distance mountain horizon).

Each mesh is exported as glTF with vertex-colour masks, previewed by a built-in software
renderer, and imported into the `ShadowGodsArt` content plugin with Nanite.

It uses Python 3.12 with numpy, scipy and Pillow only, and every build is deterministic for a
given spec seed.

## Commands

Run these from `Game/Tools/shadow-god-design-engine`:

```text
python3 -m sgde build <spec.json|dir> [--out DIR] [--preview] [--only A,B] [--jobs N] [--json] [--check]
python3 -m sgde preview <file.glb> [--sheet] [--size 768] [--ss 2] [--out PNG]
python3 -m sgde kinds [--json]
python3 -m unittest discover -s tests
```

- **`build`** runs each spec through its generator. It writes `<Kit>/<Name>.glb` per asset,
  and `_previews/` with `--preview`, then merges the assets into `manifest.json`. The
  default output is `<art root>/Source/Design/Meshes`, which is
  `/mnt/j/ShadowGodsArt/Source/Design/Meshes` from WSL (`sgde.paths.design_dir()`).
  Generated files never go into the repository. `--json` prints a summary (the manifest
  entries, the preview paths and the manifest path) on stdout and the progress on stderr;
  `--check` only validates the specs (fields, names, a known kind) and builds nothing.
- **`preview`** renders a `.glb`: one view, or with `--sheet` a labelled 4-view turntable
  sheet.
- **`kinds`** lists the registered generator kinds (`--json` for tools).
- The reference and blueprint commands (`refs …`, `blueprint …`) are described in
  [References](#references) and [Blueprint](#blueprint).

## Asset flow

```text
specs/*.json ──sgde build──▶ <art root>/Source/Design/Meshes/
                                <Kit>/<Name>.glb, _previews/, manifest.json
             ──build_art.bat with SHADOWGODS_ART_STEPS=meshes──▶ /ShadowGodsArt/Meshes/<Kit>/SM_<Name>
```

1. **Write or edit a spec** in `specs/` (see [Specs](#specs)).
2. **Build it** with `python3 -m sgde build specs --preview`. Check the previews in
   `_previews/`.
3. **Import it** with `Game\Tools\art\build_art.bat`, which runs
   `Game/Tools/art/import_art.py` in the throwaway builder project.
   - Set `SHADOWGODS_ART_STEPS=meshes` to run only this step. It is safe while an editor is
     open.
   - The step runs `ue/import_meshes.py`. `build_art.bat` passes its path in
     `SHADOWGODS_SGDE_IMPORT`.

   For each asset the importer:
   - builds `M_SG_Kit` and `M_SG_Landform`, plus an `MI_SGDE_<Family>` instance for every
     material family used;
   - imports every manifest asset through Interchange into
     `/ShadowGodsArt/Meshes/<Kit>/SM_<Name>`:
     - Nanite as listed;
     - vertex colours replaced (that is, kept);
     - normals as authored, tangents rebuilt;
     - distance fields allowed (two-sided for open terrain sheets);
     - full-precision UVs where the UV range is large;
     - collision `none`, `simple` (26-DOP), `convex` (decomposition) or `complex`
       (per-polygon);
     - sockets from the manifest;
     - each slot assigned to `MI_SGDE_<Slot>`, falling back to `MI_SGDE_Default`;
     - Nanite meshes keep a close fallback mesh (relative error 0.05, or
       `SGDE_NANITE_FALLBACK_ERROR`). The game renders at Shader Model 5 today, where Nanite
       is off and every Nanite mesh draws its fallback; the engine's automatic fallback cuts a
       horizon sector to a few thousand triangles.

   Only assets whose `.glb` hash changed are re-imported (asset tag `SGDEHash`). Set
   `SGDE_FORCE_REIMPORT=1` to import everything.

`MI_SGDE_<Family>` instances take their texture set, target colour, roughness, metallic,
edge wear and grime from the blueprint. To match the blueprint colour, the tint is the
target divided by the texture set's measured mean albedo.

## Coordinates and units

- **Units and axes:** centimetres, in Unreal axes: X forward (north on the map), Y right
  (east), Z up.
- **Pivots:**
  - props and rocks sit on z = 0 at the centre of their footprint (`pivot: base`; rocks sink
    below it);
  - panorama sectors are placed at the world origin (`pivot: world`).
- **Bearings** run from +X towards +Y, clockwise seen from above: 0 is north, 90 is east.
- **Winding:** a triangle (a, b, c) faces along (b − a) × (c − a), computed on the raw
  Unreal numbers. Every builder, test and the renderer rely on this rule.
  - Unreal, which is left-handed, computes face normals as (c − a) × (b − a).
  - `gltf.py` therefore reverses each triangle when it writes the file, and Interchange
    keeps the index order, so faces come out front-facing in Unreal. The UE 5.8 source was
    checked for this: `GLTFCore` `ConversionUtilities.h` and `GLTFMeshFactory.cpp`.
- **glTF mapping:** Unreal (X, Y, Z) cm becomes glTF (x, y, z) m = (X, Z, Y) / 100.
  - Interchange applies the inverse, (x, z, y) × 100, so assets import the right way up and
    the right size, with no import transform.
  - Normals swap Y and Z the same way. UVs are unchanged.
- **UV0** is in centimetres. Materials scale it, for example `UVScale = 1 / tileCm`.
  Terrain uses world XY in centimetres with full-precision UVs.
- **Vertex colour** is RGBA in 0..1 and written as glTF `COLOR_0` floats. Interchange
  pre-compensates the static mesh build's sRGB encoding, so materials read exactly these
  values.

## Vertex colours

| Channel | Meaning | Who uses it |
|---|---|---|
| R | ambient occlusion (1 = open) | `M_SG_Kit` multiplies AO and adds cavity grime; `M_SG_Landform` darkens |
| G | edge wear / convexity (0 = none) | `M_SG_Kit` brightens, desaturates and smooths worn edges |
| B | per kind | below |
| A | per kind | below |

| Kind | B | A |
|---|---|---|
| `rock` | moss and lichen cover | mineral banding (tint variation along the bedding) |
| `barrel`, `crate`, `lathe_prop` | per-part random value (each board, stave or band) | ground dirt, rising from the base |
| `mountain_panorama` (`Landform` slot) | bare rock | forest |
| `mountain_panorama` stacks | ledge vegetation | run-off streaks |
| `mountain_panorama`, continued | G here is **snow**, not wear | |
| `mountain_panorama`, `Landform_Shore` faces | wet | bare rock |
| `coastline` (all its meshes, stacks included) | wet: 1 below high water, fading over the splash height | bare rock |
| `coastline` and `Landform_Shore`, continued | G here is the **surf line** (foam band around sea level) | |
| `arch_kit` | per-unit random value (each stone, brick, slate, tile, board or voussoir) | grime: rising damp, run-off streaks under sills, bands and cornices, cavity dirt; **salt** below the tide-line for Tidemarch pieces, settled **ash** on up-facing faces for Ashveil's ledge |
| `arch_kit` coral pieces | rose-patch noise | wet towards the water line and in cavities |
| `sdf_creature` | per-scale random value | soot: blackened scale edges and crevices |

`M_SG_Kit` reads B as a brightness variation (`VariationStrength`) and A as dirt
(`DirtStrength`, `DirtColor`). Set either strength to 0 for kinds that use B or A for
something else.

## Specs

```json
{"kind": "rock", "name": "Rock_Boulder_Vale_A", "kit": "Nature", "seed": 7,
 "params": {"shape": "boulder"},
 "palette_roles": {"primary": "Stone_Rock"},
 "inspired_by": ["..."], "notes": "..."}
```

- **`kind`** selects the generator.
- **`name` and `kit`** become `/ShadowGodsArt/Meshes/<Kit>/SM_<Name>`. Use letters, digits
  and `_` only. A generator that returns several assets derives their names from `name`.
- **`params`** are merged over the generator's defaults (dicts merge recursively). Params
  starting with `_` are measured data from `sgde refs propose`; generators don't receive
  them.
- **`palette_roles`** (optional) reaches generators as `spec.palette_roles`.

Examples live in `specs/`:
- `rock_boulder_vale` and `rock_outcrop_bedded`;
- `barrel_tarred`, `crate_cargo` and `lathe_urn_limestone`;
- `mountain_panorama_vale`, the review's horizon;
- `kingdoms/<continent>/`: the four kingdoms' signature pieces (`arch_*`), coasts
  (`coast_*`) and sea horizons (`horizon_*`), built with
  `python3 -m sgde build specs/kingdoms --preview`;
- `kingdoms/sunwound/creature_arkhmuth.json`: Arkhmuth's head, neck and forelimbs
  (`sdf_creature`);
- `arch/`: a Galeport and a Millhaven facade bay, to check the old cities' `arch_kit` presets.

The kingdoms' review sheets are copied to `<art root>/Source/Design/previews/kingdoms/<continent>/`
(the specs set `"continent"` in their params).

## Generator kinds

- **`rock`** (SDF), with shapes `boulder`, `slab`, `spire`, `outcrop` and `pebble`:
  - a superellipsoid cut by fracture planes, with bowed faces and chipped edges;
  - a low-frequency warp, fBm weathering and open joints that taper and fade along their
    length;
  - optional strata ledges, and a base cut flat below ground.

  Variety comes from the seed. The density is set by `target_triangles` (default 260k, for
  Nanite) or `voxel_cm`.
- **`mountain_panorama`**: a true-distance ring of eroded ranges in depth bands, one Nanite
  mesh per sector, placed at the world origin. Everything is a parameter:
  - bands (radii in km, relief in m above sea level, character, wavelength, sectors, quad
    size, detail);
  - per-band and global bearing profiles, and valley gaps;
  - features: `spur` (a crag with a level summit and a sheer face, exported as an anchor in
    the manifest; with `clear_sky`, the ground behind it stays under the sight line from given
    eyes, so a castle on the summit stands against the sky), `saddle`, `peak`, `escarpment` (bedded cliffs with ledges, joints and
    talus), and `stacks` (free-standing bedded limestone pinnacles with overhanging beds,
    meshed from SDFs as separate world-space assets);
  - snow line, permanent snow, treeline, Earth curvature and the erosion settings.

  The inner edge is pinned to `inner.height_asl_m`, so the game's own ground can meet it
  exactly; the game's rim (`ShadowGodsSliceArtLand.cpp`) does. Valley gaps can be `v`, `u` or
  `terraced` (river terraces).

  Erosion is uplift-driven stream power with stochastic D8 routing, solved to steady state
  on a cascade of nested grids. Then a relief transfer to the designed band altitudes,
  hillslope diffusion, thermal talus with harder rock holding steeper faces, and the
  features are re-asserted. At mesh resolution, steep rock then gets gullies and ribs aligned
  to the fall line (oriented noise per 700 m tile, cross-faded) and, where it is bedded,
  ledges. Masks keep gentle bands (`rounded`, `plain`) wooded on eroded slopes. The module docstring documents every parameter. With
  `--preview` it renders:
  - a 360° strip and telephoto views from the centre at eye height, with sun shadows and
    aerial haze;
  - top-down relief maps.
  - **Sea** (optional `sea` block; without it a panorama builds exactly as before):
    - a sea level and a seabed;
    - `open` bearing ranges where the horizon is water: beyond a wobbly shore distance the ground
      falls over a shelf to the seabed, and before it the land eases down to the shore height;
    - `island` features (rounded, peak, mesa, caldera or ridge; optional sea-cliff rings) that the
      erosion carves like any land.

    The erosion takes the sea level as base level, so rivers reach the coast, and coastal plains
    keep their lowest `plain_m` above the water. Faces at or below the shore band go to
    `Landform_Shore` with the coastline's masks. Previews add a curved water disc at sea level.
- **`coastline`**: a site's shore, from the playable edge down to the seabed, as Nanite sectors in the
  site's local frame (pivot `world`, like the panorama).
  - The input is the playable edge as a polyline (`polyline`, cm; `closed` for an island) with the
    sea on one side (`sea_side`), its height (`edge_height_cm`, one value or one per point), the sea
    level, the tide range and the seabed (about -30 m).
  - A profile per polyline segment (`segments`), blended over `blend_m` at every vertex:
    - `cliff`: plateau, rounded brink, a near-vertical face in strata, a talus apron and a wave-cut platform;
    - `beach`: dunes, berm, a beach face with cusps, a low-tide terrace and a longshore bar;
    - `revetment`: an armoured dyke face of dressed blocks, a rip-rap toe, timber breakwater piles
      and a waling (Moonhythe);
    - `mangrove` and `reed`: tidal mud flats with prop-root tangles or reed clumps;
    - `sea_stacks`: a broken rocky shore with columnar-basalt or bedded stacks offshore.

    Any profile number can be overridden per segment or per kind (`profiles`); the module
    docstrings list them. Stacks can also be placed with `stacks`.
  - The edge is pinned exactly: the strip's first row is the polyline at `edge_height_cm`, so the
    site's ground meets it without a gap. Sectors (`sector_m`) share their boundary rows.
  - Detail reuses `terrain.py`:
    - gullies carved by stream power down cliff faces, with strata, joints and bays in plan;
    - boulder aprons, platform ledges and pools, dunes, beach cusps;
    - tidal creeks carved by stream power on the flats.
  - UVs are (along the shore, across the profile) in centimetres, so cliff faces are not stretched.
    Slots are each segment's `rock`, `sediment` and `top` families, plus the dressing's.
  - With `--preview` it renders oblique views over a water plane at sea level, a close-up per
    segment and a mask sheet, and copies them to `previews/kingdoms/<continent>/`.
- **`arch_kit`**: parametric architecture. `piece` picks the piece and `style` a culture
  preset, and every dimension is a parameter (the module docstrings list the fields):
  - **Styles** (`sgde/generators/arch_styles.py`): `ashveil_basalt`, `thistlewind_coral`,
    `tidemarch_brick`, `sunwound_gilt`, `galeport_limestone` and `millhaven_gothic`. A style
    sets the slot families, the masonry (ashlar, rubble, or a running, English or Flemish brick
    bond; course height, unit lengths, joint, mortar recess, chamfer, unit depth and relief),
    wall and storey sizes, the default window and door (arch, reveal, surround, glazing, leaf),
    the mouldings, roof type and covering, and the batter. The numbers come from each GDD
    document's kit table, and from `blueprint/regions.json` for Galeport and Millhaven. A
    spec's `style_overrides` deep-merges over the preset.
  - **Generic pieces:** `wall_bay` (any openings), `facade_bay` (storeys, floor bands,
    plinth, cornice, an optional parapet, wall lamps), `corbel` (stepped, ogee, quarter,
    scroll), `parapet` (solid, crenellated, iron rail on a kerb with hazard paint,
    balustrade), `balustrade`, `stair_flight` (steps with nosings, landings, masonry cheek
    walls with copings, gilt strips), `column` (lathe base, shaft with entasis and fluting,
    capital and abacus), `dome` (hemisphere, saucer, pointed or onion, drum, ribs, lap
    courses, lantern; `half` for a half-dome), `roof` (gable, hip, cone, onion, flat),
    `chimney` and `door_leaf`.
  - **Culture pieces:** Ashveil `gallery_ledge` and `lift_cage`; Thistlewind
    `coral_pod_house`, `coral_bridge` and `lantern_spire`; Tidemarch `bow_house`,
    `smock_mill`, `humpback_bridge` and `revetment_segment`; Sunwound `gold_wall_panel`,
    `tooth_column` and `tribute_stair`.
  - **Walls are built, not textured.** Every stone or brick is a chamfered unit fitted round
    the openings, surrounds and bands in front of a recessed mortar plane. Openings have real
    reveals (outer reveal, frame plane, inner reveal), and arch heads can be flat, shouldered,
    segmental, round, pointed, oval or horseshoe, or a full oculus. Surrounds are voussoirs
    (curved or stepped extrados, a proud keystone, brick rowlock rings), quoined jambs,
    weathered sills with horns, plain or stepped lintels and threshold steps. Windows get
    frames, glazing bars and glass (or a lit glow slot); doors get boarded leaves with strap
    hinges, nail heads, studs and a ring pull, or panelled leaves with raised fields.
  - **Roof coverings are geometry:** slates, plain tiles and shingles are individual units
    lifted at the tail, pantiles have an S section, scales are round-ended, and copper is sheets
    with standing seams and welts. Ridge and hip tiles cover the joins.
  - **Grid snapping:** a wall piece runs along Y with its face at X = 0 looking +X, and its
    foot at Z = 0. Sockets `Bay_L` and `Bay_R` mark its ends, `Floor_N` and `Top` its levels,
    and `Door_N`, `Light_N` and others its fittings. The masonry pattern repeats every
    `period_cm` of the style (300-400 cm) and every random choice in it is keyed by the style,
    not the spec. Units cut by a bay end are left square, so bays whose width is a multiple of
    the period continue each other's courses without a seam, and the AO bake sees a copy of
    the bay on each side.
  - **Coral is grown:** the pod-house is an SDF sculpt (lobes, a reef foot, growth bands,
    pores, grown lips round the openings), the bridge a displaced loft with grown ribs and
    abutments, the spire twisted storm-glass round a vein-light core.

  Its previews use the blueprint colours, with glow families shown at their emission colour.
- **`sdf_creature`**: an SDF sculpt of a large monster as one static Nanite mesh (a boss
  set-piece). Its parts are chains of round cones through control points with a radius at each
  point, smoothly unioned:
  - a spine (the neck and as much body as shows) with dorsal plates;
  - a head: cranium, snout, the bridge of the nose, brows, cheekbones, eye sockets with eyes and
    gold rims, nostrils, a hinged lower jaw (`jaw_open_deg`) and rows of teeth;
  - horns (curved, tapering chains) and limbs (shoulder, elbow, wrist, hand) with muscle bulges,
    digits and claws.

  Scales are displacement: 3D Worley cells (finer on the head) raised into domed scales with
  grooves, transverse plates under the neck, and a raised, knotted collar ring in its own glow
  slot. Parts are evaluated together with a box test per part, so a hundred parts stay cheap.
  The defaults are Arkhmuth (GDD continent-07): a 14 m head resting on the Crown of Teeth's ledge
  (Z = 0) facing +X, the neck curving back over the lip and down the Wound's wall, two forelimbs
  with their claws dug into the ledge, and the Collar-Scar. Slots: `Scale_BurnedIvory`,
  `Horn_Pale`, `Bone_Aged`, `Metal_Gilt` and `Glow_Wound`. With `--preview` it renders a turntable
  sheet and the visitor's view from 25 m in front of the nose over a stand-in ledge.
- **`lathe_prop`**: a turned profile (Catmull-Rom smoothed), optionally hollow, with fluting
  and proud bands in other slots.
- **`crate`**: plank panels, proud frames and braces, iron corner brackets with rivets.
- **`barrel`**:
  - bevelled staves bent onto the bulge, with per-stave variation;
  - iron hoops that follow the bulge, with rivets;
  - boarded heads set into the chime, and a bung.

Movable props (`crate`, `barrel`, `lathe_prop`) stay under 50k triangles and don't use
Nanite. Rocks and terrain do.

## Adding a generator kind

Put a module in `sgde/generators/`. Every module there is imported automatically on first
use, so nothing else needs editing:

```python
# sgde/generators/lantern.py
from sgde import parametric as pm
from sgde.generators import Asset, generator

@generator("lantern", defaults={"height_cm": 45.0, "slot": "Metal_Brass"},
           description="hanging brass lantern")
def build(spec, params):
    body = pm.lathe([[0, 0], [9, 0], [10, 30], [4, params["height_cm"]], [0, params["height_cm"]]], 32,
                    slot=params["slot"])
    return [Asset(spec.name, body, nanite=False, collision="simple", pivot="base",
                  sockets=[{"name": "Hook", "position_cm": [0, 0, params["height_cm"]], "rotation_deg": [0, 0, 0]}])]
```

The contract:
- The function receives the `Spec` (`name`, `kit`, `seed`, `params`, `palette_roles`) and
  the merged params. It returns a list of `Asset`s.
- **Slots:** name them after blueprint families (`blueprint/families.json`, for example
  `Stone_Rock`, `Wood_Tarred`, `Metal_IronCast`).
- **Determinism:** derive every random stream from `spec.seed`.
- **Normals:** set them yourself, or call `mesh.compute_normals(crease_deg)`. Fill the
  vertex colours per the table above.
- **`Asset` fields:**
  - `nanite`;
  - `collision`: `none`, `simple`, `convex` or `complex`;
  - `pivot`;
  - `kit`, which overrides the spec's kit;
  - `two_sided_distance_field`, for open surfaces;
  - `full_precision_uvs`;
  - `preview`, to include the asset in contact sheets;
  - `extras`, free JSON for the manifest;
  - `sockets`: a list of `{"name", "position_cm", "rotation_deg" as [pitch, yaw, roll],
    "scale", "tag"}` in the mesh's space. The importer creates them as static-mesh sockets.
- **Custom previews:** `@generator(..., preview=fn)` takes
  `fn(spec, params, assets, out_dir) -> [png paths]`.
- **Building blocks:**
  - `sgde.mesh`: Mesh, merge, transforms, weld, normals, box UVs, AO, convexity and
    validate;
  - `sgde.parametric`: loft, lathe, sweep_tube, rope, ribbon, extrude, bevel_box, planks,
    profiles and Catmull-Rom;
  - `sgde.sdf` plus `sgde.mesher.mesh_sdf`: primitives (including `round_cone`, a capsule
    whose radius changes along it), smooth booleans, domain ops, displacement, AO and convexity;
  - `sgde.terrain`: noise, erosion, flow, masks and heightfield meshing;
  - `sgde.noise`.

Keep the public functions of these modules stable. Other generators (airships, gear) build
on them.

## Manifest

`manifest.json` lists every built asset. Building a spec replaces its entries; entries
whose `.glb` has gone are dropped. Each asset has these fields:

| Field | Meaning |
|---|---|
| `name`, `asset`, `kit`, `ue_path` | `Rock_A`, `SM_Rock_A`, `Nature`, `/ShadowGodsArt/Meshes/Nature/SM_Rock_A` |
| `kind`, `spec`, `seed` | where it came from |
| `glb`, `hash` | the file, relative to the manifest, and its SHA-1 |
| `slots`, `slot_materials`, `materials` | slot names, the blueprint's instance names, and the blueprint hints (colour, texture set and its measured means, roughness, metallic, wear, grime) |
| `nanite`, `collision`, `pivot` | as the generator set them |
| `two_sided_distance_field`, `full_precision_uvs` | import options |
| `triangles`, `vertices`, `bounds_cm` | statistics; bounds are relative to the pivot |
| `sockets` | static-mesh sockets (may be empty) |
| `extras` | generator metadata, for example the panorama's `anchors`, such as the Corvane spur's summit in world cm |

## Modules

| Module | What it does |
|---|---|
| `sgde/mesh.py` | indexed triangle mesh and its operations |
| `sgde/parametric.py` | profiles, frames, lofts and other hard-surface builders |
| `sgde/sdf.py`, `sgde/mesher.py` | signed distance fields; narrow-band evaluation; surface nets with gradient normals |
| `sgde/terrain.py` | heightfields, erosion (stream power, thermal, pipe-model hydraulic, diffusion), flow, masks, meshing with skirts |
| `sgde/noise.py` | seeded vectorised gradient noise, fBm, ridged, warp |
| `sgde/gltf.py` | `.glb` writer and reader |
| `sgde/preview.py` | numpy rasteriser and contact sheets |
| `sgde/palette.py` | slot colours and Unreal hints from the blueprint (guarded import; grey fallback) |
| `sgde/specs.py` | specs, build, manifest |
| `sgde/generators/` | generator kinds |
| `sgde/generators/arch_*.py` | `arch_kit`: the kind (`arch_kit`), styles, wall-plane masonry (`arch_masonry`), the wall builder (`arch_wall`), generic parts, culture pieces (`arch_signature`, `arch_coral`) and the colour bake (`arch_bake`) |
| `sgde/generators/coastline*.py`, `kingdom_palette.py` | `coastline` and its profiles; the kingdoms' preview colours and review folder |
| `ue/import_meshes.py` | the Unreal import step |

## References

Reference-image analysis (`sgde refs …`) is documented in
[docs/references-and-blueprint.md](docs/references-and-blueprint.md#references).

## Blueprint

The style blueprint (`blueprint/*.json`, `sgde blueprint …`) is documented in
[docs/references-and-blueprint.md](docs/references-and-blueprint.md#blueprint) and
[docs/art-style-blueprint.md](docs/art-style-blueprint.md).

## Limits

- **Rocks:** surface nets leaves a few non-manifold edges where a thin joint pinches shut.
  The build reports them as notes. They don't affect rendering or Nanite.
- **Panorama:**
  - Talus fans come only from the thermal relaxation on the erosion grids; there is no
    explicit debris-cone shape.
  - In telephoto views the 0.2-0.3° quads show; they are about 3 px at 90° FOV.
- **Panorama placement:** sector meshes are in world space and placed at the origin; the
  playable Vale (inside `inner.radius_km`) is not part of them. The game places them, the rim
  and Corvane Keep on the spur's summit anchor; `ShadowGodsSliceLayout.h` repeats the inner
  edge and the anchor, so keep them in step with the spec.
- **Preview renderer:** a judging tool, not a lighting reference. Lambert lighting, simple
  shadows, exponential haze, no GI.
- **Speed:** the full panorama takes 15-40 minutes, depending on the machine's load. Use `"quality": 0.5` in its params
  for quick looks.
- **Unreal step:** at startup the builder runs UBT's ValidatePlatforms (AutoSDK). It waits
  whenever another UnrealBuildTool holds its mutex, so the import can stall until other C++
  builds finish.
- **Collision count:** `get_simple_collision_count` counts boxes, spheres and capsules only.
  The 26-DOP that `simple` adds is a convex element.
- **Coastline:** the seaward radius of curvature must exceed the strip width (the sweep folds
  otherwise). Stacks are surface-nets meshes and log a few non-manifold notes. Mangrove crowns
  are sockets only. `Landform_Shore` has no import material yet and falls back to
  `MI_SGDE_Default`.
- **arch_kit:**
  - Seamless tiling holds for bays of one style whose widths are multiples of its
    `period_cm`; bays of different widths meet with a clean joint (use a pilaster or a
    drainpipe there).
  - Units are fitted to outlines that a vertical line crosses once (every arch head, gable
    and stair cheek is); other domains need splitting.
  - Brick pieces are heavy for their size (the bow-house is about 460k triangles, the smock
    mill and the humpback bridge 250-290k): Nanite only. The build logs "directed edges
    repeated" notes where instanced tiles and units touch; they are separate closed parts,
    not holes.
  - The coral pod-house is a voxel sculpt (4-5 cm voxels): its lips and growth bands are
    softer than the hard-surface pieces' chamfers.
- **sdf_creature:** a 40 m sculpt meshes at 10 cm voxels at best (the mesher's 420-cell
  limit), so scales are 30-60 cm cells and teeth and claws are a few voxels thick. It is one
  static mesh with no skeleton; the boss actor animates nothing but what it attaches to the
  sockets (head, eyes, Collar-Scar, lip). Building it at 10 cm takes several minutes.
