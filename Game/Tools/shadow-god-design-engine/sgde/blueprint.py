"""The style blueprint: Shadow Gods' regions, material families, character archetypes and lighting
moods, as data every SGDE tool (and, through emit-cpp, the game) reads.

The blueprint lives in blueprint/*.json next to this package. Each file is a JSON object whose
top-level keys are sections; the loader merges every file (in name order), so a section can be
split across files and new files can add entries. After the main files come the fragments, one
file per continent in a folder per section: blueprint/regions.d/<continent>.json (section
"regions"), families.d/ ("families") and lighting.d/ ("lighting_moods"), in that folder order and
then name order. A fragment holds only its folder's section; "check" reports any other section and
any other *.d folder as errors. An entry name must be unique within its section across all files,
fragments included ("check" reports duplicates; the loader keeps the first). Keys starting with
"_" (for example "_comment") are ignored everywhere.

Python interface (used by the geometry half of SGDE):

    from sgde.blueprint import load_blueprint
    bp = load_blueprint()                 # blueprint/*.json and its fragments; or path=<file | folder | [paths]>
    fam = bp.family("Stone_Limestone")    # KeyError for unknown names
    fam.base_color       # linear RGB floats 0..1 (tuple)
    fam.base_color_hex   # sRGB "#rrggbb"
    fam.roughness, fam.metallic, fam.uv_scale, fam.edge_wear, fam.grime
    fam.ue_material      # "MI_SGDE_<name>" unless the entry overrides it
    fam.texture_set      # e.g. "Stone_Masonry", or None for a flat colour
    fam.emissive         # linear RGB (colour x intensity, may exceed 1), or None
    bp.families          # {name: Family}
    bp.regions, bp.characters, bp.lighting_moods   # {name: dict} (the JSON entries)

Command line:
    sgde blueprint check [--manifest PATH] [--strict]
    sgde blueprint show [section [entry]]       (section: regions, families, characters,
                                                 lighting_moods, schema)
    sgde blueprint emit-cpp --out <path.h>

Schema (every section is an object of named entries; types: hex = "#rrggbb" sRGB string,
unit = number in 0..1, range = [min, max] numbers; "?" marks optional fields):

meta: {version: int, description?: str}

families.<Category_Variant> - a material family (one UE material instance, MI_SGDE_<name>):
    description: str           what it is and where it is used
    base_color: hex            mean albedo (sRGB). Non-metals: sRGB value (the grey of equal
                               luminance) 30..240; metals (metallic >= 0.5): 180..250, since a
                               metal's base colour is its specular reflectance
    roughness: unit            0 mirror .. 1 fully rough
    metallic: unit             0 dielectric .. 1 metal
    texture_set?: str | null   texture set in Source/Textures/manifest.json (T_<set>_BC/_N/_ORM);
                               null for a flat colour. The material instance tints the set so its
                               mean matches base_color
    uv_scale?: number > 0      multiplier on the set's native tiling density (1 = the manifest's
                               tileCm per repeat; 2 = twice as fine). With mesh UVs in
                               centimetres the material's UVScale parameter is uv_scale / tileCm
    emissive?: null | {color: hex, intensity: number >= 0}   linear emission = colour x intensity
    edge_wear?: unit           how much worn, brighter edges show (procedural masks, vertex colour)
    grime?: unit               how much dirt gathers in crevices and low areas
    ue_material?: str          override of the MI_SGDE_<name> convention
    tags?: [str]

regions.<snake_name> - a place's look:
    display_name: str, description: str, mood: str
    references: {folders: [str], notes?: str}   reference folders whose statistics informed it
    palette: {primary, secondary, accent, metal, glow, shadow: hex}
    value_key: {key: "low"|"mid"|"high", median: unit, near_black: range, near_white: range}
               targets for a lit scene of the region (OKLab L; see sgde.reference)
    saturation: {chroma_median: number, chroma_max: number, notes?: str}   OKLCh chroma targets
    shape_language: {dominant_angles_deg: [number], curvature: unit, verticality: unit,
                     notes?: str}   angles from horizontal; curvature 0 straight .. 1 all curves;
                    verticality 0 squat/horizontal .. 1 soaring
    proportions: {rule_name: number | range}   named rules (cm, degrees or ratios as the name says)
    detail_density: unit       0 plain .. 1 dense ornament; detail_notes?: str
    families: [family name]    families allowed in the region
    default_families: {role: family name}   the region's pick per palette role
    lighting_mood?: str        default lighting mood
    proposal_defaults?: {kind: {param: number}}   fallbacks for `sgde refs propose`

characters.<snake_name> - kind "archetype" (a look), "race" (a build) or "rules" (shared rules):
    kind, description: str
    archetype: regions?: [region], height_cm: number, heads_tall: number,
        shoulder_to_hip: number (shoulder span / hip width, with gear), shoulder_span_cm?: range,
        silhouette: str, hem: "none"|"hip"|"knee"|"calf"|"floor", hem_flare?: number (hem width /
        hip width), headwear: str, key_shapes: [str], read_at_distance: str,
        families: {role: family name}, gear?: [gear ID], detail_density: unit, notes?: str
    race: scale: [x, y, z] (whole-body multipliers on width, depth, height), height_cm?: range,
        heads_tall?: range, shoulder_scale?, leg_scale?, head_scale?: number, notes?: str
    rules: free-form shared rules (value plan, signal area, weapon lengths, do/don't)

lighting_moods.<name> - one time of day or weather, in physical units (sun 100,000 lux at the top
of the atmosphere, moon 0.25 lux, a real-time sky light at 1.0):
    description: str
    sun?: null | {elevation_deg, elevation_range_deg?: range, azimuth_deg, color: hex (the light's
          set colour), key_color: hex (as it reaches the ground), kelvin?, intensity_lux,
          source_angle_deg?}
    moon?: null | the same fields
    fill?: null | {color: hex, intensity}     (legacy fill lights; null once Lumen lights the scene)
    sky: {zenith, horizon, shadow, lower_hemisphere: hex, horizon_upper?: hex,
          skylight_intensity, rayleigh_scale?, mie_scale?, mie_anisotropy?, stars?: bool}
    sun_to_sky_ratio: number                  (direct over sky illuminance on a horizontal surface)
    exposure: {ev100_min, ev100_max}
    fog: {density, height_falloff, inscatter: hex, start_distance_cm, max_opacity: unit,
          volumetric: bool, directional_inscatter?: hex, second_layer?: {density, height_falloff,
          thickness_m?}, visibility_km?: range}
    clouds: {type?: str, coverage: unit, layer_bottom_km, layer_height_km, darkness: unit}
    grade: {shadow_tone, highlight_tone: hex | null (null = neutral), saturation,
            highlight_saturation?, shadow_saturation?, contrast, exposure_bias, vignette: unit,
            bloom, film_grain: unit, black_floor?: hex}
    weather?: {rain: unit, wind: unit, lightning: bool, ...}
    emissive_scale: unit                      (0 emissives off at noon .. 1 full at night)

airships.<name> - Galeport ship design data, by kind:
    brief:  region, description, palette: {role: {hex, L?, family?, notes?}}, value_structure,
            shape_language, proportions: {rule: number | range}, reference_ratios, materials,
            detail_density, do, dont
    livery: description, slots: {slot: family name}   (slots: envelope, envelope_tape, sail,
            hull_topsides, hull_wales, upperworks, deck, belly, trim, gilt, iron, rope, cells,
            pennant, ...)
    class:  display_name, role, lore, price_tier, size: {loa_cm, hull_length_cm, beam_cm,
            span_cm, height_cm, crew, passengers}, silhouette, hull, envelope: {count, layout,
            length_cm, diameter_cm, fineness, gap_cm, ...}, lift, propulsion, control, armament,
            lights, livery, liveries?, primary_feature, glow_signature, replaces
            ("check" warns when a class falls outside the brief's proportion ranges)

Any entry may carry "notes": where reviewers or sources disagreed, the choice and why.
"""
import difflib
import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

