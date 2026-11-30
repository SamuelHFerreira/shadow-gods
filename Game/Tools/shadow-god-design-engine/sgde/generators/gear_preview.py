"""Dressed-mannequin previews: the idle-posed body (and undersuit) with gear placed exactly as the
game attaches it (bone x attach transform from the manifest), rendered from the front, three
quarters and the back. Used to judge looks before Unreal sees them.

    python3 -m sgde.generators.gear_preview <look> [<look> ...] [--out DIR] [--manifest PATH]

<look> is an archetype from specs/gear/_looks.json ("Class_Warrior", ...); "all" renders every look
(one sheet per look plus a lineup).
"""
import argparse
import functools
import json
from pathlib import Path

import numpy as np

from .. import paths
from ..mesh import merge
from . import gear_body


@functools.lru_cache(maxsize=2)
def body(name):
    from ..skinning import SkinnedBody
    return SkinnedBody(paths.design_dir() / "Bodies" / f"SKM_{name}_Simple.glb")


@functools.lru_cache(maxsize=2)
def idle_bones(name):
    """CS matrices of every joint in the idle pose (rotations from the clip, lengths from the body)."""
    data = gear_body.load()
    b = data["bodies"][name]
    sk = body(name)
    return np.stack([gear_body._idle_matrix(data, b, j) for j in sk.joint_names])


def posed_body(name, hide=(), skin="Skin_Medium", region_slots=None):
    """The idle-posed body mesh; with the region split (garment.split_body) hidden regions drop out."""
    sk = body(name)
    mesh = sk.pose(idle_bones(name))
    try:
        from .garment import face_regions
        regions = face_regions(sk)
        names = ["Body_Head", "Body_Neck", "Body_Torso", "Body_Pelvis", "Body_UpperArms", "Body_Forearms", "Body_Hands",
                 "Body_Thighs", "Body_Shins", "Body_Feet"]
        keep = ~np.isin(regions, [names.index(h) for h in hide if h in names])
        slots = region_slots or {}
        mesh.slot_names = [slots.get(n, skin) for n in names]
        mesh.face_slots = np.asarray(regions, np.int32)
        mesh._dedupe_slots()
        mesh = mesh.subset(keep)
    except Exception:
        mesh.set_slot(skin)
    return mesh


def posed_garment(body_name, glb, family=None):
    from ..skinning import SkinnedBody
    g = SkinnedBody(glb)
    m = g.pose(idle_bones(body_name))
    if family:
        m.set_slot(family)
    return m


def place(mesh, entry, body_name):
    """A gear mesh placed by one attach entry ({bone, t, q, s}) on the idle-posed body."""
    from ..skinning import quat_to_matrix
    sk = body(body_name)
    bone = idle_bones(body_name)[sk.joint(entry["bone"])]
    rel = np.eye(4)
    rel[:3, :3] = quat_to_matrix(entry["q"]) @ np.diag(entry["s"])
    rel[:3, 3] = entry["t"]
    out = mesh.copy()
    return out.transform(bone @ rel)


def to_view(mesh):
    """CS -> preview axes (X forward, Y right, Z up) so "front" views show the face."""
    m = mesh.copy()
    return m.transform(np.block([[gear_body.BODY_TO_CS.T, np.zeros((3, 1))], [np.zeros((1, 3)), np.ones((1, 1))]]))


def render_sheet(meshes, title, size=420):
    from PIL import Image, ImageDraw
    from .. import preview as pv
    mesh = merge([to_view(m) for m in meshes])
    lo, hi = mesh.bounds()
    centre = (lo + hi) / 2.0
    tiles = []
    for label, yaw in (("front", 0.0), ("three-quarter", 40.0), ("side", 90.0), ("back", 180.0)):
        cam = pv.Camera.orbit(centre, 330.0, yaw, 6.0, 38.0)
        img = Image.fromarray(pv.render(mesh, cam, size, int(size * 1.35), 2))
        ImageDraw.Draw(img).text((8, 6), f"{title} {label}", fill=(230, 230, 230))
        tiles.append(img)
    sheet = Image.new("RGB", (size * len(tiles), int(size * 1.35)))
    for i, t in enumerate(tiles):
        sheet.paste(t, (i * size, 0))
    return sheet


def load_manifest(path=None):
    path = Path(path) if path else paths.design_dir() / "Meshes" / "manifest.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    return {a["name"]: a for a in data["assets"]}, path.parent


def load_looks():
    return json.loads((paths.SPECS_DIR / "gear" / "_looks.json").read_text(encoding="utf-8"))


