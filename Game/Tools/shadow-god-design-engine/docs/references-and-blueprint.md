# References and blueprint

These two sections are meant for the engine's README under "References" and "Blueprint"; they
live here until the README exists. The reasoning behind the blueprint's content is in
[art-style-blueprint.md](art-style-blueprint.md).

## References

`.sources/images` holds about 2,460 reference images (third-party art, gitignored, local only).
SGDE **measures** them: it never copies their pixels into game assets or textures and never
traces their shapes. Everything it derives from them (the index, the cache, contact sheets,
statistics, draft specs and their previews) is written under
`<art root>/Source/Design/references` (`/mnt/j/ShadowGodsArt/Source/Design/references`),
outside the repository. **Board and preview thumbnails are for local human review only**: don't
commit, share or ship them.

```text
python3 -m sgde refs index [--root DIR] [--jobs N]     analyse everything -> index.json (+ cache.json)
python3 -m sgde refs show <image> [--json] [--mask PNG] [--max-side N]   one image's analysis
python3 -m sgde refs board <folder|tag> [--out PNG]    contact sheet, palettes, value bars, aggregate palette
python3 -m sgde refs stats [--depth N] [--out MD] [--json J]   per-folder value key, saturation, palette
python3 -m sgde refs propose --kind <npc|prop|airship|env_piece> <image> [--region R] [--out spec.json] [--preview] [--json] [--max-side N]
```