from sgde import color, paths

SECTIONS = ("meta", "regions", "families", "characters", "lighting_moods", "airships")
# Fragment folders next to the main files, each holding one section only: one file per continent
# (blueprint/regions.d/ashveil.json, ...), merged after the main files, so the continents' teams
# never edit the same file.
FRAGMENT_DIRS = {"regions.d": "regions", "families.d": "families", "lighting.d": "lighting_moods"}
ROLES = ("primary", "secondary", "accent", "metal", "glow", "shadow")
KEYS = ("low", "mid", "high")
HEMS = ("none", "hip", "knee", "calf", "floor")
METAL_THRESHOLD = 0.5
# Albedo ranges (sRGB 0..255). Non-metals: the value of the colour's luminance (the grey it reads
# as). Metals: the brightest channel, since coloured metals (gold, copper, brass) reflect little
# blue by nature and their F0 is judged by their dominant channel.
DIELECTRIC_VALUE = (30.0, 240.0)
METAL_VALUE = (180.0, 250.0)
AIRSHIP_KINDS = ("brief", "livery", "class")
IDENTIFIER = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")


def texture_manifest_path():
    return paths.art_root() / "Source" / "Textures" / "manifest.json"


# =============================================================================== model

@dataclass(frozen=True)
class Family:
    """A material family: one look, one UE material instance."""
    name: str
    description: str
    base_color: tuple
    base_color_hex: str
    roughness: float
    metallic: float
    ue_material: str
    texture_set: object
    uv_scale: float
    emissive: object
    emissive_hex: object
    emissive_intensity: float
    edge_wear: float
    grime: float
    tags: tuple
    tile_cm: object = None
    source: str = ""
    data: dict = field(default_factory=dict, compare=False, repr=False)

    @property
    def base_color_oklab(self):
        return tuple(float(v) for v in color.linear_to_oklab(self.base_color))

    @property
    def is_metal(self):
        return self.metallic >= METAL_THRESHOLD

    @property
    def is_emissive(self):
        return self.emissive is not None


def _family_from(name, data, source, manifest):
    hex_color = data.get("base_color", "#808080")
    try:
        linear = tuple(round(float(v), 6) for v in color.hex_to_linear(hex_color))
    except ValueError:
        linear = (0.5, 0.5, 0.5)
    emissive = data.get("emissive")
    emissive_linear, emissive_hex, intensity = None, None, 0.0
    if isinstance(emissive, dict) and color.is_hex(emissive.get("color", "")):
        intensity = float(emissive.get("intensity", 1.0))
        emissive_hex = emissive["color"]
        emissive_linear = tuple(round(float(v) * intensity, 6) for v in color.hex_to_linear(emissive_hex))
    texture_set = data.get("texture_set")
    uv_scale = float(data.get("uv_scale", 1.0) or 1.0)
    tile_cm = None
    if texture_set and manifest and texture_set in manifest:
        tile = manifest[texture_set].get("tileCm")
        tile_cm = float(tile) / uv_scale if tile else None
    return Family(
        name=name,
        description=data.get("description", ""),
        base_color=linear,
        base_color_hex=hex_color.lower() if isinstance(hex_color, str) else "#808080",
        roughness=float(data.get("roughness", 0.8)),
        metallic=float(data.get("metallic", 0.0)),
        ue_material=data.get("ue_material") or f"MI_SGDE_{name}",
        texture_set=texture_set or None,
        uv_scale=uv_scale,
        emissive=emissive_linear,
        emissive_hex=emissive_hex,
        emissive_intensity=intensity,
        edge_wear=float(data.get("edge_wear", 0.0)),
        grime=float(data.get("grime", 0.0)),
        tags=tuple(data.get("tags", ())),
        tile_cm=tile_cm,
        source=source,
        data=data,
    )


@dataclass
class Issue:
    level: str      # "error" | "warning" | "info"
    where: str
    message: str

    def __str__(self):
        return f"{self.level}: {self.where}: {self.message}"


class Blueprint:
    """The merged blueprint. Sections are dicts of entries; families are Family objects."""

    def __init__(self, sections, sources, load_issues, files, manifest=None, manifest_path=None):
        self.sections = sections
        self.sources = sources
        self.load_issues = load_issues
        self.files = files
        self.manifest = manifest
        self.manifest_path = manifest_path
        self.meta = sections.get("meta", {})
        self.regions = sections.get("regions", {})
        self.characters = sections.get("characters", {})
        self.lighting_moods = sections.get("lighting_moods", {})
        self.airships = sections.get("airships", {})
        self.families = {name: _family_from(name, data, sources["families"].get(name, ""), manifest)
                         for name, data in sections.get("families", {}).items() if isinstance(data, dict)}

    def _lookup(self, section, table, name):
        if name in table:
            return table[name]
        close = difflib.get_close_matches(str(name), list(table), n=3)
        hint = f" (did you mean {', '.join(close)}?)" if close else ""
        raise KeyError(f"unknown {section} {name!r}{hint}")

    def family(self, name):
        return self._lookup("family", self.families, name)

    def region(self, name):
        return self._lookup("region", self.regions, name)

    def character(self, name):
        return self._lookup("character", self.characters, name)

    def lighting_mood(self, name):
        return self._lookup("lighting mood", self.lighting_moods, name)

    def region_families(self, region):
        """The Family objects a region allows (unknown names skipped)."""
        return [self.families[n] for n in self.region(region).get("families", []) if n in self.families]

    def palette_linear(self, region):
        """{role: linear RGB tuple} of a region's palette."""
        return {role: tuple(float(v) for v in color.hex_to_linear(value))
                for role, value in self.region(region).get("palette", {}).items() if color.is_hex(value)}

    def validate(self):
        return validate(self)


def _read_manifest(path):
    path = Path(path)
    if not path.exists():
        return None
    with open(path, encoding="utf-8") as handle:
        data = json.load(handle)
    return {entry["name"]: entry for entry in data.get("materials", []) if "name" in entry}


def _blueprint_files(path):
    """The files to merge, in order: a folder's *.json (name order), then its fragment folders'
    files (FRAGMENT_DIRS order, then name order); a single file as given; a list in list order."""
    if path is None:
        path = paths.BLUEPRINT_DIR
    if isinstance(path, (list, tuple)):
        files = []
        for item in path:
            files.extend(_blueprint_files(item))
        return files
    path = Path(path)
    if not path.is_dir():
        return [path]
    files = sorted(path.glob("*.json"))
    for folder in FRAGMENT_DIRS:
        files.extend(sorted((path / folder).glob("*.json")))
    return files


