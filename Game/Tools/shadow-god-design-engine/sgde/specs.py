"""Design specs and the build: spec JSON -> generator -> .glb files, previews and manifest.json.

A spec:
    {"kind": "rock", "name": "Rock_Boulder_A", "kit": "Nature", "seed": 7,
     "params": {...}, "palette_roles": {"primary": "Stone_Rock", ...},
     "inspired_by": ["..."], "notes": "..."}
palette_roles (optional, written by `sgde refs propose`) maps roles to blueprint families and
reaches generators as spec.palette_roles. Params starting with "_" (measured data) are kept in
spec.params but not merged into the generator's params.

`sgde build <spec.json|dir> [--out DIR] [--preview]` writes, under DIR (default
<art root>/Source/Design/Meshes):
    <Kit>/<Name>.glb            one per asset a generator returns
    _previews/<Kit>/<Name>.png  4-view contact sheet (with --preview), plus generator views
    manifest.json               every asset built into DIR so far (entries are replaced by name)
The Unreal step (SHADOWGODS_ART_STEPS=meshes) imports what the manifest lists.
With --json the build prints {"assets": [manifest entries], "previews": [png paths], "manifest":
path} on stdout and its progress on stderr; --check only validates the specs. `sgde kinds --json`
lists the generator kinds as JSON.
"""
import functools
import hashlib
import json
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

from . import __version__, gltf, palette, paths
from .generators import deep_merge, get, kinds

MANIFEST_VERSION = 1
UE_ROOT = "/ShadowGodsArt/Meshes"
NAME_CHARS = set("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")


@dataclass
class Spec:
    kind: str
    name: str
    kit: str = "Misc"
    seed: int = 0
    params: dict = field(default_factory=dict)
    inspired_by: list = field(default_factory=list)
    notes: str = ""
    path: str = ""
    palette_roles: dict = field(default_factory=dict)  # role -> family (from `sgde refs propose`)

    @classmethod
    def from_dict(cls, data, path=""):
        missing = [k for k in ("kind", "name") if k not in data]
        if missing:
            raise ValueError(f"{path or 'spec'}: missing {', '.join(missing)}")
        unknown = set(data) - {"kind", "name", "kit", "seed", "params", "palette_roles", "inspired_by", "notes"}
        if unknown:
            raise ValueError(f"{path or 'spec'}: unknown fields {sorted(unknown)}")
        for key in ("name", "kit"):
            value = str(data.get(key, "Misc"))
            if not value or set(value) - NAME_CHARS:
                raise ValueError(f"{path or 'spec'}: {key} '{value}' must use letters, digits and _ only")
        return cls(kind=str(data["kind"]), name=str(data["name"]), kit=str(data.get("kit", "Misc")),
                   seed=int(data.get("seed", 0)), params=dict(data.get("params", {})),
                   inspired_by=list(data.get("inspired_by", [])), notes=str(data.get("notes", "")), path=str(path),
                   palette_roles=dict(data.get("palette_roles", {})))


def load_spec(path):
    with open(path, "r", encoding="utf-8") as handle:
        return Spec.from_dict(json.load(handle), path)


def find_specs(target):
    """Spec files under a path (a file, or every *.json below a directory, sorted)."""
    target = Path(target)
    if target.is_dir():
        return sorted(p for p in target.rglob("*.json") if not p.name.startswith("_"))
    return [target]


def default_out_dir():
    return paths.design_dir() / "Meshes"


def _hash_file(path):
    digest = hashlib.sha1()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def _check(asset):
    """Hard errors stop the build. Notes: open or non-manifold edges, and faces disagreeing with
    their normals when they are under 2% (folds deep inside SDF cracks); more is an error."""
    hard = [p for p in asset.mesh.validate(winding_tolerance=0.02) if "edges" not in p]
    soft = [p for p in asset.mesh.validate() if p not in hard]
    return hard, soft