For tools (the Control Plane's Design Engine tab uses these): `--max-side N` refuses an image
wider or taller than N pixels from its header, before decoding it; `refs show --mask PNG` also
writes the subject mask as a black-and-white PNG (derived data, no reference pixels); `refs
propose --json` prints `{spec_path, preview_path, spec}` instead of the summary.

Image paths may be absolute or relative to the reference root; folder names with spaces,
accents and parentheses are fine. Folders map to tags (`Ships/Ariship` gives `ship`, `airship`;
`Personagens Femininos` gives `character`, `female`; "Nova pasta" folders add nothing), so a
board takes a folder path or a tag: `refs board Ships/Ariship`, `refs board undead`.

**Per image** (downscaled to at most 512 px; deterministic, fixed seeds):

| Field | What it is |
| --- | --- |
| `palette` | 6-8 colours by k-means in OKLab, with area shares (`subject_palette`: the same inside the silhouette, when it is usable) |
| `value` | OKLab L histogram (16 bins), median, p10/p90, share near black (L < 0.30, about sRGB 42) and near white (L > 0.85, about sRGB 210), key low/mid/high |
| `saturation` | OKLCh chroma mean, median and p90, HSV saturation, a colourfulness label |
| `temperature` | warm/cool/neutral shares, chroma-weighted warm/cool balance (-1..+1), 12-bin hue histogram, dominant hues |
| `contrast` | RMS and local (9 px window) lightness contrast, edge density |
| `silhouette` | subject mask confidence and method; bbox, height/width, area, fill, 32-sample row, column and main-axis width profiles (max = 1), main axis angle, elongation, mass centroid, upper-mass share, blob counts, frame borders touched |

The **silhouette** separates the subject by colour distance to the image border: several
background models (a Coons patch of the border's colour profiles for gradients, the border's
k-means colours for two-tone backdrops, a ring inset by 7% for framed artwork, with and without
a local-detail term) are each thresholded by Otsu (and by Otsu within the lower class, for pale
parts next to very distinct ones), cleaned by opening, closing and hole filling, and the
candidate whose outline follows the image's edges best wins. It works on product shots,
character sheets and ships against sky; it is unreliable on full scenes, which its confidence
(0..1, good / fair / poor) reports. PNGs with transparency use their alpha.

**The index** caches every analysis by the SHA-256 of the file and the analysis version, so a
re-run analyses only new or changed files (unreadable files are skipped with a warning and
remembered). A full run over the 2,463 images took 3 minutes 43 seconds on 15 worker processes
on a quiet machine and 8 minutes 45 seconds on a busy one (load average about 20); a cached
re-run takes about 6 seconds.

**`refs propose`** writes a draft spec for the geometry generators:

```json
{"kind": "airship", "name": "Airship_<stem>", "kit": "Galeport_Airships", "seed": 1880525340,
 "params": {...}, "palette_roles": {"primary": "Wood_HullOak", ...},
 "inspired_by": ["Ships/Ariship/..."], "notes": "..."}
```

- `palette_roles` maps primary, secondary, accent, metal and glow to the region's own material
  families (OKLab distance with lightness weighted 0.5, plus 0.5 x the chroma difference, after
  lifting a dark palette to the region's value key); shadow is the region default. The draft
  carries family names, never the reference's colours.
- `params` holds plain values a generator consumes; every field is documented at the top of the
  propose section in `sgde/reference.py`. Airships (side view): ship class, livery, hull
  {length, beam, depth}, envelope {count, length, diameter, gap, offset_x} and the ratios they
  come from (envelope/hull length, fineness, diameter/hull height, gap/diameter, hull
  height/length, overall height/length). NPCs (front view): archetype, height, heads tall,
  shoulder, hip and hem widths, hem (none/hip/knee/calf/floor), hem flare, headwear, silhouette
  label, top-heaviness. Props and environment pieces: height, width, aspect, elongated and axis,
  taper, top-heaviness, up to three bulges along the axis.
- `params._measured` gives each measured field's raw value, confidence (0..1) and source:
  `measured`, `clamped` (pulled into the blueprint's range, such as the airship brief's) or
  `default` (confidence under 0.3, so the region's `proposal_defaults` are used).
  `params._palette` gives the evidence behind each role.
- Absolute sizes come from the blueprint (ship classes, archetypes, region defaults), never from
  the picture. Only ratios, counts and classified features leave the image; the width profiles
  stay in the local index.
- `--preview` writes `<spec>.png`: the reference with its outline, the measured lines and the
  matched families (local review only).

## Blueprint

`blueprint/*.json` is the style blueprint: `regions`, `families`, `characters`,
`lighting_moods` and `airships` (plus `meta`). Every file is merged, then the per-continent
fragments `blueprint/regions.d/`, `families.d/` and `lighting.d/` (`<continent>.json`, each holding
only its folder's section); names are unique per section across all of them.
`python3 -m sgde blueprint show schema` prints the format.

```text
python3 -m sgde blueprint check [--manifest PATH] [--strict]   validate (exit 1 on errors)
python3 -m sgde blueprint show [section [entry]]               regions, families, characters, lighting_moods, airships, schema
python3 -m sgde blueprint emit-cpp --out <path.h>              C++ header for the game
```

From Python:

```python
from sgde.blueprint import load_blueprint
bp = load_blueprint()                      # main files and fragments; or path=<file | folder | [paths]>
fam = bp.family("Stone_Limestone")         # KeyError for an unknown name
fam.base_color, fam.base_color_hex         # linear RGB 0..1, sRGB hex
fam.roughness, fam.metallic, fam.uv_scale, fam.edge_wear, fam.grime
fam.ue_material                            # "MI_SGDE_Stone_Limestone"
fam.texture_set, fam.tile_cm               # "Stone_Masonry", tile size from the texture manifest
fam.emissive                               # linear RGB x intensity, or None
bp.families, bp.regions, bp.characters, bp.lighting_moods, bp.airships
```

**check** validates hex colours, albedo ranges (non-metals: the sRGB value of the luminance
30..240; metals: the brightest channel 180..250), every 0..1 parameter, unique names (also
beyond case and underscores, since they become C++ identifiers), references between sections
(region and character families, liveries, lighting moods), `texture_set` names against
`<art root>/Source/Textures/manifest.json` when it exists, the airship palette's OKLab L values,
and each ship class against the airship brief's proportion ranges. Unknown fields are warnings
(typos).

**emit-cpp** writes `namespace ShadowGodsStyle` with `inline const FLinearColor
<Region>_<Role>` constants for every region palette, a `FMaterialFamily` struct, one constant
per family under `ShadowGodsStyle::Families` and `AllFamilies` / `NumFamilies`. It refuses to
write when `check` finds errors (`--force` overrides). Write it where the game expects it; the
tests compile it against stub Unreal types in a temporary folder.

Tests: `python3 -m unittest discover -s tests` from the engine folder (`test_color.py`,
`test_reference.py`, `test_blueprint.py` cover this half).