def _unknown_fragment_dirs(path):
    """*.d folders next to the blueprint files that the loader does not read (a likely typo)."""
    folders = path if isinstance(path, (list, tuple)) else [paths.BLUEPRINT_DIR if path is None else path]
    unknown = []
    for folder in folders:
        folder = Path(folder)
        if folder.is_dir():
            unknown += [child for child in sorted(folder.glob("*.d")) if child.is_dir() and child.name not in FRAGMENT_DIRS]
    return unknown


def file_label(file):
    """How a blueprint file is named in messages: "regions.json", or "regions.d/ashveil.json"."""
    file = Path(file)
    return f"{file.parent.name}/{file.name}" if file.parent.name in FRAGMENT_DIRS else file.name


def load_blueprint(path=None, manifest_path=None):
    """Load and merge the blueprint.

    path: None (blueprint/*.json, then the fragments in blueprint/{regions,families,lighting}.d/),
    a folder (the same layout), a JSON file or a list of those. manifest_path: the
    texture manifest used for tile sizes and the texture_set check (default
    <art root>/Source/Textures/manifest.json; skipped when absent). Raises ValueError for a file
    that is not valid JSON or not an object; other problems are left to validate().
    """
    files = _blueprint_files(path)
    if not files:
        raise FileNotFoundError(f"no blueprint files at {path or paths.BLUEPRINT_DIR}")
    sections = {name: {} for name in SECTIONS}
    sources = {name: {} for name in SECTIONS}
    issues = [Issue("error", f"{folder.name}/", f"not a fragment folder (expected one of {', '.join(FRAGMENT_DIRS)}); its files are not loaded")
              for folder in _unknown_fragment_dirs(path)]
    for file in files:
        label = file_label(file)
        only = FRAGMENT_DIRS.get(file.parent.name)       # a fragment holds its folder's section only
        try:
            with open(file, encoding="utf-8") as handle:
                data = json.load(handle)
        except json.JSONDecodeError as error:
            raise ValueError(f"{file}: invalid JSON: {error}") from error
        if not isinstance(data, dict):
            raise ValueError(f"{file}: the top level must be an object of sections")
        for section, entries in data.items():
            if section.startswith("_") or section == "$schema":
                continue
            if section not in SECTIONS:
                issues.append(Issue("error", label, f"unknown section {section!r} (expected one of {', '.join(SECTIONS)})"))
                continue
            if only and section != only:
                issues.append(Issue("error", label, f"a {file.parent.name} fragment may only hold the {only!r} section, not {section!r}"))
                continue
            if not isinstance(entries, dict):
                issues.append(Issue("error", f"{label}:{section}", "a section must be an object"))
                continue
            for name, entry in entries.items():
                if name.startswith("_"):
                    continue
                if section == "meta":
                    sections["meta"][name] = entry
                    continue
                if name in sections[section]:
                    issues.append(Issue("error", f"{section}.{name}", f"defined in both {sources[section][name]} and {label}; keeping the first"))
                    continue
                sections[section][name] = entry
                sources[section][name] = label
    manifest_path = Path(manifest_path) if manifest_path else texture_manifest_path()
    manifest = _read_manifest(manifest_path)
    return Blueprint(sections, sources, issues, files, manifest, manifest_path)


# =============================================================================== validation

def _is_number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool)


class _Checker:
    def __init__(self):
        self.issues = []

    def error(self, where, message):
        self.issues.append(Issue("error", where, message))

    def warning(self, where, message):
        self.issues.append(Issue("warning", where, message))

    def info(self, where, message):
        self.issues.append(Issue("info", where, message))

    def require(self, entry, where, key):
        if key not in entry:
            self.error(where, f"missing {key!r}")
            return False
        return True

    def hex(self, value, where, required=True):
        if value is None and not required:
            return True
        if not color.is_hex(value):
            self.error(where, f"not a hex colour '#rrggbb': {value!r}")
            return False
        return True

    def number(self, value, where, lo=None, hi=None, required=True):
        if value is None and not required:
            return True
        if not _is_number(value):
            self.error(where, f"not a number: {value!r}")
            return False
        if (lo is not None and value < lo) or (hi is not None and value > hi):
            bounds = f"{lo if lo is not None else '-inf'}..{hi if hi is not None else 'inf'}"
            self.error(where, f"{value} is outside {bounds}")
            return False
        return True

    def unit(self, value, where, required=True):
        return self.number(value, where, 0.0, 1.0, required)

    def range(self, value, where, lo=None, hi=None):
        if not (isinstance(value, list) and len(value) == 2 and all(_is_number(v) for v in value)):
            self.error(where, f"not a [min, max] pair: {value!r}")
            return False
        if value[0] > value[1]:
            self.error(where, f"min {value[0]} > max {value[1]}")
        for v in value:
            self.number(v, where, lo, hi)
        return True

    def text(self, value, where, required=True):
        if value is None and not required:
            return True
        if not isinstance(value, str) or not value.strip():
            self.error(where, f"expected non-empty text, got {value!r}")
            return False
        return True

    def known_keys(self, entry, where, allowed):
        for key in entry:
            if not key.startswith("_") and key not in allowed:
                close = difflib.get_close_matches(key, list(allowed), n=1)
                hint = f" (did you mean {close[0]!r}?)" if close else ""
                self.warning(where, f"unknown field {key!r}{hint}")


FAMILY_KEYS = ("description", "base_color", "roughness", "metallic", "texture_set", "uv_scale", "emissive",
               "edge_wear", "grime", "ue_material", "tags", "notes")
REGION_KEYS = ("display_name", "description", "mood", "references", "palette", "value_key", "saturation",
               "shape_language", "proportions", "detail_density", "detail_notes", "families", "default_families",
               "lighting_mood", "proposal_defaults")
ARCHETYPE_KEYS = ("kind", "description", "regions", "height_cm", "heads_tall", "shoulder_to_hip", "shoulder_span_cm",
                  "silhouette", "hem", "hem_flare", "headwear", "key_shapes", "read_at_distance", "families", "gear",
                  "detail_density", "notes")
RACE_KEYS = ("kind", "description", "scale", "height_cm", "heads_tall", "shoulder_scale", "leg_scale", "head_scale", "notes")
MOOD_KEYS = ("description", "sun", "moon", "fill", "sky", "sun_to_sky_ratio", "exposure", "fog", "clouds", "grade",
             "weather", "emissive_scale", "notes")
CLASS_KEYS = ("kind", "display_name", "role", "lore", "price_tier", "price_multiplier", "requires", "size",
              "height_over_length", "silhouette", "hull", "envelope", "lift", "propulsion", "control", "armament", "lights",
              "cargo", "fittings", "asymmetry", "livery", "liveries", "primary_feature", "glow_signature",
              "width_px_at_200m", "replaces", "notes")


def albedo_value(hex_value):
    """The sRGB value (0..255) of a colour's luminance: the grey it would read as."""
    return float(color.value_srgb(color.hex_to_linear(hex_value)))


def albedo_check_value(hex_value, metal):
    """The figure the albedo range applies to: luminance value for non-metals, the brightest
    channel for metals (see METAL_VALUE)."""
    if metal:
        return float(max(color.hex_to_srgb(hex_value)) * 255.0)
    return albedo_value(hex_value)