@functools.lru_cache(maxsize=None)
def texture_mean(texture_set):
    """Mean linear albedo, roughness and metallic of a generated texture set (from the PNGs in
    <art root>/Source/Textures), so Unreal can tint the texture to the blueprint's colour."""
    if not texture_set:
        return None
    folder = paths.art_root() / "Source" / "Textures"
    bc, orm = folder / f"T_{texture_set}_BC.png", folder / f"T_{texture_set}_ORM.png"
    if not bc.exists() or not orm.exists():
        return None
    try:
        from PIL import Image
        import numpy as np
        with Image.open(bc) as image:
            c = np.asarray(image.convert("RGB").resize((64, 64), Image.BILINEAR), np.float64) / 255.0
        linear = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
        with Image.open(orm) as image:
            m = np.asarray(image.convert("RGB").resize((64, 64), Image.BILINEAR), np.float64) / 255.0
    except OSError:
        return None
    return {"albedo": [round(float(v), 5) for v in linear.reshape(-1, 3).mean(axis=0)],
            "roughness": round(float(m[..., 1].mean()), 4), "metallic": round(float(m[..., 2].mean()), 4)}


def _socket(socket):
    """Normalised socket: name, position_cm, rotation_deg (pitch, yaw, roll as Unreal's FRotator),
    scale, tag."""
    return {"name": str(socket["name"]),
            "position_cm": [round(float(v), 4) for v in socket["position_cm"]],
            "rotation_deg": [round(float(v), 4) for v in socket.get("rotation_deg", (0.0, 0.0, 0.0))],
            "scale": [float(v) for v in socket.get("scale", (1.0, 1.0, 1.0))],
            "tag": str(socket.get("tag", ""))}


def _material_hint(fam):
    """What the Unreal step needs to make MI_SGDE_<Family> from the blueprint."""
    keys = ("base_color", "roughness", "metallic", "texture_set", "tile_cm", "edge_wear", "grime", "emissive", "tags")
    hint = {k: (list(fam[k]) if isinstance(fam[k], tuple) else fam[k]) for k in keys}
    hint["texture_mean"] = texture_mean(fam.get("texture_set"))
    return hint


def build_spec(spec, out_dir, preview=False, log=print, previews=None):
    """Run one spec and write its assets. Returns the manifest entries; the paths of the preview
    images written are appended to `previews` when it is a list."""
    gen = get(spec.kind)
    # Underscore-prefixed params (_measured, _palette from `sgde refs propose`) are notes for
    # people, not generator inputs; generators read spec.params if they want them.
    params = deep_merge(gen.defaults, {k: v for k, v in spec.params.items() if not k.startswith("_")})
    started = time.time()
    assets = gen.fn(spec, params)
    entries = []
    for asset in assets:
        if set(asset.name) - NAME_CHARS:
            raise ValueError(f"asset name '{asset.name}' must use letters, digits and _ only")
        kit = asset.kit or spec.kit
        hard, soft = _check(asset)
        if hard:
            raise RuntimeError(f"{spec.name}/{asset.name}: invalid mesh: {'; '.join(hard)}")
        for note in soft:
            log(f"  note: {asset.name}: {note}")
        glb = Path(out_dir) / kit / f"{asset.name}.glb"
        glb.parent.mkdir(parents=True, exist_ok=True)
        mesh = asset.mesh
        factors = palette.material_factors(mesh.slot_names)
        extras = {"sgde": {"kind": spec.kind, "spec": spec.name, "seed": spec.seed, "kit": kit, "pivot": asset.pivot}}
        gltf.write_glb(glb, mesh, f"SM_{asset.name}", factors, extras)
        stats = mesh.stats()
        slot_materials = {s: factors[s]["ue_material"] for s in mesh.slot_names if factors[s].get("ue_material")}
        materials = material_hints(mesh.slot_names)
        entry = {
            "name": asset.name,
            "asset": f"SM_{asset.name}",
            "kit": kit,
            "kind": spec.kind,
            "spec": spec.name,
            "seed": spec.seed,
            "glb": glb.relative_to(out_dir).as_posix(),
            "hash": _hash_file(glb),
            "ue_path": f"{UE_ROOT}/{kit}/SM_{asset.name}",
            "slots": list(mesh.slot_names),
            "slot_materials": slot_materials,
            "materials": materials,
            "nanite": bool(asset.nanite),
            "collision": asset.collision,
            "triangles": stats["triangles"],
            "vertices": stats["vertices"],
            "bounds_cm": {"min": stats["bounds_min_cm"], "max": stats["bounds_max_cm"]},
            "pivot": asset.pivot,
            "two_sided_distance_field": bool(asset.two_sided_distance_field),
            "full_precision_uvs": bool(asset.full_precision_uvs),
            "sockets": [_socket(s) for s in asset.sockets],
            "extras": asset.extras,
        }
        entries.append(entry)
        log(f"  {kit}/{asset.name}: {stats['triangles']:,} tris, slots {', '.join(mesh.slot_names)}")
    if preview:
        from . import preview as pv
        written = []
        if gen.preview:
            written += gen.preview(spec, params, assets, Path(out_dir) / "_previews")
        for asset in assets:
            if not asset.preview:
                continue
            kit = asset.kit or spec.kit
            png = Path(out_dir) / "_previews" / kit / f"{asset.name}.png"
            pv.save_png(pv.contact_sheet(asset.mesh, asset.name, 512, 2), png)
            written.append(png)
        for png in written:
            log(f"  preview {png}")
        if previews is not None:
            previews.extend(str(png) for png in written)
    log(f"  {spec.name}: {len(entries)} asset(s) in {time.time() - started:.1f}s")
    return entries


