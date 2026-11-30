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
  Source\Textures\              generate_textures.py output: T_<Name>_BC/_N/_ORM.png (2048 px), manifest.json, _previews\
  Source\Audio\                 generate_audio.py output: Music\, Ambience\, SFX\, UI\ (48 kHz WAV), manifest.json, _review\
  Plugins\ShadowGodsArt\        the content plugin the game mounts
    Content\Textures\           imported textures (BC7 colour, BC5 normals, linear masks)
    Content\Materials\          M_SG_Surface, M_SG_Terrain and their instances
    Content\Audio\              the imported sounds (Music, Ambience, SFX, UI)
    Content\Characters\Mannequins\  the UE5 mannequin, its anim blueprint and animations, plus Anims\Guard\MM_Guard_Additive
  Builder\                      throwaway project the import runs in (safe to delete)
```

## Building it

Run these from any shell. The Unreal editor may stay open, because the import runs in its own
builder project.

1. **Textures** (Python 3 with numpy, scipy and Pillow; about 10 minutes at 2048 px):

   ```text
   python Game/Tools/art/generate_textures.py --out J:\ShadowGodsArt\Source\Textures --size 2048 --previews
   ```

   It writes 20 seamless dark-fantasy surfaces (ground layers, masonry, rock, wood, bark, slate,
   thatch, plaster, steel, rusted iron, leather, cloth, bone, fur, two foliage types). Each has a
   base colour, a DirectX-convention normal map and an ORM mask (AO, roughness, metallic), plus a
   contact sheet in `_previews`. `--size 1024` makes a lighter set.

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
    Corvane Keep stands on a butte on the northern skyline. The far landscape, its pine stands
    and outcrops use lighting channel 1, lit by the sun alone, so the fill lights don't flatten it;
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
and landmarks), `castle`, `horizon` or `barrow`.
Add `-ArtGizmos` to draw bone axes on the characters, for tuning where gear attaches.