def _check_family(c, name, data, manifest):
    where = f"families.{name}"
    if not isinstance(data, dict):
        c.error(where, "an entry must be an object")
        return
    c.known_keys(data, where, FAMILY_KEYS)
    if not IDENTIFIER.match(name) or "__" in name:
        c.error(where, "family names must be C++ identifiers (Category_Variant, letters, digits and single underscores)")
    c.text(data.get("description"), f"{where}.description")
    ok_metal = c.require(data, where, "metallic") and c.unit(data["metallic"], f"{where}.metallic")
    if c.require(data, where, "roughness"):
        c.unit(data["roughness"], f"{where}.roughness")
    if c.require(data, where, "base_color") and c.hex(data["base_color"], f"{where}.base_color") and ok_metal:
        metal = data["metallic"] >= METAL_THRESHOLD
        value = albedo_check_value(data["base_color"], metal)
        lo, hi = METAL_VALUE if metal else DIELECTRIC_VALUE
        if not lo <= value <= hi:
            if metal:
                c.error(f"{where}.base_color", f"{data['base_color']}: brightest channel {value:.0f}; a metal's F0 should be {lo:.0f}..{hi:.0f}")
            else:
                c.error(f"{where}.base_color", f"{data['base_color']} reads as sRGB value {value:.0f}; a non-metal's albedo should be {lo:.0f}..{hi:.0f}")
        top = max(color.hex_to_srgb(data["base_color"])) * 255.0
        if not metal and top > 245:
            c.warning(f"{where}.base_color", f"a channel is {top:.0f}; non-metal albedo above 245 is brighter than fresh snow")
    for key in ("edge_wear", "grime"):
        if key in data:
            c.unit(data[key], f"{where}.{key}")
    if "uv_scale" in data:
        c.number(data["uv_scale"], f"{where}.uv_scale", 1e-3, 1e3)
    if data.get("emissive") is not None:
        emissive = data["emissive"]
        if not isinstance(emissive, dict):
            c.error(f"{where}.emissive", "expected null or {color, intensity}")
        else:
            c.hex(emissive.get("color"), f"{where}.emissive.color")
            c.number(emissive.get("intensity", 1.0), f"{where}.emissive.intensity", 0.0, 1000.0)
    if "ue_material" in data:
        c.text(data["ue_material"], f"{where}.ue_material")
    texture_set = data.get("texture_set")
    if texture_set is not None:
        if not isinstance(texture_set, str) or not texture_set:
            c.error(f"{where}.texture_set", f"expected a texture set name or null, got {texture_set!r}")
        elif manifest is not None and texture_set not in manifest:
            close = difflib.get_close_matches(texture_set, list(manifest), n=1)
            hint = f" (did you mean {close[0]!r}?)" if close else ""
            c.error(f"{where}.texture_set", f"{texture_set!r} is not in the texture manifest{hint}")


def _check_family_ref(c, families, name, where):
    if name not in families:
        close = difflib.get_close_matches(str(name), list(families), n=1)
        hint = f" (did you mean {close[0]!r}?)" if close else ""
        c.error(where, f"unknown family {name!r}{hint}")
        return False
    return True


def _check_region(c, name, data, families, moods):
    where = f"regions.{name}"
    if not isinstance(data, dict):
        c.error(where, "an entry must be an object")
        return
    c.known_keys(data, where, REGION_KEYS)
    if not re.match(r"^[a-z][a-z0-9_]*$", name):
        c.error(where, "region names are snake_case")
    for key in ("display_name", "description", "mood"):
        if c.require(data, where, key):
            c.text(data[key], f"{where}.{key}")
    references = data.get("references")
    if references is not None and not (isinstance(references, dict) and isinstance(references.get("folders"), list)):
        c.error(f"{where}.references", "expected {folders: [...], notes?}")
    palette = data.get("palette")
    if c.require(data, where, "palette"):
        if not isinstance(palette, dict):
            c.error(f"{where}.palette", "expected {role: hex}")
        else:
            for role in ROLES:
                if role not in palette:
                    c.error(f"{where}.palette", f"missing role {role!r}")
            for role, value in palette.items():
                if role not in ROLES:
                    c.warning(f"{where}.palette.{role}", f"unknown role (roles: {', '.join(ROLES)})")
                c.hex(value, f"{where}.palette.{role}")
    value_key = data.get("value_key")
    if c.require(data, where, "value_key") and isinstance(value_key, dict):
        if value_key.get("key") not in KEYS:
            c.error(f"{where}.value_key.key", f"expected one of {', '.join(KEYS)}")
        c.unit(value_key.get("median"), f"{where}.value_key.median")
        for key in ("near_black", "near_white"):
            if c.require(value_key, f"{where}.value_key", key):
                c.range(value_key[key], f"{where}.value_key.{key}", 0.0, 1.0)
    saturation = data.get("saturation")
    if c.require(data, where, "saturation") and isinstance(saturation, dict):
        c.number(saturation.get("chroma_median"), f"{where}.saturation.chroma_median", 0.0, 0.4)
        c.number(saturation.get("chroma_max"), f"{where}.saturation.chroma_max", 0.0, 0.4)
    shape = data.get("shape_language")
    if c.require(data, where, "shape_language") and isinstance(shape, dict):
        angles = shape.get("dominant_angles_deg")
        if not (isinstance(angles, list) and angles and all(_is_number(a) and 0 <= a <= 90 for a in angles)):
            c.error(f"{where}.shape_language.dominant_angles_deg", "expected a list of angles 0..90 (degrees from horizontal)")
        c.unit(shape.get("curvature"), f"{where}.shape_language.curvature")
        c.unit(shape.get("verticality"), f"{where}.shape_language.verticality")
    proportions = data.get("proportions", {})
    if not isinstance(proportions, dict):
        c.error(f"{where}.proportions", "expected {rule: number | [min, max]}")
    else:
        for rule, value in proportions.items():
            if rule.startswith("_"):
                continue
            if isinstance(value, list):
                c.range(value, f"{where}.proportions.{rule}")
            else:
                c.number(value, f"{where}.proportions.{rule}")
    if c.require(data, where, "detail_density"):
        c.unit(data["detail_density"], f"{where}.detail_density")
    allowed = data.get("families", [])
    if c.require(data, where, "families"):
        if not isinstance(allowed, list) or not allowed:
            c.error(f"{where}.families", "expected a non-empty list of family names")
            allowed = []
        for family in allowed:
            _check_family_ref(c, families, family, f"{where}.families")
        if len(set(allowed)) != len(allowed):
            c.warning(f"{where}.families", "lists a family twice")
    defaults = data.get("default_families", {})
    if c.require(data, where, "default_families") and isinstance(defaults, dict):
        for role, family in defaults.items():
            if role not in ROLES:
                c.warning(f"{where}.default_families.{role}", f"unknown role (roles: {', '.join(ROLES)})")
            if _check_family_ref(c, families, family, f"{where}.default_families.{role}") and family not in allowed:
                c.warning(f"{where}.default_families.{role}", f"{family!r} is not in the region's families")
        for role in ("primary", "secondary", "accent", "metal", "glow"):
            if role not in defaults:
                c.warning(f"{where}.default_families", f"no default for role {role!r}")
        glow = defaults.get("glow")
        if glow in families and not families[glow].get("emissive"):
            c.warning(f"{where}.default_families.glow", f"{glow!r} is not emissive")
    mood = data.get("lighting_mood")
    if mood is not None and mood not in moods:
        c.error(f"{where}.lighting_mood", f"unknown lighting mood {mood!r}")
    for kind, params in (data.get("proposal_defaults") or {}).items():
        if not isinstance(params, dict):
            c.error(f"{where}.proposal_defaults.{kind}", "expected {param: number}")
            continue
        for param, value in params.items():
            if not (_is_number(value) or isinstance(value, (str, bool))):
                c.error(f"{where}.proposal_defaults.{kind}.{param}", f"expected a number, text or boolean, got {value!r}")