def update_manifest(out_dir, entries):
    """Merge entries into <out_dir>/manifest.json (same kit and name replaces); drop entries
    whose .glb has gone."""
    path = Path(out_dir) / "manifest.json"
    existing = []
    if path.exists():
        try:
            existing = json.loads(path.read_text(encoding="utf-8")).get("assets", [])
        except (OSError, ValueError):
            existing = []
    keys = {(e["kit"], e["name"]) for e in entries}
    kept = [e for e in existing if (e.get("kit"), e.get("name")) not in keys and (Path(out_dir) / e.get("glb", "")).exists()]
    assets = sorted(kept + entries, key=lambda e: (e["kit"], e["name"]))
    document = {
        "generator": f"shadow-god-design-engine {__version__}",
        "version": MANIFEST_VERSION,
        "units": "centimetres; Unreal axes X forward, Y right, Z up",
        "ue_root": UE_ROOT,
        "assets": assets,
    }
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(document, indent=1), encoding="utf-8")
    tmp.replace(path)
    return path


def material_hints(slots):
    """The manifest's "materials" for a mesh with these slots (Landform adds its layer families)."""
    families = list(slots)
    if "Landform" in families:
        families += [name for name, _ in palette.LANDFORM_LAYERS.values()]
    return {s: _material_hint(palette.family(s)) for s in families if palette.family(s).get("known")}


def refresh_hints(out_dir):
    """Recompute every manifest entry's material hints (texture set, colour, roughness, metallic,
    wear, grime, texture means) from the current blueprint and textures without rebuilding any
    mesh: Unreal's MI_SGDE_<Family> instances follow a blueprint edit after the next "meshes" step.
    Returns (manifest path, entries changed)."""
    path = Path(out_dir) / "manifest.json"
    document = json.loads(path.read_text(encoding="utf-8"))
    changed = 0
    for entry in document.get("assets", []):
        hints = json.loads(json.dumps(material_hints(entry.get("slots", []))))
        if hints != entry.get("materials"):
            entry["materials"] = hints
            changed += 1
    tmp = path.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(document, indent=1), encoding="utf-8")
    tmp.replace(path)
    return path, changed


# ---------------------------------------------------------------------------------------- CLI

