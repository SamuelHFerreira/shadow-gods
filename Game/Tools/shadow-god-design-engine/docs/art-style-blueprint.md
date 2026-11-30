# Shadow Gods art style blueprint

The blueprint (`blueprint/*.json`) is the one place where Shadow Gods' look is written down as
data: seven regions, about ninety material families, the character archetypes and race builds,
eleven lighting moods and the Galeport airship brief with its six ship classes. SGDE's generators
read it for materials and proportions, `sgde refs propose` maps references onto it, and
`sgde blueprint emit-cpp` gives the game the same palette as C++ constants. This page explains
the choices behind the numbers. The JSON is the source of truth; `sgde blueprint show schema`
prints its format and `sgde blueprint check` validates it.

## Where the numbers come from

Four sources, in order of authority when they disagree:

1. **Measurements.** The reference index (`sgde refs index`, 2,463 images) gives each folder's
   value key, saturation, warm/cool balance and aggregate palette. The airships review measured
   reference ship proportions; the materials review measured the current textures. Where a
   measured number and a judged one disagree, the measured one wins, and the entry's `notes`
   say so.
2. **The four art reviews** (characters, environment, materials, airships), each section 3 or 5
   "style rules for the blueprint". They supplied most palettes, the lighting table, the albedo
   and roughness targets and the ship classes.
3. **The game's lore and docs**: `GDD/overview.md`, `GDD/continents/continent-01-valcrest.md`,
   `Game/Docs/art-pipeline.md`, `Game/Docs/galeport.md`.
4. **The current code**: the Galeport palette (`ShadowGodsGaleportArt`), the named tints in
   `ShadowGodsArtSubsystem.cpp`, the glow materials in `import_art.py` and the lighting in
   `BuildLighting`. These show what the game does today; several of them are what the reviews
   asked to change.

The reference images are third-party art. They set mood and value structure only: no hex in the
blueprint was sampled from a reference to be reproduced, and the aggregate palettes quoted below
are statistics (mostly near-neutral greys), not colours to copy.

## What the references say overall

Across the 2,463 images the median lightness (OKLab L) is 0.46, on average 27% of an image sits
below L 0.30 (15% in Ships, over half in Cidade/Sombrio and Cenarios/Magma), chroma is low
(median 0.024; folder medians 0.010 to 0.054, where 0.3 is a fully saturated sRGB colour) and
every folder leans warm (warm/cool +0.09 to +0.90). Saturation lives
in small accents, light-borne more often than painted. That matches the art pipeline's earlier
reading ("low-key, muted, warm ember, sickly green and cold blue accents that come from light").

The environment review adds the correction the blueprint is built on: low key belongs in the
night, dungeon and storm moods, not in daylight exteriors. In daylight the sky is the brightest
large area, depth comes from aerial perspective, and the mood comes from warm key light against
cool shadow, not from a brown grade over dark albedos. So the regions' value-key targets are
for a lit frame in each region's own lighting mood, and the albedos are physical.

## Material families (`families.json`)

Each family is one Unreal material instance, `MI_SGDE_<Name>`, named `Category_Variant` like
the existing texture sets. Its `base_color` is a mean albedo (sRGB), not a tint, and obeys two
floors from the materials review: non-metals read between sRGB 30 and 240 (the grey of equal
luminance), and metals keep their brightest channel between 180 and 250, because a metal's base
colour is its specular reflectance. Today's sets fail this badly (median albedo sRGB 28 to 80,
brass F0 `#5f5239`), which is the materials review's first finding.

Choices worth knowing:

- **Blackened steel is not a metal.** It is a dielectric oxide (`Metal_SteelBlackened`,
  `#33363b`, metallic 0) over bare steel (`Metal_SteelBare`, F0 `#b9bbbe`) revealed by edge wear.
  Both the materials and characters reviews say so.
- **Verdigris is not a metal either** (`Copper_Verdigris`, metallic 0, `#6fa892`): a patina over
  copper. Airship belly sheathing (`Copper_Sheathing`) sits between, metallic 0.3, as the
  airships review asks.
- **Coloured metals use their measured F0.** Where reviews quoted darker brass (`#b8913f`),
  copper (`#a8603a`) or gilt (`#c9a24a`), those fall under the metal floor and became the
  cavity tones in `notes`; the families use `#cfae6a`, `#c98a62` and `#e5c060`.