def _check_character(c, name, data, families, regions):
    where = f"characters.{name}"
    if not isinstance(data, dict):
        c.error(where, "an entry must be an object")
        return
    if not re.match(r"^[a-z][a-z0-9_]*$", name):
        c.error(where, "character names are snake_case")
    kind = data.get("kind")
    if kind == "rules":
        c.text(data.get("description"), f"{where}.description")
        return
    if kind == "race":
        c.known_keys(data, where, RACE_KEYS)
        scale = data.get("scale")
        if not (isinstance(scale, list) and len(scale) == 3 and all(_is_number(v) and 0.3 <= v <= 2.0 for v in scale)):
            c.error(f"{where}.scale", "expected [x, y, z] multipliers in 0.3..2")
        if "height_cm" in data:
            c.range(data["height_cm"], f"{where}.height_cm", 60.0, 300.0)
        if "heads_tall" in data:
            c.range(data["heads_tall"], f"{where}.heads_tall", 3.0, 10.0)
        for key in ("shoulder_scale", "leg_scale", "head_scale"):
            if key in data:
                c.number(data[key], f"{where}.{key}", 0.3, 2.0)
        return
    if kind != "archetype":
        c.error(f"{where}.kind", "expected 'archetype', 'race' or 'rules'")
        return
    c.known_keys(data, where, ARCHETYPE_KEYS)
    c.text(data.get("description"), f"{where}.description")
    for region in data.get("regions", []):
        if region not in regions:
            c.error(f"{where}.regions", f"unknown region {region!r}")
    c.number(data.get("height_cm"), f"{where}.height_cm", 60.0, 400.0)
    c.number(data.get("heads_tall"), f"{where}.heads_tall", 3.0, 10.0)
    c.number(data.get("shoulder_to_hip"), f"{where}.shoulder_to_hip", 0.6, 2.5)
    if "shoulder_span_cm" in data:
        c.range(data["shoulder_span_cm"], f"{where}.shoulder_span_cm", 20.0, 150.0)
    c.text(data.get("silhouette"), f"{where}.silhouette")
    if data.get("hem") not in HEMS:
        c.error(f"{where}.hem", f"expected one of {', '.join(HEMS)}")
    c.number(data.get("hem_flare"), f"{where}.hem_flare", 0.5, 3.0, required=False)
    c.text(data.get("headwear"), f"{where}.headwear")
    c.text(data.get("read_at_distance"), f"{where}.read_at_distance")
    c.unit(data.get("detail_density"), f"{where}.detail_density")
    if not isinstance(data.get("key_shapes"), list):
        c.error(f"{where}.key_shapes", "expected a list of short descriptions")
    roles = data.get("families")
    if not isinstance(roles, dict) or not roles:
        c.error(f"{where}.families", "expected {role: family name}")
    else:
        for role, family in roles.items():
            if role not in ROLES:
                c.warning(f"{where}.families.{role}", f"unknown role (roles: {', '.join(ROLES)})")
            _check_family_ref(c, families, family, f"{where}.families.{role}")


def _check_light(c, light, where, required):
    if light is None:
        if required:
            c.error(where, "missing")
        return
    if not isinstance(light, dict):
        c.error(where, "expected an object")
        return
    c.number(light.get("elevation_deg"), f"{where}.elevation_deg", -90.0, 90.0)
    if "elevation_range_deg" in light:
        c.range(light["elevation_range_deg"], f"{where}.elevation_range_deg", -90.0, 90.0)
    c.number(light.get("azimuth_deg"), f"{where}.azimuth_deg", -360.0, 360.0)
    c.hex(light.get("color"), f"{where}.color")
    c.hex(light.get("key_color"), f"{where}.key_color")
    c.number(light.get("intensity_lux"), f"{where}.intensity_lux", 0.0, 200000.0)
    if "kelvin" in light:
        c.number(light["kelvin"], f"{where}.kelvin", 1000.0, 20000.0)
    if "source_angle_deg" in light:
        c.number(light["source_angle_deg"], f"{where}.source_angle_deg", 0.0, 45.0)


