# Art pipeline

The vertical slice's look is generated, not hand-modelled:
- procedural PBR textures;
- meshes built in code at load time;
- Epic's UE5 mannequin, dressed per class and enemy.

The heavy part (about 0.5 GB of textures plus the mannequin, and about 0.1 GB of generated sound)
lives **outside the repository** in a content plugin, `ShadowGodsArt`. The game finds that plugin through an environment variable. The
repository holds only the scripts that build it and the code that uses it.

Without the plugin, the game falls back to its blockout look (engine shapes and flat colours) and
plays the same. The art is a visual layer only: every collision box, navmesh and gameplay value
stays as it is, so the playtest results in `playtest-report.md` still hold.

## Layout

```text
<art root>                      default J:\ShadowGodsArt (SHADOWGODS_ART_ROOT)
  Source\Textures\              generate_textures.py output: T_<Name>_BC/_N/_ORM.png and T_<Name>_H.png (2048 px), manifest.json, _qa\, _previews\
  Source\Audio\                 generate_audio.py output: Music\, Ambience\, SFX\, UI\ (48 kHz WAV), manifest.json, _review\
  Plugins\ShadowGodsArt\        the content plugin the game mounts
    Content\Textures\           imported textures (BC1 colour, BC5 normals, BC7 linear ORM, G16 linear height)
    Content\Materials\          M_SG_Surface, M_SG_Terrain, M_SG_Kit, M_SG_Landform, MPC_SG_World and the instances
    Content\Audio\              the imported sounds (Music, Ambience, SFX, UI)
    Content\Characters\Mannequins\  the UE5 mannequin, its anim blueprint and animations, plus Anims\Guard\MM_Guard_Additive
  Builder\                      throwaway project the import runs in (safe to delete)
```

## Building it

Run these from any shell. The import runs in its own builder project, but an editor that mounts
the plugin holds its texture packages: close it before a run that includes the `textures` step
(`guard` and `audio` alone are safe with it open).

