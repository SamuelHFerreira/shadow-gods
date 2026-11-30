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
    Content\Materials\          M_SG_Surface, M_SG_Terrain and their instances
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
- The game code still asks for the older sets with multiply tints. For example, Galeport's ashlar is
  `Stone_Masonry:Pale`, its brass is `Metal_DarkSteel:Gold` and its canvas is `Cloth_Rough:Pale`.
  The new sets have to be mapped there, and tints below 0.5 still darken the calibrated textures.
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
    `RoughnessScale`, `MetallicScale`, `NormalStrength` and `EmissiveColor`. World instances
    (`MI_<Name>`) expect UVs in centimetres; `MI_Char_<Name>` suit the mannequin's UVs.
  - `M_SG_Terrain` blends five layers by vertex colour: autumn grass as the base, then R mud,
    G cobbles, B scorched earth and A forest floor. Height-based sharpening and a large-scale
    brightness variation break up tiling.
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
    landscape, its pine stands and outcrops use lighting channel 1, lit by the sun alone, so the
    fill lights don't flatten it;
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
  - the eclipse and its corona.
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