def _check_mood(c, name, data):
    where = f"lighting_moods.{name}"
    if not isinstance(data, dict):
        c.error(where, "an entry must be an object")
        return
    c.known_keys(data, where, MOOD_KEYS)
    c.text(data.get("description"), f"{where}.description")
    _check_light(c, data.get("sun"), f"{where}.sun", required=False)
    _check_light(c, data.get("moon"), f"{where}.moon", required=False)
    if data.get("sun") is None and data.get("moon") is None:
        c.error(where, "needs a sun or a moon")
    fill = data.get("fill")
    if fill is not None:
        if not isinstance(fill, dict):
            c.error(f"{where}.fill", "expected null or {color, intensity}")
        else:
            c.hex(fill.get("color"), f"{where}.fill.color")
            c.number(fill.get("intensity"), f"{where}.fill.intensity", 0.0, 100.0)
    sky = data.get("sky")
    if c.require(data, where, "sky") and isinstance(sky, dict):
        for key in ("zenith", "horizon", "shadow", "lower_hemisphere"):
            c.hex(sky.get(key), f"{where}.sky.{key}")
        c.hex(sky.get("horizon_upper"), f"{where}.sky.horizon_upper", required=False)
        c.number(sky.get("skylight_intensity"), f"{where}.sky.skylight_intensity", 0.0, 20.0)
        for key, hi in (("rayleigh_scale", 5.0), ("mie_scale", 1.0), ("mie_anisotropy", 0.999)):
            c.number(sky.get(key), f"{where}.sky.{key}", 0.0, hi, required=False)
    c.number(data.get("sun_to_sky_ratio"), f"{where}.sun_to_sky_ratio", 0.0, 50.0)
    exposure = data.get("exposure")
    if c.require(data, where, "exposure") and isinstance(exposure, dict):
        c.number(exposure.get("ev100_min"), f"{where}.exposure.ev100_min", -6.0, 20.0)
        c.number(exposure.get("ev100_max"), f"{where}.exposure.ev100_max", -6.0, 20.0)
        if _is_number(exposure.get("ev100_min")) and _is_number(exposure.get("ev100_max")) and exposure["ev100_min"] > exposure["ev100_max"]:
            c.error(f"{where}.exposure", "ev100_min > ev100_max")
    fog = data.get("fog")
    if c.require(data, where, "fog") and isinstance(fog, dict):
        c.number(fog.get("density"), f"{where}.fog.density", 0.0, 1.0)
        c.number(fog.get("height_falloff"), f"{where}.fog.height_falloff", 0.0, 10.0)
        c.hex(fog.get("inscatter"), f"{where}.fog.inscatter")
        c.number(fog.get("start_distance_cm"), f"{where}.fog.start_distance_cm", 0.0, 1e6)
        c.unit(fog.get("max_opacity"), f"{where}.fog.max_opacity")
        if not isinstance(fog.get("volumetric"), bool):
            c.error(f"{where}.fog.volumetric", "expected true or false")
        c.hex(fog.get("directional_inscatter"), f"{where}.fog.directional_inscatter", required=False)
        layer = fog.get("second_layer")
        if layer is not None:
            c.number(layer.get("density"), f"{where}.fog.second_layer.density", 0.0, 1.0)
            c.number(layer.get("height_falloff"), f"{where}.fog.second_layer.height_falloff", 0.0, 10.0)
        if "visibility_km" in fog:
            c.range(fog["visibility_km"], f"{where}.fog.visibility_km", 0.0, 500.0)
    clouds = data.get("clouds")
    if c.require(data, where, "clouds") and isinstance(clouds, dict):
        c.unit(clouds.get("coverage"), f"{where}.clouds.coverage")
        c.number(clouds.get("layer_bottom_km"), f"{where}.clouds.layer_bottom_km", 0.0, 20.0)
        c.number(clouds.get("layer_height_km"), f"{where}.clouds.layer_height_km", 0.0, 20.0)
        c.unit(clouds.get("darkness"), f"{where}.clouds.darkness")
    grade = data.get("grade")
    if c.require(data, where, "grade") and isinstance(grade, dict):
        c.hex(grade.get("shadow_tone"), f"{where}.grade.shadow_tone", required=False)
        c.hex(grade.get("highlight_tone"), f"{where}.grade.highlight_tone", required=False)
        c.hex(grade.get("black_floor"), f"{where}.grade.black_floor", required=False)
        c.number(grade.get("exposure_bias"), f"{where}.grade.exposure_bias", -5.0, 5.0)
        for key in ("saturation", "highlight_saturation", "shadow_saturation"):
            c.number(grade.get(key), f"{where}.grade.{key}", 0.0, 2.0, required=key == "saturation")
        c.number(grade.get("contrast"), f"{where}.grade.contrast", 0.5, 2.0)
        c.unit(grade.get("vignette"), f"{where}.grade.vignette")
        c.number(grade.get("bloom"), f"{where}.grade.bloom", 0.0, 8.0)
        c.unit(grade.get("film_grain"), f"{where}.grade.film_grain")
    weather = data.get("weather")
    if weather is not None:
        if not isinstance(weather, dict):
            c.error(f"{where}.weather", "expected {rain, wind, lightning, ...}")
        else:
            c.unit(weather.get("rain", 0.0), f"{where}.weather.rain")
            c.unit(weather.get("wind", 0.0), f"{where}.weather.wind")
            if not isinstance(weather.get("lightning", False), bool):
                c.error(f"{where}.weather.lightning", "expected true or false")
            c.hex(weather.get("lightning_color"), f"{where}.weather.lightning_color", required=False)
    c.unit(data.get("emissive_scale"), f"{where}.emissive_scale")


def _brief_range(brief, key):
    value = (brief or {}).get("proportions", {}).get(key)
    return value if isinstance(value, list) and len(value) == 2 else None


def _check_ratio(c, where, label, value, allowed):
    if allowed and not allowed[0] - 1e-6 <= value <= allowed[1] + 1e-6:
        c.warning(where, f"{label} {value:.2f} is outside the brief's {allowed[0]}..{allowed[1]}")


def _check_airship_class(c, where, data, entries, brief):
    c.known_keys(data, where, CLASS_KEYS)
    for key in ("display_name", "role", "silhouette", "primary_feature", "glow_signature"):
        c.text(data.get(key), f"{where}.{key}")
    size = data.get("size") or {}
    for key in ("loa_cm", "hull_length_cm", "beam_cm", "height_cm"):
        c.number(size.get(key), f"{where}.size.{key}", 1.0, 100000.0)
    envelope = data.get("envelope") or {}
    for key in ("length_cm", "diameter_cm", "gap_cm"):
        c.number(envelope.get(key), f"{where}.envelope.{key}", 0.0, 100000.0)
    if not isinstance(envelope.get("count"), int) or envelope.get("count", 0) < 1:
        c.error(f"{where}.envelope.count", "expected a positive integer")
    for key in ("livery",):
        ref = data.get(key)
        if ref not in entries or entries[ref].get("kind") != "livery":
            c.error(f"{where}.{key}", f"unknown livery {ref!r}")
    for ref in data.get("liveries", []):
        if ref not in entries or entries[ref].get("kind") != "livery":
            c.error(f"{where}.liveries", f"unknown livery {ref!r}")
    numbers = [size.get("hull_length_cm"), size.get("loa_cm"), size.get("height_cm"), size.get("beam_cm"),
               envelope.get("length_cm"), envelope.get("diameter_cm"), envelope.get("gap_cm")]
    if not all(_is_number(v) and v > 0 for v in numbers[:6]) or not _is_number(numbers[6]):
        return
    hull, loa, height, beam, env_l, env_d, gap = numbers
    if "fineness" in envelope and _is_number(envelope["fineness"]) and abs(envelope["fineness"] - env_l / env_d) > 0.15 * env_l / env_d:
        c.warning(f"{where}.envelope.fineness", f"{envelope['fineness']} disagrees with length/diameter {env_l / env_d:.2f}")
    twin = envelope.get("count", 1) >= 2
    skiff = hull < 1000
    ratio_key = "envelope_to_hull_length_twin" if twin else "envelope_to_hull_length_skiff" if skiff else "envelope_to_hull_length"
    _check_ratio(c, where, "envelope/hull length", env_l / hull, _brief_range(brief, ratio_key))
    _check_ratio(c, where, "envelope fineness", env_l / env_d,
                 _brief_range(brief, "envelope_fineness_skiff" if skiff else "envelope_fineness"))
    _check_ratio(c, where, "gap/envelope diameter", gap / env_d, _brief_range(brief, "gap_to_envelope_diameter"))
    _check_ratio(c, where, "height/LOA", height / loa, _brief_range(brief, "overall_height_to_length"))
    fail = (brief or {}).get("proportions", {}).get("gap_to_envelope_diameter_fail")
    if _is_number(fail) and gap / env_d > fail:
        c.error(where, f"gap/envelope diameter {gap / env_d:.2f} is above the brief's hard limit {fail}")
    depth = (data.get("hull") or {}).get("depth_cm")
    if _is_number(depth):
        _check_ratio(c, where, "hull depth/length", depth / hull, _brief_range(brief, "hull_height_to_length"))
        hard = (brief or {}).get("proportions", {}).get("hull_height_to_length_fail")
        if _is_number(hard) and depth / hull < hard:
            c.error(where, f"hull depth/length {depth / hull:.2f} is below the brief's hard limit {hard}")