1. **Textures** (Python 3 with numpy, scipy and Pillow; about 10 minutes at 2048 px with 10 jobs):

   ```text
   python Game/Tools/art/generate_textures.py --out J:\ShadowGodsArt\Source\Textures --size 2048 --previews --jobs 10
   ```

   It writes 38 seamless, calibrated surfaces (see [Textures](#textures)). Each has a base colour,
   a DirectX-convention normal map, an ORM mask (AO, roughness, metallic) and a 16-bit height map,
   plus the QA report in `_qa` and, with `--previews`, a preview per set and a contact sheet in
   `_previews`. The run exits non-zero when a set leaves its QA band. Iterate at `--size 1024`
   (or 512); the bands are tuned for 2048.

2. **Plugin**:

   ```text
   Game\Tools\art\build_art.bat [art root]
   ```

   It imports the textures with the right compression and builds the materials and their
   instances. On the first run it also copies the mannequin from the engine's template resources
   (`%UE_ROOT%\Templates\TemplateResources\High\Characters`, default engine
   `J:\EpicGames\UE_5.8`). Re-running only re-imports textures whose PNGs changed.

3. **Mount it** for the editor, once per machine, then restart the editor:

   ```text
   setx UE_ADDITIONAL_PLUGIN_PATHS "J:\ShadowGodsArt\Plugins"
   ```

   `UE_ADDITIONAL_PLUGIN_PATHS` is the engine's own variable for extra plugin folders (separate
   several with `;`). The plugin is enabled by default once it's found. Editor builds honour the
   variable, including `-game`, `-server` and Play-In-Editor. A packaged build cooks the plugin's
   content into its pak, so it doesn't need the variable.

The log says `Art: ShadowGodsArt plugin found` when it's mounted. `-NoArt` forces the blockout look.
Art is skipped on dedicated servers and in `-nullrhi` runs.

## Rebuilding the plugin after the 2026-11 recalibration

The recalibrated texture sets (2026-11-29) and the v2 materials go into the plugin in one rebuild.
It changes the masters every instance depends on, so it runs with every editor closed.

**What changes:**
- **Textures:** the 38 recalibrated sets are re-imported, with their heights (`T_<Name>_H`, capped
  at 1024 px). New shared maps from `Game/Tools/art/shared_maps.py`, written to
  `<art root>\Source\Shared` when missing: `T_SG_Macro`, `T_SG_Grunge` and `T_SG_DetailNormal`.
  Also new: `T_Default_H`.
- **`M_SG_Surface` v2:** the layer stack is in `Game/Tools/art/material_layers.py`, one Custom node
  whose HLSL is compiled offline by the tests. Every v1 parameter keeps its name and meaning, and so
  do the `world` step's `Porosity`, `WetRoughness`, `EmissiveDay` and `EmissiveNight`. It adds:
  - a value-preserving dye (`DyeColor`, `DyeAmount`, `DyeValueMatch`, `ValueScale`);
  - macro variation and anti-tiling (switch `UseMacro`);
  - a detail normal (`UseDetail`);
  - vertex-mask edge wear and cavity dirt (`VertexMaskAmount`, 0 by default) and dirt at the
    foot of tall walls;
  - moss, dust and snow on up-facing parts;
  - wetness and puddles from `MPC_SG_World`, placed by the height map (`UseHeight`);
  - emissive scaled by `NightFactor`.

  The master reads `MPC_SG_World` itself, so the `world` step leaves it alone. `MI_<Name>` turn on
  the three switches and get moss, porosity and dust by texture category. `MI_Char_<Name>` and
  `MI_Glow_<Name>` keep them off.
- **`M_SG_Terrain`:** the darkening layer tints (`L0_Tint` was 0.62) are back to 1.
- **SGDE (`ue/import_meshes.py`, material version `sgde-materials-6`):**
  - `M_SG_Kit` v2 adds the same layers on top of its vertex masks and is flagged for Nanite,
    instanced and skeletal meshes. `M_SG_Landform` reads `Wetness` and `Snow`.
  - `MI_SGDE_<Family>` sample the new sets named in `blueprint/families.json` (brass, gilt, bronze
    and copper metals on Metal_Brass; verdigris and sheathing on Copper_Verdigris; envelopes on
    Envelope_Fabric; canvas on Canvas_Sailcloth; hull oak and tar on Wood_HullPlanks; whitewash
    and limewash; rope; limestone; glass).
  - Their tint clamp keeps the hue: brass used to come out `#a4a66a` instead of `#cfae6a`.
  - The Kittiwake's wale band uses the new `Paint_NavyWale` family (edge wear 0.08).
  - Every SGDE mesh is re-imported, with a Nanite fallback relative error of 0.5 (it was 0.05,
    `SGDE_NANITE_FALLBACK_ERROR`). The game runs Shader Model 6 with Nanite on, so the fallback is
    mostly the ray-tracing proxy.
  - The exception is the 29 meshes with complex collision: airship hulls, coasts and the gangway.
    Their collision is cooked from the fallback, so they keep 0.05
    (`SGDE_NANITE_COLLISION_FALLBACK_ERROR`); at 0.5 a 300 m coast's ground could move by more
    than a metre.
- **Game code** (`ShadowGodsArtSubsystem.cpp`, `ShadowGodsMeshBuilder.cpp`): builder surfaces that
  a new set covers are mapped onto it. Examples: `Stone_Masonry:Pale` to Limestone_PaleAshlar,
  `Plaster_Daub:Pale` to Plaster_Whitewash, `Roof_Slate:Copper` to Copper_Verdigris and
  `Metal_DarkSteel:Gold` to Metal_Brass. Other tints become dyes on a v2 master. The builder's
  default vertex colour is (255, 0, 0, 0), meaning no masks. The code works with either plugin
  version: a mapping applies only when its `MI_<Set>` exists, and a dye only when the master has
  `DyeAmount`.

**Before you start:**
- Close every Unreal editor: they all mount the plugin, because `UE_ADDITIONAL_PLUGIN_PATHS` is a
  user variable. That means the main copy, ShadowGodsReview and ShadowGodsDev.
- `-game` runs may continue, but a rendered one streams the plugin's textures and can make a save
  fail. Let it finish.
- No other art build or probe may be running.
- J: needs about 1.2 GB free for the backup.

**Run it** (from cmd, or from WSL at the repo root):

```text
Game\Tools\art\rebuild_all.bat
cmd.exe /c "$(wslpath -w Game/Tools/art/rebuild_all.bat)"
```

It does the following, in this order. Each step can also be run by hand:
1. It refuses to start if `wmic process where "name='UnrealEditor.exe'" get commandline` lists
   anything without ` -game`, or if an `UnrealEditor-Cmd.exe` is using `ArtBuilder`.
2. It stages the tools. It runs `robocopy <repo>\Game\Tools\art J:\ShadowGodsArt\Tools-staging\art /MIR /XD __pycache__`,
   then does the same for `shadow-god-design-engine`. `material_layers.py` must sit next to
   `import_art.py`, and `import_meshes.py` finds it at `..\..\art\`.
3. It makes the backup, once, in `J:\ShadowGodsArt\Backups\ShadowGodsArt-before-2026-11`. It
   copies `Plugins\ShadowGodsArt` with robocopy `/E`, then `Source\Design\Meshes\Airships` and
   `manifest.json`. The backup is kept outside `Plugins`, because a second copy of the plugin
   there would be mounted twice.
4. It runs SGDE in WSL, in the staged `shadow-god-design-engine`. Set
   `SG_REBUILD_SKIP_SGDE=1` to skip this step if you ran both commands yourself:
   - `python3 -m sgde build specs/airships/airship_kittiwake.json` takes about 80 s. It rebuilds
     the Kittiwake and her two screws: new `Paint_NavyWale` slot.
   - `python3 -m sgde hints` takes about 15 s. It rewrites every manifest entry's material hints
     (texture set, colour, texture means) from the current blueprint and the recalibrated PNGs.
     No mesh is rebuilt. A dry run on a copy of the manifest on 2026-11-30 changed 366 of its 369
     entries: new texture sets, means measured on the recalibrated PNGs, and the families' tags.
     A second run changes nothing.
5. It runs `build_art.bat` from the staging folder with `SHADOWGODS_ART_STEPS=textures,sky,world,meshes`
   and `SGDE_FORCE_REIMPORT=1`. All four steps run in one Unreal session: sky, textures and
   masters, instances, SGDE materials and meshes, then `world` (terrain wetness, glow tuning).
   If `M_SG_Surface`, `M_SG_Kit` or `M_SG_Landform` fails to compile, the run stops before that
   master is saved.
6. It runs the probe, `Game/Tools/art/probe_materials.py`, which is read-only. It checks:
   - that the masters read `MPC_SG_World` and have their parameters, switches and usage flags;
   - the new sets' instances and their switches, `MI_Terrain_Vale`'s `L0_Tint`, and the
     `MI_SGDE_` instances' texture sets, tints and edge wear;
   - the Nanite fallback error and fallback triangles of the Kittiwake and of the largest Nanite
     meshes with and without complex collision, and the Kittiwake's slots.

   The last line is `[probe] RESULT: OK`.

**How long:** about 1.5 to 2 hours (estimates from the 2026-11-29/30 build logs).
- The `textures` step takes 15 to 30 minutes: 152 PNGs at 2048 px, BC7 encoding, and compiling the
  v2 masters' shaders and their two switch permutations.
- The forced SGDE re-import takes 60 to 80 minutes for 369 assets:
  - airship hulls about 45 s each;
  - landscape and coast meshes about 20 s each;
  - gear a few seconds each.
- The probe takes a couple of minutes.

**Verify:**
1. `rebuild_all` ends with `rebuild_all: OK`. Each step's details are in
   `J:\ShadowGodsArt\Builder\Saved\Logs\build_art.log` and `probe_materials.log`.
2. Build the game's editor target in every copy you will run (`Saved\build-editor.bat` in that
   copy). The dyes, the surface mapping and the builder's vertex colours are game code.
3. Take the review shots in the review copy, `J:\Unreal Projects\ShadowGodsReview`, once it is built:

   ```text
   cd "/mnt/j/Unreal Projects/ShadowGodsReview"
   SG_ARGS="-SGArtReview=galeport_ferry+galeport_square+galeport_harbor+galeport_windhall+galeport_cliffs+galeport_lineup_heroes+town_square+town_west_street+barrow_hall+lineup_heroes+horizon_east+rain+night" WSLENV=SG_ARGS cmd.exe /c "Saved\\run-review.bat matreview"
   ```

   The screenshots land in `Saved\Screenshots\WindowsEditor\artreview_*.png`. Check that:
   - Galeport's ashlar and whitewash read pale, near `#c9bfa9` and `#dcd6c8`;
   - the domes read verdigris;
   - brass reads as a warm metal with bright highlights;
   - the Kittiwake's wale band is navy, not lilac;
   - the Vale's grass is no longer a dark mauve carpet;
   - builder meshes show no blanket edge brightening;
   - in `rain`, surfaces darken and level ground gets puddles;
   - at `night`, windows and candles glow and fade by day.

**Rolling back:**
- **The plugin:** close the editors, then run
  `robocopy J:\ShadowGodsArt\Backups\ShadowGodsArt-before-2026-11\ShadowGodsArt J:\ShadowGodsArt\Plugins\ShadowGodsArt /MIR`.
  This restores the v1 masters, instances, textures and meshes together.
- **SGDE:** copy the backup's `Design\Meshes\manifest.json` and `Design\Meshes\Airships\` back
  into `Source\Design\Meshes`.
- **The source PNGs** from before the recalibration are in
  `J:\ShadowGodsArt\Source\Textures_backup_2026-11-29`. You only need them to rebuild the old
  look from scratch, because the plugin backup already holds the imported textures.
- **The game code** needs no rollback: it works with either plugin.
- **After a partial run:**
  - A master that failed to compile is never saved. The plugin then has the new textures under the
    old masters and instances, which is still consistent.
  - A run that stopped during the meshes step can simply be run again.

**Known limits:**
- `MPC_SG_World.Dust` defaults to 0.2 and nothing drives it yet, so level tops get a dust film of
  about 10%. `Snow` and `SnowLineZ` are not driven either, so there is no weather snow until the
  sky director sets them.
- `VertexMaskAmount` stays 0 on `M_SG_Surface` instances. Builder meshes carry no masks, and an
  older game binary still writes white vertex colours. Set it to 1 on instances whose meshes
  carry SGDE masks.
- Some builder names are shared between materials, so the game can't map them by name. Galeport's
  canvas and envelopes are `Cloth_Rough:Pale`, as are two robes. Its rope is `Cloth_Rough:Umber`,
  as are awnings and sackcloth. They get dyes for now: `Pale` is canvas cream `#d0c4a8`. To give
  them Canvas_Sailcloth, Envelope_Fabric and Rope_Hemp, the call sites in
  `ShadowGodsSliceArtGaleport.cpp` (`Canvas`, `Rope`, `FAirship::Envelope`) must name those sets.

## Textures

`Game/Tools/art/generate_textures.py` builds every set from periodic noise, cells, row layouts and
scattered shapes; no reference pixels are used. Layouts are in centimetres, so `--size` changes
only the resolution.

| Group | Sets (tile in cm) |
|---|---|
| Ground | Ground_Mud 300, Ground_AutumnGrass 400, Ground_Cobble 240, Ground_Scorched 300, Ground_ForestFloor 300, Snow_Drift 400 |
| Stone | Stone_Masonry 300 (Vale fieldstone), Stone_Rock 400, Limestone_PaleAshlar 300, Limestone_PaleNatural 400, Rock_Strata 600 |
| Wood, roofs, walls | Wood_Planks 200, Wood_Bark 150, Wood_HullPlanks 300, Roof_Slate 200, Roof_Thatch 200, Copper_Verdigris 200, Plaster_Daub 250, Plaster_Whitewash 250 |
| Metal | Metal_DarkSteel 100, Metal_RustIron 100, Metal_Brass 50, Metal_ChainMail 10 |
| Fabric | Cloth_Rough 50 (plain wool), Cloth_Linen 25, Cloth_Twill 40, Cloth_Velvet 50, Canvas_Sailcloth 100, Envelope_Fabric 400, Leather_Worn 80, Rope_Hemp 10 |
| Organic, foliage, glass | Bone_Aged 60, Fur_Coarse 60, Skin_Stylised 30, Hair_Strands 20, Foliage_Autumn 200, Foliage_Dark 200, Glass_Leaded 60 |

**Per-continent sets.** Each kingdom adds its sets in its own module,
`Game/Tools/art/textures/<continent>.py` (`ashveil.py`, `thistlewind.py`, `tidemarch.py`,
`sunwound.py`; empty until the continent's kit package fills them), never in
`generate_textures.py`:
- A module writes a material function like the built-in `m_*` ones and calls
  `register_set(Spec(...))` at import time; `from generate_textures import ...` gives it the
  helpers. The docstring of each module has a template.
- The generator imports every `textures/*.py` (in file-name order; names starting with `_` are
  skipped) after its built-in catalogue, in the main process and in every worker. The built-in sets
  and their order never change. The extra sets follow them in `manifest.json` and on the contact
  sheet, and `--only` and `--qa` accept their names.
- `register_set` refuses a name that is already taken (built-in or another module's), a name that
  is not `Category_Variant`, an unknown family and a missing material function. An error in a
  module stops the run, so a set never drops out of the manifest without a word.
- `--selftest` loads a throwaway module from a scratch folder and builds its set, besides checking
  the catalogue.

**Calibration.** The dark mood comes from the lighting, not from the albedo. Each set belongs to a
family, and after its material function runs, a monotone, chroma-preserving remap puts the luma
(sRGB-weighted, 0-255) of its dielectric pixels on the set's p5 / p50 / p95 targets:
- standard: p5 at least 50, p95 at most 220 (grass and earth p50 85-110, fieldstone 110-130,
  wood 95-120, bone 150-172; cloth and velvet are light neutrals for tinting);
- dark: floor 30 (tar p50 40-56, slate 74-92, bark, fur, leather, conifer, scorched earth, the
  forest floor, blackened oxide, glass);
- bright: p95 at most 240 (limestone 166-205, whitewash 202-222, snow 212-230, canvas, envelope dope);
- metals: metal pixels hold F0. Steel and iron are sRGB 140-180, brass 200-230, copper 195-230, and
  tarnish never goes below 135. Blackened steel is a dielectric oxide (metallic 0) over bright
  steel, which shows on ridges, scratches and rubbed patches. Rust and verdigris are dielectric.

Baked cavity darkening in the base colour is capped at 15 %; the rest of the occlusion is in ORM.R.

**Scale.** The fine-detail sets (grass, thatch, fur, conifer needles, cloth) carry their value in
clumps, courses, locks and mottling (5-100 cm). Single blades, straws and strands vary by only a
few percent, so the sets still read at 5-20 m. Every normal map is low-passed by 0.75 px, can add
a macro relief term that survives the mips, and is soft-clamped at 50 degrees (cloth 40, chainmail
60). The cloth sets have real thread pitches (wool 0.1 cm, twill 0.07 cm, linen 0.05 cm); the
weave fades out at sizes that can't resolve it, instead of aliasing.

**Height maps.** `T_<Name>_H.png` is 16-bit linear, 0-1 over the set's own relief. Its span in
centimetres is `heightSpanCm` in `manifest.json`. It's meant for height-based blending and puddles;
the materials don't sample it yet.

**QA.** Every run measures every set and writes `_qa/qa_report.md` and `_qa/qa_report.json`:
- luma p5 / p50 / p95 of the dielectric pixels against the set's band, plus black and white
  clipping (the share darker than sRGB 30 and brighter than 240);
- the F0 value of the metal pixels;
- roughness p5 / p50 / p95 and a five-bin histogram against the set's roughness band;
- normal slope p50 / p95 against the set's limits;
- luminance energy per band of wavelength (above tile/4, tile/4 to tile/32, below tile/32). The
  finest band may hold at most 60 % (Metal_ChainMail is exempt: its rings are that band), and the
  fine-detail sets need at least 20 % in the middle band;
- seams.

`--qa <folder> [--report-dir <dir>] [--previews]` measures an existing folder (a backup, for
example) the same way. Like a generation run, it exits non-zero when a set leaves its band.

**Previews.** Each `_previews/<Name>.jpg` shows the four maps, a luma histogram over the set's band,
and an engine-like lit render seen from 1 m, 5 m and 20 m. The render assumes a 1280 px wide,
90-degree view, filters the maps by area as the mips do, and uses an ACES-like tone curve with an
exposure that puts an 18 % grey card at sRGB 118. The contact sheet shows the base colour and the
three lit views of every set. Metals look darker in the preview than in the engine, because the
preview has a uniform sky and nothing else to reflect.

**Import.** `build_art.bat` (step `textures`) imports base colour as sRGB `TC_Default` (BC1),
normals as BC5, ORM as linear BC7, and heights as linear greyscale (`TC_Grayscale`, uncompressed
G16). ORM used to be BC1, which made AO, roughness and metallic bleed into each other. The
materials sample ORM with a Linear Color sampler, which a BC7 texture requires.

**Limits.**
- The game code still asks for the older names. `ShadowGodsArtSubsystem.cpp` maps the unambiguous
  ones onto the new sets: Galeport's ashlar `Stone_Masonry:Pale`, its brass
  `Metal_DarkSteel:Gold`, its roofs `Roof_Slate:Copper`, whitewash and the Greyspire's limestone.
  The other tints are dyes on a v2 master. Canvas (`Cloth_Rough:Pale`) and rope
  (`Cloth_Rough:Umber`) share their names with clothing, so they wait for their call sites (see
  [Rebuilding the plugin after the 2026-11 recalibration](#rebuilding-the-plugin-after-the-2026-11-recalibration)).
- Rope_Hemp needs tubes with U normalised to the circumference. Envelope_Fabric assumes U runs along
  the envelope. Rock_Strata expects V to point up in the world.
- Skin_Stylised and Hair_Strands are tiling detail sets, not authored character textures.
  Metal_ChainMail needs normal-to-roughness mip filtering (not set up yet) to turn into a sheen at
  range.

## Where the look comes from

- **Style:** `.sources/images` (local-only reference art) gave the mood and palette:
  - low-key, with a third to half of each image near black;
  - muted saturation;
  - warm ember, sickly green and cold blue accents that come from light, not from surfaces.

  The textures are procedural; no reference pixels are used, since those images are third-party
  artwork.
- **Materials:**
  - `M_SG_Surface` takes `BaseColorTex`, `NormalTex`, `ORMTex`, `UVScale`, a `Color` tint,
    `RoughnessScale`, `MetallicScale`, `NormalStrength` and `EmissiveColor`. Since v2 it also takes
    `HeightTex` and the dye, macro, detail, vertex-mask and weather parameters of
    `Game/Tools/art/material_layers.py` (see the rebuild section above). World instances
    (`MI_<Name>`) expect UVs in centimetres; `MI_Char_<Name>` suit the mannequin's UVs.
  - `M_SG_Terrain` blends five layers by vertex colour: autumn grass as the base, then R mud,
    G cobbles, B scorched earth and A forest floor. Height-based sharpening and a large-scale
    brightness variation break up tiling. The layer tints are neutral (1) since the recalibration.
- **Level** (`FShadowGodsSliceArt`, built at load from the blockout's recorded layout):
  - a blended terrain that follows the slice's ground height: level where people walk, rolling
    hills between, the Vale's wooded sides rising to the boundary, and beyond it foothills and
    ridged mountains about two and a half kilometres out (coarser rings, steep flanks bare rock).
    Corvane Keep stands on a butte on the northern skyline. When the plugin has the generated
    horizon (SGDE's `mountain_panorama`, `/ShadowGodsArt/Meshes/Landscape/SM_Horizon_Vale_*`;
    see `Game/Tools/shadow-god-design-engine/README.md`), it replaces those rings: true-distance
    eroded ranges in bands out to 80 km, with the Greyspire's sister stacks. A wooded rim runs
    from the Vale's sides into the horizon's inner edge 1.5 km out, and Corvane Keep stands on the
    horizon's spur about 5.7 km north, its plan at true scale and its height drawn up by half, with
    a ride left open through the northern forest so it shows from Millhaven
    (`HorizonInnerRadius`, `HorizonInnerHeight` and `CorvaneSpurSummit` in
    `ShadowGodsSliceLayout.h` must match the horizon's spec). The far
    landscape, its pine stands and outcrops use lighting channel 1 (the sun and moon light both
    channels; see "Lighting, sky and weather");
  - scrub, copses, fields with hedgerows and scarecrows, farmsteads (thatched farmhouses, barns,
    haystacks, paddocks, carts), the windmill on its hill, a gallows and a wayside shrine;
  - Millhaven's citadel on a crag at the town's heart: dark rock under dressed masonry, a paved
    terrace with a crenellated parapet, a grand stair of forty steps down to the square between
    balustrades and braziers on plinths; on the terrace, a crenellated curtain wall on a battered skirt with
    machicolations, four round corner towers and a gatehouse (portcullis down, braziers, the king's
    banners), all under slate needle spires with gilded finials; inside, a gothic keep - a nave with
    aisles and flying buttresses, a polygonal apse, twin belfry towers and a rose window on the
    west front, and a lantern tower carrying the tallest spire (about 64 m). Its lancets glow a
    cold violet;
  - the walled town around it (`ShadowGodsSliceArtTown.cpp`): a sixteen-sided wall with a
    crenellated walk, round towers with slate caps and a gatehouse on each road (the passage under
    a pointed arch, portcullis raised, the king's banners, lanterns); rows of one- to three-storey
    houses along every street, planned by `ShadowGodsSliceTown` - jettied half-timbering in five
    limewashes, shops with awnings, counters and hanging signs, stone houses with crow-stepped
    gables, dormers and chimneys; the guildhall (an arcade, lit lancets, a bell turret), the
    tavern and the chapel; the square's stalls, fountain, shrine and banners, the well, lamp posts,
    clutter and yard trees. Big windows use `Glow_Candle:Dim` (a `:Dim` or `:Faint` suffix dims any
    `Glow_` surface instead of tinting it);
  - the Sunken Field's headstones, ringed crosses, soldiers' graves, broken columns, rusted blades
    and tattered standards;
  - Thornhollow's gnarled autumn trees and undergrowth;
  - Duskwatch's buttressed platform, ruined tower, rune circle, braziers and violet standards;
  - the barrow's ruined masonry, flagstones, sarcophagus, skull piles and banners bearing Antiga
    Alexandria's crescent-and-star;
  - the eclipse and its corona (drawn by the sky dome; see "Lighting, sky and weather").
- **Characters** (`UShadowGodsCharacterArtComponent`): the mannequin, dressed from the generated
  gear kit (the SGDE toolkit, `Game/Tools/shadow-god-design-engine`, specs in `specs/gear`,
  `specs/heads` and `specs/garments`):
  - **Body and undersuit.** `SKM_SGBody_<Manny|Quinn>` is the mannequin split into one material
    slot per body region. Skinned garments (`SKM_Garment_<Body>_Tunic`, `_Trousers`, `_Boots`) on
    the same skeleton follow it with `SetLeaderPoseComponent`; the regions they cover are hidden
    (`ShowMaterialSection`), and each look dresses them in blueprint material families
    (`MI_SGDE_<Family>`). The garments' importer is `sgde/skinning_ue.py`.
  - **Rigid pieces** (`/ShadowGodsArt/Meshes/Gear/SM_Gear_*`): helmets and hats, stylised heads
    with hair and beards (the mannequin's head is hidden under them), skulls, beast heads, hoods
    and masks, armour plates, belts and straps, split skirt and coat-tail panels on the thigh
    bones, capes, weapons at rest angles from the idle pose, and shields. Where each attaches
    (bone, transform, per body and side) and what every look wears come from one generated table,
    `Private/Art/ShadowGodsGearKitTable.inl` (`python3 -m sgde.generators.gear_table`, from the
    SGDE manifest and `specs/gear/_looks.json`).
  - **Looks** (`Public/Art/ShadowGodsCharacterLook.h`). Each archetype (a `ClassID`, an `EnemyID`
    or an NPC's `ArtLook`) registers its look with `ShadowGodsLooks::Register` from its own
    content's file, `Private/Art/Looks/ShadowGodsLooks_<Continent>.cpp`
    (`ShadowGodsLooks_Classes.cpp` holds the playable classes), so a continent never edits a
    shared file. A look holds the procedural fallback (surfaces, weapons, headgear, scale) and, in
    `KitLook`, the gear-kit look it dresses in (by default its own archetype's). A new NPC can
    therefore wear an existing kit look, scaled as a dwarf, until its own is generated.
    `ShadowGods.Art.LookRegistryResolves` checks that every class, enemy and kit look resolves.
  - **Races** choose the head (a dwarf's broad face and braided beard, an elf's pointed ears, a
    halfling's rounder face) and keep its true proportions whatever the body's race scale.
  - **Fallbacks.** Without the garments the plain mannequin is dressed in the garments' cloth
    families; when any kit piece is missing the look reverts to the earlier procedural one (shapes
    built at load time, a tinted mannequin). `-NoGearKit` forces that procedural look.
  - `python3 -m sgde.generators.gear_preview all` renders every look on the idle-posed body
    (`<art root>/Source/Design/previews/gear`) before Unreal sees it.

  Animation follows replicated gameplay state:
  - attack swings are time-stretched so the impact lands when the hit does, while the weapon
    glows;
  - a raised guard plays `MM_Guard_Additive` over the walk (arms only, so the legs keep moving)
    and swings the shield upright in front of the fist; blocked hits throw sparks
    (`AShadowGodsImpactFlash`: orange on a block, white-gold on a perfect block, a red spray on a
    guard break), and a perfect block makes the shield flare;
  - sprinting plays the run cycle faster, so the feet keep up;
  - dodges dash;
  - death plays the mannequin's short death reaction, then a ragdoll (`PA_Mannequin`) takes over
    halfway through and finishes the fall with the clip's momentum; a revived character gets its
    mesh back on the capsule;
  - a hit flashes the body, and a stagger glows yellow.

## Lighting, sky and weather

### Renderer

`Config/DefaultEngine.ini` runs DirectX 12 at Shader Model 6 with hardware ray tracing:
- **Lumen** does global illumination and reflections on hardware ray tracing (inline ray
  tracing; procedural meshes are in the ray-tracing scene through
  `r.RayTracing.Geometry.ProceduralMeshes`, on by default). Ray hits are lit from Lumen's surface
  cache (`r.Lumen.HardwareRayTracing.LightingMode=0`). The level's `UProceduralMeshComponent`s
  have no surface-cache cards, so a ray that leaves the screen and lands on one brings back sky
  occlusion but no bounce; on-screen bounce comes from Lumen's screen traces. **Hit lighting**
  (`LightingMode=1`), which lights every hit from its material and would give procedural meshes
  full bounce, removes the GPU device on NVIDIA driver 566.36 (`DXGI_ERROR_DRIVER_INTERNAL_ERROR`
  while creating the material hit-shader pipeline, which UE 5.8 compiles with NVAPI
  shader-execution-reordering and cluster-ops extensions). Try it again after a 2025 driver
  update: `r.Lumen.HardwareRayTracing.LightingMode 1` in the console, then in `DefaultEngine.ini`.
  Static (Nanite) meshes with distance fields and cards get full surface-cache bounce either way.
- **Virtual shadow maps** for the sun and the moon.
- **Mesh distance fields** stay on for the static (Nanite) meshes still to come.
- **Skin cache** shaders, which put skinned characters into the ray-tracing scene.
- No static lighting (`r.AllowStaticLighting=False`): everything is lit at runtime.

The log confirms it: `Using Highest Feature Level of D3D12: SM6` and `Ray tracing is enabled`.
The first rendered launch after this change compiles many shaders (allow 30 minutes or more).
`-nullrhi` runs (tests, headless autoplay) and dedicated servers render nothing and are unaffected.

### The sky director

`AShadowGodsSkyDirector` (`World/ShadowGodsSkyDirector.cpp`) replaces the old fixed sun, its two
shadowless fill lights and the brown-mauve grade. It is client-side (never on a dedicated server
or in `-nullrhi` runs) and reads the replicated clock and weather from `AShadowGodsGameState`
(see `playing-and-testing.md`, "Time of day and weather"). Every frame it drives:

- **The sun:** atmosphere light 0, in physical units (100,000 lux above the atmosphere). Its colour
  is set near white (#FFF5EC); the sky atmosphere dims and reddens it near the horizon, so dawn
  and dusk are warm on their own. It turns in 0.1° steps, because every turn invalidates its
  virtual shadow map pages. Overcast hides its disc (85% dimmer, shadows softened up to an 8°
  source); it stops casting below the horizon.
- **The moon:** atmosphere light 1, cool (#CFDBFF), 0.35 lux, with a slightly enlarged disc. It is
  the key light and casts shadows only once the sun is 6° below the horizon.
- **Lumen GI and the real-time sky light** fill the shade: no fill lights. The sky light's lower
  hemisphere is the Vale's average ground (#4E4A3E); it lifts a little at night and under
  overcast. Cloud ambient occlusion is off, because the real-time capture already sees the
  clouds.
- **The sky atmosphere** (default Rayleigh; Mie haze rises with fog, overcast and low sun), the
  **volumetric clouds** (the engine's `m_SimpleVolumetricCloud`: `Cloud_GlobalCoverage`,
  `Cloud_GlobalDensity` and `StormClouds` follow the weather; the layer sits 0.9-1.5 km up and
  towers to 9 km in storms; the sun and moon cast cloud shadows) and the **height fog** (a thin
  haze, thicker at dawn and dusk and in rain; a second layer of ground mist on clear nights and
  mornings that becomes the fog of foggy weather; volumetric fog for light shafts; its colour comes
  from the sky atmosphere, plus a faint glow of the sun). Under a full cloud deck the sky and the
  aerial perspective are pulled from blue towards grey.
- **Exposure:** histogram auto exposure around a target per mood (table below): the meter may
  brighten a dark view by up to 1.5 EV (shade, the barrow) or darken it by 0.75 EV, so night stays
  dark and noon bright; a jump in time or weather snaps it. Local exposure (shadow contrast 0.65,
  highlight contrast 0.75) keeps shaded facades and lit windows readable without fill lights.
- **The grade:** neutral by day (materials are judged at noon), warm keys against cool shadows at
  dawn and dusk, cool desaturated shadows at night (lamps keep their colour), muted and softer in
  overcast, rain and fog, contrasty in storms. No global tint.
- **Storm lightning:** a strike flashes a cold light from the sky (a few times the scene's light)
  with a return stroke and an afterglow, floods the sky light and the rain, and sets
  `Lightning` in `MPC_SG_World`. Strikes come from the weather's seed and the server time, so every
  player sees the same ones.

| Mood | Sun | Exposure target (EV100) |
|---|---|---|
| Night | below -12° (the moon is the key) | -0.5 to 0 |
| Twilight | -8° to -2° | 2-7 |
| Dawn and dusk | -2° to +4° | 7-9.7 |
| Morning and afternoon | 15-22° | 12.4-13.3 |
| Noon | 38° | about 14.3 |
| Fog | | 1.2 lower by day |
| Overcast | | 3.5 lower by day |
| Rain / storm | | 4.3 / 4.8 lower by day |

### What the plugin adds

`SHADOWGODS_ART_STEPS=sky` builds the sky's own assets (new assets only, so it is safe while an
editor has the plugin open):
- `MPC_SG_World`: the time and weather the materials read. Scalars `NightFactor` (0 by day, 1 at
  deep night), `Wetness`, `Puddles`, `RainIntensity`, `Lightning`, `WindStrength`, `Snow`,
  `SnowLineZ`, `Dust`; vector `WindDir`. Missing parameters are appended; existing ones (and the
  ids materials reference them by) are kept.
- `M_SG_SkyDome` with `T_SG_Starfield` (a 4096x2048 equirectangular star map, 9000 stars drawn
  round on the sky) and `T_SG_SkyBand` (the galaxy's faint band), both generated by the import
  script into `<art root>\Source\Sky`. The dome is an `IsSky` sphere 200 km out: with it in the
  scene the sky atmosphere no longer draws sky pixels itself, so the material draws the atmosphere
  (`SkyAtmosphereViewLuminance`), the sun's and moon's discs, the stars and the band turning about
  the celestial pole at night, and **the eclipse**: a dark disc in the northern sky (the direction
  and size of `ShadowGodsSliceLayout::EclipseCenter`) behind the clouds, with a corona of
  streamers that keeps its apparent brightness by day and by night. The level's old eclipse mesh
  (1.5 km away, below the clouds) is only built when the dome is missing.
- `M_SG_Rain`: translucent streaks for a camera-following rain mesh of 2600 quads. The vertex
  shader wraps them in a 30 x 30 x 18 m box around the camera, anchored to the world so they fall
  past it, and opens each one towards the camera; the wind slants them in storms.

`SHADOWGODS_ART_STEPS=world` wires `MPC_SG_World` into the existing `M_SG_Surface` and
`M_SG_Terrain` without rebuilding them (a graph that already reads the collection is left alone;
the `textures` step runs it again after rebuilding the masters). `M_SG_Surface` v2 reads the
collection itself, with the same parameters and responses plus puddles, so today the step wires
only `M_SG_Terrain` and tunes the glow instances:
- **Wet surfaces:** `Wetness` darkens the base colour (to 55-100% by a per-material `Porosity`,
  default 0.5) and drops roughness towards 0.1, less on walls than on level ground.
- **Night glow:** the emissive is scaled from `EmissiveDay` to `EmissiveNight` by `NightFactor`
  (both 1 on the master, so characters' and effects' glows are untouched). Each `MI_Glow_*`
  instance gets an `EmissiveNight` that brings its brightest channel to about 0.9 cd/m² (2-3 EV
  above the night exposure's mid-grey: windows glow without clipping) and an `EmissiveDay` of 35%
  of that.
- **Wet roughness:** `WetRoughness` is 0.1 on `M_SG_Surface` and 0.3 on `M_SG_Terrain` (glossy wet
  ground reads as snow from afar).

This step changes existing assets, so no editor or game may have the plugin's materials loaded
(Windows refuses to replace an open package: `Error saving ... M_SG_Surface.uasset`).

Without the plugin the sky atmosphere draws a plainer sky (no stars, no rain, no wet surfaces),
with the same sun, moon, clouds, fog and grade; the blockout's eclipse spheres sit in the same
direction beyond the clouds.

## Audio

Every sound is synthesised by `Game/Tools/audio/generate_audio.py` (numpy and scipy only; no
samples, nothing downloaded): 47 sounds in 87 files, about 105 MB of WAV.

| Folder | Sounds |
|---|---|
| Music | exploration (128 s), combat (96 BPM, 80 s) and boss (112 BPM, 69 s) loops in D minor / Phrygian; death, victory, quest and level-up stingers |
| Ambience | open-land wind, village, forest and barrow beds (60 s loops); a positional fire crackle |
| SFX | light and heavy swings; flesh, armour and bone hits; shield, weapon and perfect blocks; guard break; dodge; dirt and stone footsteps; jump, land, body fall, stagger; beast roars and growls, undead groans, three deaths; spell charge, release and impact; heal, ward, shadow step; potion, shrine, coins |
| UI | click, confirm, error, talent unlocked |

Most effects come in 2 to 6 variants, and the game picks one at random with a little pitch
variation.

**Per-continent sounds.** Each kingdom adds its music set (`Music_<C>_Explore`, `_Combat`, `_Boss`,
with `<C>` = AV, TM, TW or SW) and its ambience beds (`Amb_<Zone>`) in its own module,
`Game/Tools/audio/kingdoms/<continent>.py`, never in `generate_audio.py`:
- A module writes a render function like the built-in ones and calls `register_sound(name,
  category, channels, loop, variants, loudness, fn, description, cost=...)` at import time, with
  the fields of a `CATALOG` entry. The docstring of each module has a template.
- The generator imports every `kingdoms/*.py` (in file-name order) after its built-in catalogue,
  in every worker too. The built-in sounds and their order never change; the extra sounds follow
  them in `manifest.json`, and `--only` accepts their names.
- `register_sound` refuses a taken name and fields the renderer can't use (category, channels,
  variants, loudness). `--selftest` also loads and renders a throwaway module.
- `review_audio.py` holds exact integrated targets only for the built-in music loops; a new
  `Music_<C>_*` loop is measured but not held to a target until its name is added to
  `INTEGRATED_TARGETS` there. `Amb_*` beds get the ambience target automatically.

How the sounds are built:
- **Synthesis:** anti-aliased oscillators, formant filters for the choir and creatures, and modal
  synthesis for metal, bells and wood.
- **Space:** synthetic convolution reverbs (stone hall, cave, open air).
- **Loops:** rendered circularly, so they repeat without a seam.
- **Mastering:**
  - impacts are peak-normalised to keep natural transients;
  - music, ambience and sustained sounds are loudness-normalised: exploration −23 LUFS, combat
    −19, boss −18, ambience −28.

Building and checking the sounds:
1. **Generate them:**
   `python3 Game/Tools/audio/generate_audio.py [--out <art root>/Source/Audio] [--only A,B] [--jobs N]`.
   This takes about 2 minutes with 12 jobs and is deterministic for a given `--seed`.
2. **Measure them:** `python3 Game/Tools/audio/review_audio.py` checks every file and writes
   contact sheets (waveform and spectrogram per file) and `metrics.md` to `Source/Audio/_review`.
   It exits non-zero if any check fails:
   - sample and true peak;
   - DC offset;
   - BS.1770 loudness against each category's target;
   - loop seams;
   - leading silence and clean tails;
   - stereo correlation;
   - spectral balance.
3. **Import them:** `build_art.bat` imports them into `/ShadowGodsArt/Audio/<Folder>/` and marks
   the loops. `SHADOWGODS_ART_STEPS=audio` runs only that step, which is safe while an editor has
   the plugin open.

In the game (client-side, nothing on a dedicated server):
- **`UShadowGodsAudioSubsystem`:** loads the library and plays sounds on four buses (music,
  ambience, effects, interface), each with its own volume console variable.
- **`UShadowGodsCharacterAudioComponent`:** voices each character from replicated state, so every
  client hears the same fight.
- **`UShadowGodsMusicDirector`:** switches between exploration, combat and boss music with
  crossfades, follows the area with the ambience, plays stingers, and answers HUD messages and
  menu keys.

Without the sounds the game is simply silent. `playing-and-testing.md` ("Sound") covers the
volume variables, `-SGAudioLog` and `-SGAudioCapture`.

Limits:
- It's synthesised: the choir is a synthetic choir, and the creature voices are the weakest
  sounds.
- Nobody has judged it by ear yet. Quality has been checked only with the measurements above, by
  recording the in-game mix, and through rendered playthroughs:
  - −22 LUFS integrated;
  - peaks under −0.5 dBTP;
  - nothing clipped.

## Reviewing it

`-SGArtReview` (development builds) lines up every class, race and enemy, flies a camera through
the slice and saves screenshots (`Saved/Screenshots/<platform>/artreview_*.png`). It then quits.

```text
UnrealEditor.exe <path>\ShadowGods.uproject -game -windowed -ResX=1280 -ResY=720 -skipmenu -SGArtReview
```

`-SGArtReview=<text>` keeps only the shots whose name contains the text, for example `lineup`,
`guard` (the heroes with their guard up, and one of each block outcome's sparks), `death` (the
enemy lineup killed: mid-fall, lying still six seconds later, then revived), `town` (the town
from the road, the air and straight down - `town_map` is its plan - its wall, gates, streets
and landmarks), `castle`, `horizon` or `barrow`. Join several with `+` to keep any of them, for
example `-SGArtReview=horizon+overview+town_square`.
Add `-ArtGizmos` to draw bone axes on the characters, for tuning where gear attaches.