def register(subparsers):
    parser = subparsers.add_parser("build", help="build specs into .glb meshes, previews and manifest.json")
    parser.add_argument("target", help="a spec .json or a directory of specs")
    parser.add_argument("--out", help="output directory (default <art root>/Source/Design/Meshes)")
    parser.add_argument("--preview", action="store_true", help="also render preview images")
    parser.add_argument("--only", default="", help="comma list of spec names to build from a directory")
    parser.add_argument("--jobs", type=int, default=1, help="build this many specs in parallel processes")
    parser.add_argument("--json", action="store_true",
                        help="print a JSON summary (assets, previews, manifest) on stdout; progress goes to stderr")
    parser.add_argument("--check", action="store_true", help="only load and validate the specs (fields, names, a known kind); build nothing")
    parser.set_defaults(func=_cli_build)
    hints = subparsers.add_parser("hints", help="refresh manifest.json's material hints from the current blueprint and "
                                                "textures (no mesh is rebuilt)")
    hints.add_argument("--out", help="mesh output directory holding manifest.json (default <art root>/Source/Design/Meshes)")
    hints.set_defaults(func=_cli_hints)
    listing = subparsers.add_parser("kinds", help="list the generator kinds")
    listing.add_argument("--json", action="store_true", help="print the kinds as JSON")
    listing.set_defaults(func=_cli_kinds)


def check_specs(specs):
    """Problems that would stop a build before any geometry is made: an unknown kind (fields and
    names are already checked by Spec.from_dict)."""
    known = kinds()
    return [f"{spec.path or spec.name}: unknown kind '{spec.kind}' (known: {', '.join(known)})"
            for spec in specs if spec.kind not in known]


def _cli_build(args):
    out_dir = Path(args.out) if args.out else default_out_dir()
    only = {s.strip() for s in args.only.split(",") if s.strip()}
    # With --json, stdout carries only the summary; progress goes to stderr.
    progress = sys.stderr if args.json else sys.stdout
    specs = []
    for path in find_specs(args.target):
        spec = load_spec(path)
        if not only or spec.name in only:
            specs.append(spec)
    if not specs:
        print(f"no specs found in {args.target}", file=sys.stderr)
        return 1
    if args.check:
        problems = check_specs(specs)
        for problem in problems:
            print(f"error: {problem}", file=sys.stderr)
        if problems:
            return 1
        if args.json:
            print(json.dumps({"specs": [{"name": s.name, "kind": s.kind, "kit": s.kit, "path": s.path} for s in specs]}, indent=1))
        else:
            print(f"{len(specs)} spec(s) OK")
        return 0
    if not palette.blueprint_available():
        print("(blueprint not available: slot colours fall back to neutral grey)", file=progress)
    all_entries, all_previews = [], []
    if args.jobs > 1 and len(specs) > 1:
        from concurrent.futures import ProcessPoolExecutor
        with ProcessPoolExecutor(max_workers=min(args.jobs, len(specs))) as pool:
            futures = [(spec, pool.submit(_build_one, spec, out_dir, args.preview, args.json)) for spec in specs]
            for spec, future in futures:
                entries, previews = future.result()
                all_entries += entries
                all_previews += previews
    else:
        for spec in specs:
            entries, previews = _build_one(spec, out_dir, args.preview, args.json)
            all_entries += entries
            all_previews += previews
    manifest = update_manifest(out_dir, all_entries)
    if args.json:
        print(json.dumps({"assets": all_entries, "previews": all_previews, "manifest": str(manifest)}, indent=1))
    else:
        print(f"{len(all_entries)} asset(s); manifest {manifest}")
    return 0


def _cli_hints(args):
    out_dir = Path(args.out) if args.out else default_out_dir()
    if not (out_dir / "manifest.json").exists():
        print(f"no manifest.json in {out_dir}", file=sys.stderr)
        return 1
    if not palette.blueprint_available():
        print("blueprint not available: hints not refreshed", file=sys.stderr)
        return 1
    path, changed = refresh_hints(out_dir)
    print(f"{changed} asset(s) with new material hints; manifest {path}")
    return 0


def _build_one(spec, out_dir, preview, to_stderr=False):
    """Build one spec (also in a worker process): (manifest entries, preview paths)."""
    stream = sys.stderr if to_stderr else sys.stdout
    print(f"{spec.name} ({spec.kind})", file=stream, flush=True)
    previews = []
    entries = build_spec(spec, out_dir, preview, log=lambda message: print(message, file=stream, flush=True), previews=previews)
    return entries, previews


def _cli_kinds(args):
    if args.json:
        print(json.dumps([{"kind": kind, "description": gen.description} for kind, gen in kinds().items()], indent=1))
        return 0
    for kind, gen in kinds().items():
        print(f"{kind:20s} {gen.description}")
    return 0