def _check_airships(c, entries, families, regions):
    briefs = [e for e in entries.values() if isinstance(e, dict) and e.get("kind") == "brief"]
    brief = briefs[0] if briefs else None
    for name, data in entries.items():
        where = f"airships.{name}"
        if not isinstance(data, dict):
            c.error(where, "an entry must be an object")
            continue
        kind = data.get("kind")
        if kind not in AIRSHIP_KINDS:
            c.error(f"{where}.kind", f"expected one of {', '.join(AIRSHIP_KINDS)}")
            continue
        if kind == "brief":
            if data.get("region") not in regions:
                c.error(f"{where}.region", f"unknown region {data.get('region')!r}")
            for role, swatch in (data.get("palette") or {}).items():
                if not isinstance(swatch, dict):
                    c.error(f"{where}.palette.{role}", "expected {hex, L?, family?, notes?}")
                    continue
                c.hex(swatch.get("hex"), f"{where}.palette.{role}.hex")
                if "family" in swatch:
                    _check_family_ref(c, families, swatch["family"], f"{where}.palette.{role}.family")
                if "L" in swatch and color.is_hex(swatch.get("hex", "")):
                    measured = float(color.hex_to_oklab(swatch["hex"])[0])
                    if abs(measured - swatch["L"]) > 0.03:
                        c.warning(f"{where}.palette.{role}.L", f"{swatch['L']} but {swatch['hex']} has OKLab L {measured:.2f}")
            for rule, value in (data.get("proportions") or {}).items():
                if isinstance(value, list):
                    c.range(value, f"{where}.proportions.{rule}")
                else:
                    c.number(value, f"{where}.proportions.{rule}")
        elif kind == "livery":
            c.text(data.get("description"), f"{where}.description")
            slots = data.get("slots")
            if not isinstance(slots, dict) or not slots:
                c.error(f"{where}.slots", "expected {slot: family name}")
                continue
            for slot, family in slots.items():
                _check_family_ref(c, families, family, f"{where}.slots.{slot}")
        else:
            _check_airship_class(c, where, data, entries, brief)


def validate(bp):
    """Every problem in a loaded blueprint, as a list of Issue (errors, warnings, info)."""
    c = _Checker()
    c.issues.extend(bp.load_issues)
    families = bp.sections.get("families", {})
    regions = bp.sections.get("regions", {})
    moods = bp.sections.get("lighting_moods", {})
    if not _is_number(bp.meta.get("version")):
        c.warning("meta.version", "missing blueprint version")
    for section in ("regions", "families", "characters", "lighting_moods"):
        if not bp.sections.get(section):
            c.error(section, "section is empty")
        lowered = {}
        for name in bp.sections.get(section, {}):
            key = re.sub(r"[^a-z0-9]", "", name.lower())
            if key in lowered:
                c.error(f"{section}.{name}", f"clashes with {lowered[key]!r} (names must differ beyond case and underscores)")
            lowered[key] = name
    if bp.manifest is None:
        c.info("families", f"texture manifest not found at {bp.manifest_path}; texture_set names not checked")
    for name, data in families.items():
        _check_family(c, name, data, bp.manifest)
    for name, data in regions.items():
        _check_region(c, name, data, families, moods)
    for name, data in bp.sections.get("characters", {}).items():
        _check_character(c, name, data, families, regions)
    for name, data in moods.items():
        _check_mood(c, name, data)
    _check_airships(c, bp.sections.get("airships", {}), families, regions)
    return c.issues


# =============================================================================== C++ emitter

def pascal(name):
    """snake_case or Mixed_Case -> PascalCase identifier part ("vale_wilds" -> "ValeWilds")."""
    return "".join(part[:1].upper() + part[1:] for part in re.split(r"[^A-Za-z0-9]+", name) if part)


def _f(value):
    text = f"{float(value):.6f}".rstrip("0")
    return (text + "0" if text.endswith(".") else text) + "f"


def _linear_color(rgb):
    return f"FLinearColor({_f(rgb[0])}, {_f(rgb[1])}, {_f(rgb[2])})"


def _cpp_string(text):
    escaped = str(text).replace("\\", "\\\\").replace('"', '\\"')
    return f'TEXT("{escaped}")'


def emit_cpp(bp, source_note="Game/Tools/shadow-god-design-engine/blueprint/*.json"):
    """C++ header text with the region palettes and the material families."""
    lines = [
        f"// Generated by `sgde blueprint emit-cpp` from {source_note}.",
        "// Do not edit by hand: change the blueprint and run the emitter again.",
        "#pragma once",
        "",
        '#include "CoreMinimal.h"',
        "",
        "namespace ShadowGodsStyle",
        "{",
        "\t/** A material family of the style blueprint; colours are linear. */",
        "\tstruct FMaterialFamily",
        "\t{",
        "\t\tconst TCHAR* Name;",
        "\t\t/** The material instance, MI_SGDE_<Name> by convention. */",
        "\t\tconst TCHAR* Material;",
        "\t\t/** The texture set (T_<Set>_BC/_N/_ORM), or nullptr for a flat colour. */",
        "\t\tconst TCHAR* TextureSet;",
        "\t\tFLinearColor BaseColor;",
        "\t\tfloat Roughness;",
        "\t\tfloat Metallic;",
        "\t\tfloat UVScale;",
        "\t\t/** Colour x intensity; black when the family does not glow. */",
        "\t\tFLinearColor Emissive;",
        "\t\tfloat EdgeWear;",
        "\t\tfloat Grime;",
        "\t};",
        "",
        "\t// Region palettes: <Region>_<Role>, linear (sRGB hex in the comment).",
    ]
    for region in sorted(bp.regions):
        palette = bp.regions[region].get("palette", {})
        for role in ROLES:
            value = palette.get(role)
            if not color.is_hex(value):
                continue
            identifier = f"{pascal(region)}_{pascal(role)}"
            lines.append(f"\tinline const FLinearColor {identifier} = {_linear_color(color.hex_to_linear(value))}; // {value.lower()}")
    lines += ["", "\tnamespace Families", "\t{"]
    names = sorted(bp.families)
    for name in names:
        fam = bp.families[name]
        texture = _cpp_string(fam.texture_set) if fam.texture_set else "nullptr"
        emissive = _linear_color(fam.emissive) if fam.emissive else "FLinearColor(0.0f, 0.0f, 0.0f)"
        lines.append(
            f"\t\tinline const FMaterialFamily {name} = {{ {_cpp_string(fam.name)}, {_cpp_string(fam.ue_material)}, {texture}, "
            f"{_linear_color(fam.base_color)}, {_f(fam.roughness)}, {_f(fam.metallic)}, {_f(fam.uv_scale)}, {emissive}, "
            f"{_f(fam.edge_wear)}, {_f(fam.grime)} }}; // {fam.base_color_hex}")
    lines += ["\t}", "", "\t/** Every family, sorted by name. */", "\tinline const FMaterialFamily* const AllFamilies[] =", "\t{"]
    lines += [f"\t\t&Families::{name}," for name in names]
    lines += ["\t};", f"\tinline constexpr int32 NumFamilies = {len(names)};", "}", ""]
    return "\n".join(lines)


def cpp_identifiers(bp):
    """Every identifier emit_cpp declares (for checks and tests)."""
    identifiers = [f"{pascal(r)}_{pascal(role)}" for r in bp.regions for role in ROLES
                   if color.is_hex(bp.regions[r].get("palette", {}).get(role))]
    return identifiers + list(bp.families)


# =============================================================================== CLI