def garment_covers(body_name):
    """{garment name: [regions it covers]} from the garments manifest."""
    path = paths.design_dir() / "Garments" / "manifest.json"
    out = {}
    if path.exists():
        for a in json.loads(path.read_text(encoding="utf-8"))["assets"]:
            if a.get("body") == body_name and a["name"].startswith(f"SKM_Garment_{body_name}_"):
                out[a["name"][len(f"SKM_Garment_{body_name}_"):]] = a.get("covers", [])
    return out


def resolve(doc, archetype, race="Race_Human"):
    """A look with its race head folded in: body, skin, body_slots, hide (incl. garment cover),
    garments [(name, family)], items [(asset, side or None, role)], head_scale."""
    look = doc["looks"][archetype]
    body_name = look.get("body", "Manny")
    items = []
    for item in look.get("gear", []):
        if isinstance(item, str):
            items.append((item, None, ""))
        else:
            items.append((item["piece"], item.get("side"), item.get("role", "")))
    hide = set(look.get("hide", []))
    if look.get("head") == "race":
        rh = doc["race_heads"].get(race, doc["race_heads"]["Race_Human"])[body_name]
        hair = set(rh.get("hair", []))
        for g in rh["gear"]:
            if look.get("race_hair", True) or g not in hair:
                items.insert(0, (g, None, ""))
        hide.add("Body_Head")
    covers = garment_covers(body_name)
    garments = [(g["name"], g.get("family")) for g in look.get("garments", [])]
    names = {g for g, _ in garments}
    for g, _ in garments:
        hide.update(covers.get(g, []))
    if {"Tunic", "Trousers"} <= names:
        hide.add("Body_Pelvis")
    return {"body": body_name, "skin": look.get("skin", "Skin_Medium"), "body_slots": look.get("body_slots", {}),
            "hide": sorted(hide), "garments": garments, "items": items,
            "head_scale": doc.get("race_head_scale", {}).get(race, 1.0)}


def dress(resolved, manifest, root):
    """Meshes for one resolved look: posed body (covered regions hidden), garments, gear."""
    from ..gltf import read_glb
    body_name = resolved["body"]
    garments_dir = paths.design_dir() / "Garments"
    meshes = []
    for name, family in resolved["garments"]:
        glb = garments_dir / body_name / f"SKM_Garment_{body_name}_{name}.glb"
        if glb.exists():
            meshes.append(posed_garment(body_name, glb, family))
    meshes.insert(0, posed_body(body_name, resolved["hide"], resolved["skin"], resolved["body_slots"]))
    for key, side, _ in resolved["items"]:
        asset = manifest.get(key)
        if not asset:
            print(f"  (missing {key})")
            continue
        mesh, _ = read_glb(root / asset["glb"])
        for entry in asset["extras"]["gear"]["attach"][body_name]:
            if side is not None and entry["side"] != side:
                continue
            meshes.append(place(mesh, entry, body_name))
    return meshes


def main(argv=None):
    parser = argparse.ArgumentParser(description="render dressed mannequins from specs/gear/_looks.json")
    parser.add_argument("looks", nargs="+")
    parser.add_argument("--race", default="Race_Human")
    parser.add_argument("--out", default=str(paths.design_dir() / "previews" / "gear"))
    parser.add_argument("--manifest", default=None)
    parser.add_argument("--lineup", default="", help="also write a lineup of the front views to this file name")
    args = parser.parse_args(argv)
    doc = load_looks()
    manifest, root = load_manifest(args.manifest)
    names = sorted(doc["looks"]) if args.looks == ["all"] else args.looks
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    fronts = []
    for name in names:
        race = args.race
        if ":" in name:
            name, race = name.split(":")
        sheet = render_sheet(dress(resolve(doc, name, race), manifest, root), f"{name} {race}")
        path = out / f"look_{name}{'' if race == 'Race_Human' else '_' + race}.png"
        sheet.save(path)
        fronts.append(sheet.crop((0, 0, sheet.width // 4 * 2, sheet.height)))
        print(path, flush=True)
    if args.lineup and fronts:
        from PIL import Image
        w = fronts[0].width // 2
        h = fronts[0].height // 2
        cols = min(6, len(fronts))
        rows = (len(fronts) + cols - 1) // cols
        sheet = Image.new("RGB", (w * cols, h * rows))
        for i, f in enumerate(fronts):
            sheet.paste(f.resize((w, h)), ((i % cols) * w, (i // cols) * h))
        sheet.save(out / args.lineup)
        print(out / args.lineup)


if __name__ == "__main__":
    main()