- **Albedos below the floor were lifted**: the pirate tar `#1e1a17` became `Wood_Tarred`
  `#2c241c` (the materials review's tarred-hull value), the cult robe `#241a26` became
  `#2b1f2d`, oiled leather `#2e2018` became `#3a2618`.
- **Texture sets.** Every family names one of today's 20 sets so the importer can build it now.
  Limestone, whitewash, brick, brass, canvas and rope have no dedicated set yet (materials
  review section 5); their families tint the nearest set, and `notes` flag it. `uv_scale` keeps
  the burlap weave of `Cloth_Rough` from reading at body or building scale (a quarter or an
  eighth of its density on canvas and envelopes).
- **Glows** keep the game's emissive strengths where they exist (`Glow_Candle` 5,
  `Glow_CultFire` 6, `Glow_Shrine` 6, `Glow_Corona` 40) and take their hues from the reviews:
  aether `#3fe0c8`, ember `#ff7a2a`, candle `#ffb46b` (2,700 K), rune `#9d7bff`. Grave light is
  the characters review's pale mint `#9ef0b8`, kept apart from the cult's green fire `#7cff5a`
  (the environment review had both near `#7cff6a`).

## Regions (`regions.json`)

Each region has a palette by role (primary, secondary, accent, metal, glow, shadow), a value-key
and saturation target, shape language, named proportion rules, a detail density, the families
it may use, a default family per role, a lighting mood and fallbacks for `sgde refs propose`.

**Millhaven** (references: Cidade, Cidade/Cidades, Cidade/Interiores; environment review 5 and
8). A gothic farming town: fieldstone `#7d776d`, cream limewash `#d8d0be` between aged oak
timber `#4a3a2c`, slate roofs, the king's crimson `#7a1e1a` as the one loud colour, candle-lit
windows. The Cidade folder's median L 0.40 with a third near black is a dusk reading; the
blueprint targets L 0.42 in the afternoon mood, with the night key reserved for night. Shape:
vertical and pointed, jetties of 30 to 45 cm, roof pitches of 50 to 62 degrees, verticals
leaning up to 2 degrees and ridges sagging, no two neighbours with the same roof.

**The citadel** (Cidade/Castelos & Torres, Cidade/Fortes, Cidade/Sombrio, Portais). Dark basalt
`#45434a` and slate needles, gilt finials, crimson banners, braziers in ember. Low key (L 0.38),
the most vertical region, strict gothic rhythm, towers of unequal height with four cap types.
Its lancets currently glow violet; the environment review reserves violet for cult places, so the
citadel's glow is ember and its windows should move to candle light.

**Emberfall Vale's wilds** (Cenarios/Floresta, Montanha, Planicie, Eventos, Inimigos/Besta).
Autumn ground `#7a5a3a`, conifers `#33482a`, oak-rust crowns `#8c3b1e`, dark bark. The most
saturated region (chroma median 0.05): Floresta measured 0.045 and green-dominated, so the rust
canopy is the Vale's own choice, not the references'. Rolling, eroded and clustered.

**Galeport** (Ships/Ariship, Mecanus, Steam; `Game/Docs/galeport.md`). Pale limestone
`#c9bfa9` and whitewash, verdigris `#6fa892`, guild navy, brass, aether teal `#3fe0c8`. The
high-key counterweight to the Vale: the Ariship folder is the brightest of all (L 0.63), and the
city targets L 0.58. Horizontal and round: strata, cornices, domes, oculi, a radial plan; green
run-off streaks below every copper seam are its key realism cue. The palette itself remains
original, as `galeport.md` requires.

