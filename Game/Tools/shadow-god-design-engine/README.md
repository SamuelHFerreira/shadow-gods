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
- `mountain_panorama_vale`, the review's horizon.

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
  - `sgde.sdf` plus `sgde.mesher.mesh_sdf`: primitives, smooth booleans, domain ops,
    displacement, AO and convexity;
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
