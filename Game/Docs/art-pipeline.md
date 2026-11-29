# Art pipeline

The vertical slice's look is generated, not hand-modelled:
- procedural PBR textures;
- meshes built in code at load time;
- Epic's UE5 mannequin, dressed per class and enemy.

The heavy part (about 0.5 GB of textures plus the mannequin) lives **outside the repository** in a
content plugin, `ShadowGodsArt`. The game finds that plugin through an environment variable. The
repository holds only the scripts that build it and the code that uses it.

Without the plugin, the game falls back to its blockout look (engine shapes and flat colours) and
plays the same. The art is a visual layer only: every collision box, navmesh and gameplay value
stays as it is, so the playtest results in `playtest-report.md` still hold.

## Layout

```text
<art root>                      default J:\ShadowGodsArt (SHADOWGODS_ART_ROOT)
  Source\Textures\              generate_textures.py output: T_<Name>_BC/_N/_ORM.png (2048 px), manifest.json, _previews\
  Plugins\ShadowGodsArt\        the content plugin the game mounts
    Content\Textures\           imported textures (BC7 colour, BC5 normals, linear masks)
    Content\Materials\          M_SG_Surface, M_SG_Terrain and their instances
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
  - a blended terrain;
  - rock cliffs and distant mountains;
  - Millhaven's half-timbered houses (some windows lit), a windmill with turning sails, the
    trader's stall, the well, the shrine and lantern posts;
  - the Sunken Field's headstones, ringed crosses, soldiers' graves, broken columns, rusted blades
    and tattered standards;
  - Thornhollow's gnarled autumn trees and undergrowth;
  - Duskwatch's buttressed platform, ruined tower, rune circle, braziers and violet standards;
  - the barrow's ruined masonry, flagstones, sarcophagus, skull piles and banners bearing Antiga
    Alexandria's crescent-and-star;
  - the eclipse and its corona.
- **Characters** (`UShadowGodsCharacterArtComponent`): the mannequin, with these looks.

  | Character | Look |
  |---|---|
  | Warrior | Dark steel armour, sword, crimson kite shield, great helm |
  | Cleric | Pale robes over mail, mace, buckler |
  | Sorcerer | Violet robes, hood, rune staff |
  | Rogue | Leather, hood, two daggers |
  | Wights | Bone and rust, glowing green eyes |
  | Cultists | Violet robes with green-fire staffs |
  | Beastkin Alpha | Fur and horns, turns red in its second phase |
  | Barrow Warden | Rusted plate, horned helm, great blade |

  Race changes the build: dwarves are stocky, halflings small, elves slender.

  Animation follows replicated gameplay state:
  - attack swings are time-stretched so the impact lands when the hit does, while the weapon
    glows;
  - a raised guard plays `MM_Guard_Additive` over the walk (arms only, so the legs keep moving)
    and swings the shield upright in front of the fist; blocked hits throw sparks
    (`AShadowGodsImpactFlash`: orange on a block, white-gold on a perfect block, a red spray on a
    guard break), and a perfect block makes the shield flare;
  - sprinting plays the run cycle faster, so the feet keep up;
  - dodges dash;
  - death plays and holds;
  - a hit flashes the body, and a stagger glows yellow.

## Reviewing it

`-SGArtReview` (development builds) lines up every class, race and enemy, flies a camera through
the slice and saves screenshots (`Saved/Screenshots/<platform>/artreview_*.png`). It then quits.

```text
UnrealEditor.exe <path>\ShadowGods.uproject -game -windowed -ResX=1280 -ResY=720 -skipmenu -SGArtReview
```

`-SGArtReview=<text>` keeps only the shots whose name contains the text, for example `lineup`,
`guard` (the heroes with their guard up, and one of each block outcome's sparks) or `barrow`.
Add `-ArtGizmos` to draw bone axes on the characters, for tuning where gear attaches.