**Ashgrave Barrow** (Cidade/Sombrio, Cidade/Interiores, Undead, DGs). Damp rubble `#5c5a50`,
bone `#c4b89a`, rust, faded crimson, sickly moss, grave light. The darkest key (L 0.28, 40 to
60% near black, as Sombrio's 51% suggests), low and corbelled, light pools as the focus.

**Duskwatch and the cult** (Portais, Cenarios/Mistico, Cidade/Misticos). Scorched rubble,
violet cloth `#4a2c5a`, plum, bronze, green fire `#7cff5a`, violet rune light `#7a3cff`. Portais
is one glowing event in a dark frame (L 0.32, 42% near black); the cult is the one place a vivid
accent appears in quantity. Tall, narrow and ringed.

**The Sunken Field and the dead** (Undead, Eventos). Bone, grave cloth, faded crimson, rust,
grave light; the fog mood, blacks lifted to `#1a1c20`. Undead measured warm (+0.69): the cold
belongs in the light, not the surfaces. The royal shapes, broken and stooped.

## Characters (`characters.json`)

The characters review's rules are recorded as one `rules` entry: a three-value plan (60% base at
L* 10-25, 30% mid at 35-50, 10% accent at 65-80), a signal colour over at least 8% of the
silhouette, separation from the ground, light accents at head and hands, 7.5 to 8 heads for
heroes, and weapon lengths. Twenty-three archetypes follow (the four heroes, the Sailor and
Captain, every Valcrest and Galeport enemy, the Herald and six townsfolk types), each with its
height, shoulder span, silhouette, hem, headwear, 30-metre read, families by role and gear IDs
from the review's catalogue. Race entries keep the game's current whole-body scales and add the
review's per-part targets (a dwarf is 1.2x at the shoulders and 0.75x in the legs, not a squashed
human; a halfling's head is 1.1x relative).

## Lighting moods (`lighting.json`)

The environment review's ten moods (dawn, morning, noon, afternoon, dusk, night, overcast, rain,
storm, fog) plus its eclipse, in physical units: the sun is set to `#fff5ec` and the atmosphere
colours it, so each mood records both the set colour and the key colour at the ground (with its
colour temperature), the sky's zenith, horizon and shadow colours, the sun-to-sky ratio, an EV100
exposure range, fog, clouds and a grade. The grade colours light and leaves albedos alone:
exposure bias 0 and vignette about 0.3 everywhere (materials review finding 26). Noon is the
neutral reference where materials are judged. Values the review did not give (a fog density at
dusk, the moon's azimuth, a few inscatter colours) are marked in each mood's `notes`.

The current game uses one brown dusk (sun at 9 degrees, exposure -0.85, saturation 0.82); these
moods are meant to replace it once Lumen lights the scene, so fill lights are `null`.

## Airships (`airships.json`)

The airships review's design brief: "a sea-going galleon that the Aether Works taught to float".
It holds the palette with OKLab L (the checker verifies each L against its hex), the
three-band value structure (envelope L 0.78-0.86, hull topsides 0.30-0.40, copper belly
0.60-0.68), the proportion ranges with hard failure limits, material ranges, detail density and
do/don't lists. Eight liveries map each ship slot (envelope, tapes, hull topsides, wales,
upperworks, belly, trim, gilt, cells, ...) to families, and the six classes (Petrel, Tern,
Kittiwake, Cormorant, Skua, Albatross) carry their sizes, components, livery, primary silhouette
feature, glow signature and which current ship each replaces. `sgde blueprint check` warns when
a class falls outside the brief's ranges; all six are inside.

One measured disagreement to know about: `sgde refs propose` measured the two orthographic
reference ships the review used (Ships/Ariship/Nova pasta, Buckingham's and Cardinal's side
views) at an envelope/hull length of about 1.9 and 2.2, against the review's 1.66 and 1.54. The
review's scan-row extents most likely included the bowsprit and, for Cardinal's sheet, the end
view printed beside the hull. The brief's 1.25-1.6 range is a design choice for Galeport's
galleon family and is kept, but the references themselves sit nearer 2.

## Extending it

Add entries to the existing files, or add a new `blueprint/<topic>.json` with any of the
sections; the loader merges every file, and names must stay unique within a section.

The four kingdoms add theirs in fragments instead, one file per continent and section, so their
teams never edit the same file:
- `blueprint/regions.d/<continent>.json` holds only `regions`, `families.d/` only `families`, and
  `lighting.d/` only `lighting_moods` (any other section, or any other `*.d` folder, is an error).
- The fragments are merged after the main files (folder order regions, families, lighting, then
  file name), are validated like them, and a name defined twice anywhere is an error.
- Each `regions.d/<continent>.json` parks the region entries its GDD document proposes under
  `_proposed_regions`, which the loader ignores: they still lack required fields and use families
  and lighting moods that do not exist yet. Complete an entry, move it into `regions`, then check.

Run
`python3 -m sgde blueprint check` after every change (it checks hex values, albedo ranges,
0..1 parameters, references between sections, texture sets against the manifest and the airship
classes against the brief), then `python3 -m unittest discover -s tests`.