def _print_issues(issues, strict):
    errors = [i for i in issues if i.level == "error"]
    warnings = [i for i in issues if i.level == "warning"]
    for issue in issues:
        print(issue)
    print(f"{len(errors)} errors, {len(warnings)} warnings")
    return 1 if errors or (strict and warnings) else 0


def _cmd_check(args):
    bp = load_blueprint(args.path, args.manifest)
    issues = validate(bp)
    # Identifier clashes only show up in the emitted header.
    seen = {}
    for identifier in cpp_identifiers(bp):
        if not IDENTIFIER.match(identifier) or "__" in identifier:
            issues.append(Issue("error", "emit-cpp", f"{identifier!r} is not a valid C++ identifier"))
        if identifier in seen:
            issues.append(Issue("error", "emit-cpp", f"{identifier!r} is declared twice"))
        seen[identifier] = True
    print(f"blueprint: {len(bp.files)} files, {len(bp.regions)} regions, {len(bp.families)} families, "
          f"{len(bp.characters)} characters, {len(bp.lighting_moods)} lighting moods, {len(bp.airships)} airship entries")
    return _print_issues(issues, args.strict)


def _show_families(bp):
    print("albedo: sRGB value of the luminance (non-metals) or the brightest channel (metals)")
    print(f"{'family':24} {'base':8} {'albedo':>6} {'rough':>5} {'metal':>5} {'texture set':18} {'uv':>4} {'emissive':18} material")
    for name in sorted(bp.families):
        f = bp.families[name]
        emissive = f"{f.emissive_hex} x{f.emissive_intensity:g}" if f.emissive else "-"
        print(f"{name:24} {f.base_color_hex:8} {albedo_check_value(f.base_color_hex, f.is_metal):6.0f} {f.roughness:5.2f} {f.metallic:5.2f} "
              f"{f.texture_set or '-':18} {f.uv_scale:4.2g} {emissive:18} {f.ue_material}")


def _show_regions(bp):
    for name, data in bp.regions.items():
        palette = " ".join(f"{role}={data.get('palette', {}).get(role, '?')}" for role in ROLES)
        vk = data.get("value_key", {})
        print(f"{name} ({data.get('display_name', '')}): {data.get('mood', '')}")
        print(f"  palette: {palette}")
        print(f"  value: {vk.get('key')} key, median L {vk.get('median')}, near black {vk.get('near_black')}; "
              f"chroma median {data.get('saturation', {}).get('chroma_median')}; detail {data.get('detail_density')}")
        print(f"  families: {', '.join(data.get('families', []))}")
        print(f"  references: {', '.join((data.get('references') or {}).get('folders', []))}")


def _show_characters(bp):
    for name, data in bp.characters.items():
        if data.get("kind") == "race":
            print(f"{name:22} race       scale {data.get('scale')}")
        else:
            print(f"{name:22} archetype  {data.get('height_cm')} cm, {data.get('heads_tall')} heads, shoulder/hip {data.get('shoulder_to_hip')}, "
                  f"{data.get('silhouette')}, hem {data.get('hem')}, headwear {data.get('headwear')}")


def _show_airships(bp):
    for name, data in bp.airships.items():
        kind = data.get("kind")
        if kind == "class":
            size, env = data.get("size", {}), data.get("envelope", {})
            print(f"{name:22} class   LOA {size.get('loa_cm', 0) / 100:g} m, hull {size.get('hull_length_cm', 0) / 100:g} m, "
                  f"{env.get('count', 1)} x envelope {env.get('length_cm', 0) / 100:g} x {env.get('diameter_cm', 0) / 100:g} m, "
                  f"gap {env.get('gap_cm', 0) / 100:g} m, livery {data.get('livery')}: {data.get('primary_feature', '')}")
        elif kind == "livery":
            print(f"{name:22} livery  {data.get('description', '')}")
        else:
            print(f"{name:22} {kind:7} {data.get('description', '')[:110]}")


def _show_moods(bp):
    for name, data in bp.lighting_moods.items():
        light = data.get("sun") or data.get("moon") or {}
        body = "sun" if data.get("sun") else "moon"
        print(f"{name:10} {body} {light.get('elevation_deg')} deg, key {light.get('key_color')} ({light.get('kelvin')} K), "
              f"EV100 {data.get('exposure', {}).get('ev100_min')}-{data.get('exposure', {}).get('ev100_max')}  "
              f"fog {data.get('fog', {}).get('density')}  clouds {data.get('clouds', {}).get('coverage')}  {data.get('description', '')}")


def _cmd_show(args):
    if args.section == "schema":
        print(__doc__.split("Schema", 1)[1].lstrip(" ("))
        return 0
    bp = load_blueprint(args.path)
    if not args.section:
        print(f"files: {', '.join(file_label(f) for f in bp.files)}")
        for section in ("regions", "families", "characters", "lighting_moods", "airships"):
            names = sorted(bp.sections.get(section, {}))
            print(f"{section} ({len(names)}): {', '.join(names)}")
        return 0
    if args.section not in SECTIONS:
        print(f"unknown section {args.section!r}; expected one of {', '.join(SECTIONS)} or schema", file=sys.stderr)
        return 2
    if args.entry:
        table = bp.sections.get(args.section, {})
        if args.entry not in table:
            print(f"no {args.entry!r} in {args.section}", file=sys.stderr)
            return 1
        print(json.dumps(table[args.entry], indent=2, ensure_ascii=False))
        return 0
    {"families": _show_families, "regions": _show_regions, "characters": _show_characters,
     "lighting_moods": _show_moods, "airships": _show_airships,
     "meta": lambda b: print(json.dumps(b.meta, indent=2))}[args.section](bp)
    return 0


def _cmd_emit(args):
    bp = load_blueprint(args.path)
    errors = [i for i in validate(bp) if i.level == "error"]
    if errors and not args.force:
        for issue in errors:
            print(issue, file=sys.stderr)
        print("the blueprint has errors; fix them (or pass --force)", file=sys.stderr)
        return 1
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(emit_cpp(bp), encoding="utf-8")
    print(f"{len(bp.regions)} region palettes and {len(bp.families)} families -> {out}")
    return 0


def register(subparsers):
    parser = subparsers.add_parser("blueprint", help="check, show or export the style blueprint")
    parser.add_argument("--path", help="blueprint file or folder (default blueprint/)")
    commands = parser.add_subparsers(dest="blueprint_command", metavar="<blueprint command>")

    check = commands.add_parser("check", help="validate the blueprint (exit 1 on errors)")
    check.add_argument("--manifest", help="texture manifest (default <art root>/Source/Textures/manifest.json)")
    check.add_argument("--strict", action="store_true", help="fail on warnings too")
    check.set_defaults(func=_cmd_check)

    show = commands.add_parser("show", help="print the blueprint, a section or one entry")
    show.add_argument("section", nargs="?", help=f"one of {', '.join(SECTIONS)}, or schema")
    show.add_argument("entry", nargs="?", help="one entry of the section, printed as JSON")
    show.set_defaults(func=_cmd_show)

    emit = commands.add_parser("emit-cpp", help="write a C++ header with the palettes and families")
    emit.add_argument("--out", required=True, help="header path to write")
    emit.add_argument("--force", action="store_true", help="emit even when the blueprint has errors")
    emit.set_defaults(func=_cmd_emit)

    parser.set_defaults(func=lambda args: parser.print_help() or 2)
