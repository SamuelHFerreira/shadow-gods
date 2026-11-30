"""kind "sdf_creature": an SDF sculpt of a large monster as one static Nanite mesh (a boss set-piece).

The body is built from parts, each a chain of round cones (sgde.sdf.round_cone) through control
points with a radius per point, smoothly unioned:
- spine: the neck (and as much body as shows) [{"p": [x, y, z], "r": radius}], with dorsal
  plates along its crest;
- head: a cranium, a tapering snout, brow ridges, cheekbones, eye sockets with eyes, nostrils,
  a lower jaw hinged behind the eyes and opened by jaw_open_deg, and rows of teeth;
- horns: curved, tapering chains (Catmull-Rom through their points) swept back from the skull;
- limbs: chains (shoulder, elbow, wrist, hand) with muscle bulges, digits and claws.
Scales are displacement: 3D Worley cells (two sizes, finer on the head and hands) raised into
domed scales with grooves between them, and transverse ventral plates under the neck. A
collar ring (the Collar-Scar) can be raised and given its own glowing slot.

Defaults are Arkhmuth, the Jaw That Remains (GDD continent-07): a 14 m head resting on the
Crown of Teeth's ledge (Z = 0) facing +X, the neck curving back over the lip (lip_x_cm) and
down the Wound's wall, two forelimbs gripping the lip with their claws dug into the ledge, and
the Collar-Scar at the base of the neck. Everything below cut_z_cm is cut off.

Vertex colours: R ambient occlusion, G convexity (worn scale edges), B a per-scale random value,
A soot: blackened scale edges and crevices (the GDD's soot-black edge mask). Slots:
Scale_BurnedIvory (hide), Horn_Pale (horns and claws), Bone_Aged (teeth, eyes), Metal_Gilt (the
eyes' gold rims), Glow_Wound (the Collar-Scar).
"""
import math

import numpy as np

from .. import mesher, sdf
from .. import parametric as pm
from ..mesh import Mesh, merge, smoothstep
from ..noise import Noise
from . import Asset, generator

ARKHMUTH = {
    "lip_x_cm": -750.0,
    "cut_z_cm": -1500.0,
    "voxel_cm": 10.0,
    "spine": [
        {"p": [-560.0, 0.0, 330.0], "r": 300.0},
        {"p": [-900.0, 0.0, 380.0], "r": 330.0},
        {"p": [-1250.0, 0.0, 300.0], "r": 380.0},
        {"p": [-1550.0, 0.0, 20.0], "r": 450.0},
        {"p": [-1800.0, 0.0, -450.0], "r": 560.0},
        {"p": [-2000.0, 0.0, -1100.0], "r": 700.0},
        {"p": [-2100.0, 0.0, -1800.0], "r": 780.0},
    ],
    "collar_t": 0.42,          # where the Collar-Scar rings the spine (0 = head end, 1 = last point)
    "collar_cm": 70.0,
    "plates": {"count": 11, "height_cm": [200.0, 380.0], "length_cm": [190.0, 330.0], "from_t": 0.05, "to_t": 0.85},
    "head": {"center": [0.0, 0.0, 300.0], "length_cm": 1400.0, "width_cm": 680.0, "height_cm": 520.0, "jaw_open_deg": 4.0,
             "teeth": 13, "tooth_cm": 75.0},
    "horns": [
        {"points": [[-420.0, 230.0, 470.0], [-760.0, 380.0, 640.0], [-1120.0, 470.0, 640.0], [-1420.0, 480.0, 520.0]], "r": [80.0, 6.0]},
        {"points": [[-420.0, -230.0, 470.0], [-760.0, -380.0, 640.0], [-1120.0, -470.0, 640.0], [-1420.0, -480.0, 520.0]], "r": [80.0, 6.0]},
        {"points": [[-250.0, 330.0, 330.0], [-560.0, 560.0, 420.0], [-820.0, 660.0, 380.0]], "r": [48.0, 4.0]},
        {"points": [[-250.0, -330.0, 330.0], [-560.0, -560.0, 420.0], [-820.0, -660.0, 380.0]], "r": [48.0, 4.0]},
        {"points": [[-80.0, 330.0, 150.0], [-300.0, 520.0, 160.0], [-460.0, 590.0, 110.0]], "r": [34.0, 3.0]},
        {"points": [[-80.0, -330.0, 150.0], [-300.0, -520.0, 160.0], [-460.0, -590.0, 110.0]], "r": [34.0, 3.0]},
    ],
    "limbs": [
        {"points": [[-1900.0, 700.0, -1100.0], [-1450.0, 1000.0, -420.0], [-950.0, 1000.0, 70.0], [-500.0, 1060.0, 95.0]],
         "r": [420.0, 270.0, 190.0, 160.0], "digits": 4, "digit_cm": 300.0, "claw_cm": 170.0},
        {"points": [[-1900.0, -700.0, -1100.0], [-1450.0, -1000.0, -420.0], [-950.0, -1000.0, 70.0], [-500.0, -1060.0, 95.0]],
         "r": [420.0, 270.0, 190.0, 160.0], "digits": 4, "digit_cm": 300.0, "claw_cm": 170.0},
    ],
    "scales": {"cell_cm": 62.0, "fine_cell_cm": 40.0, "depth_cm": 7.0, "groove_cm": 6.0, "ventral_cm": 80.0},
    "slots": {"hide": "Scale_BurnedIvory", "horn": "Horn_Pale", "tooth": "Bone_Aged", "eye": "Bone_Aged", "rim": "Metal_Gilt",
              "scar": "Glow_Wound"},
    "nanite": True,
    "collision": "complex",
    "continent": None,         # review copies of the preview go to previews/kingdoms/<continent>/
}


# ===================================================================================== parts

class Part:
    """An SDF with its bounds padded by pad: inside the padded box it is evaluated exactly;
    outside, the distance to the unpadded bounds stands in (a lower bound of the true distance,
    at least pad, so it never makes a false surface and the narrow band stays correct)."""

    def __init__(self, shape, tag, pad):
        self.shape = shape
        self.tag = tag
        lo, hi = shape.bounds
        self.c = 0.5 * (np.asarray(lo, np.float64) + np.asarray(hi, np.float64))
        self.e_in = 0.5 * (np.asarray(hi, np.float64) - np.asarray(lo, np.float64))
        self.e = self.e_in + pad
        self.lo = self.c - self.e
        self.hi = self.c + self.e

    def __call__(self, p):
        a = np.abs(p - self.c)
        inside = np.all(a <= self.e, axis=1)
        out = np.linalg.norm(np.maximum(a - self.e_in, 0.0), axis=1)
        if inside.any():
            out[inside] = self.shape.fn(p[inside])
        return out


def chain(points, radii, samples=4):
    """Round cones through a Catmull-Rom smoothed chain of points with interpolated radii."""
    pts = np.asarray(points, np.float64)
    rad = np.asarray(radii, np.float64)
    if len(pts) > 2:
        dense = pm.catmull_rom(pts, samples)
        t_in = np.linspace(0.0, 1.0, len(pts))
        t_out = np.linspace(0.0, 1.0, len(dense))
        r = np.interp(t_out, t_in, rad) if len(rad) == len(pts) else np.interp(t_out, [0.0, 1.0], [rad[0], rad[-1]])
    else:
        dense, r = pts, (rad if len(rad) == len(pts) else np.array([rad[0], rad[-1]]))
    cones = [sdf.round_cone(dense[i], dense[i + 1], r[i], r[i + 1]) for i in range(len(dense) - 1)]
    return cones, dense, r


class PartSet:
    """Many parts evaluated together: one vectorised box test for all of them per chunk, the exact
    field only where a point is inside a part's padded box, then a smooth union of the two
    nearest parts (the rest are more than the blend radius away wherever it matters)."""

    def __init__(self, parts, k, chunk=40_000):
        self.parts = list(parts)
        self.k = float(k)
        self.chunk = chunk
        self.c = np.array([q.c for q in self.parts]) if self.parts else np.zeros((0, 3))
        self.e = np.array([q.e for q in self.parts]) if self.parts else np.zeros((0, 3))
        self.e_in = np.array([q.e_in for q in self.parts]) if self.parts else np.zeros((0, 3))

    def __call__(self, p):
        p = np.asarray(p, np.float64)
        n = len(p)
        if not self.parts:
            return np.full(n, 1e9)
        out = np.empty(n)
        for a in range(0, n, self.chunk):
            q = p[a:a + self.chunk]
            rel = np.abs(q[:, None, :] - self.c[None])
            inside = np.all(rel <= self.e[None], axis=2)
            box = np.maximum(rel - self.e_in[None], 0.0)
            d = np.sqrt(np.einsum("npk,npk->np", box, box))
            for j in np.nonzero(inside.any(axis=0))[0]:
                sel = inside[:, j]
                d[sel, j] = self.parts[j].shape.fn(q[sel])
            if d.shape[1] == 1:
                out[a:a + self.chunk] = d[:, 0]
                continue
            two = np.partition(d, 1, axis=1)[:, :2]
            out[a:a + self.chunk] = sdf._smin(two[:, 0], two[:, 1], self.k)
        return out


def smooth_union(parts, p, k):
    return PartSet(parts, k)(p)


def _worley(points, cell, seed, chunk=150_000):
    """F1, F2 (cm) and the nearest cell's hash for jittered-grid cells of size `cell`."""
    n = len(points)
    f1 = np.empty(n)
    f2 = np.empty(n)
    ids = np.empty(n)
    offs = np.array([[i, j, k] for i in (-1, 0, 1) for j in (-1, 0, 1) for k in (-1, 0, 1)])
    for a in range(0, n, chunk):
        q = points[a:a + chunk] / cell
        base = np.floor(q).astype(np.int64)
        best1 = np.full(len(q), np.inf)
        best2 = np.full(len(q), np.inf)
        bid = np.zeros(len(q))
        for o in offs:
            c = base + o
            h = (c[:, 0] * 73856093) ^ (c[:, 1] * 19349663) ^ (c[:, 2] * 83492791) ^ (seed * 2654435761)
            h = (h ^ (h >> 13)) * 1274126177
            h = h ^ (h >> 16)
            r = (np.stack([h & 1023, (h >> 10) & 1023, (h >> 20) & 1023], 1).astype(np.float64)) / 1023.0
            feature = c + 0.15 + 0.7 * r
            d = np.linalg.norm(q - feature, axis=1)
            closer = d < best1
            best2 = np.where(closer, best1, np.minimum(best2, d))
            bid = np.where(closer, ((h >> 7) & 4095) / 4095.0, bid)
            best1 = np.where(closer, d, best1)
        f1[a:a + chunk] = best1 * cell
        f2[a:a + chunk] = best2 * cell
        ids[a:a + chunk] = bid
    return f1, f2, ids


def _spine_param(points, polyline):
    """Arc-length parameter (0..1) of the nearest point on a polyline, and the distance to it."""
    seg_a, seg_b = polyline[:-1], polyline[1:]
    d = seg_b - seg_a
    l2 = np.maximum(np.einsum("ij,ij->i", d, d), 1e-9)
    cum = np.concatenate([[0.0], np.cumsum(np.sqrt(l2))])
    best = np.full(len(points), np.inf)
    t = np.zeros(len(points))
    for i in range(len(seg_a)):
        w = np.clip((points - seg_a[i]) @ d[i] / l2[i], 0.0, 1.0)
        q = seg_a[i] + w[:, None] * d[i]
        dist = np.linalg.norm(points - q, axis=1)
        closer = dist < best
        best = np.where(closer, dist, best)
        t = np.where(closer, (cum[i] + w * math.sqrt(l2[i])) / cum[-1], t)
    return t, best


# ==================================================================================== build

def _creature(params, seed):
    head = params["head"]
    hc = np.asarray(head["center"], np.float64)
    L, Wd, H = float(head["length_cm"]), float(head["width_cm"]), float(head["height_cm"])
    parts = []
    k_body = 90.0

    def add(shape, tag, pad=k_body):
        parts.append(Part(shape, tag, pad))

    # Neck/body.
    sp = np.array([s["p"] for s in params["spine"]], np.float64)
    sr = np.array([s["r"] for s in params["spine"]], np.float64)
    cones, spine_line, spine_r = chain(sp, sr, 3)
    for c in cones:
        add(c.scale((1.0, 1.0, 1.0)), "hide")
    # Head: cranium, snout, brows, cheeks.
    back = hc + np.array([-0.18 * L, 0.0, 0.08 * H])
    add(sdf.ellipsoid((0.30 * L, 0.5 * Wd, 0.5 * H), back), "hide")
    snout_a = hc + np.array([0.05 * L, 0.0, 0.0])
    snout_b = hc + np.array([0.52 * L, 0.0, -0.12 * H])
    add(sdf.round_cone(snout_a, snout_b, 0.38 * H, 0.22 * H).scale((1.0, 1.4, 1.0)), "hide")
    # A heavy wedge over the snout: the bridge of the nose running back into the brows.
    add(sdf.round_cone(hc + np.array([-0.1 * L, 0.0, 0.3 * H]), snout_b + np.array([-0.04 * L, 0.0, 0.12 * H]), 0.2 * H, 0.1 * H), "hide", 70.0)
    eye_x = hc[0] + 0.02 * L
    eyes = []
    for sy in (-1.0, 1.0):
        brow_a = np.array([eye_x - 0.12 * L, sy * 0.34 * Wd, hc[2] + 0.36 * H])
        brow_b = np.array([eye_x + 0.14 * L, sy * 0.26 * Wd, hc[2] + 0.26 * H])
        add(sdf.round_cone(brow_a, brow_b, 0.12 * H, 0.06 * H), "hide", 60.0)
        cheek_a = np.array([eye_x - 0.2 * L, sy * 0.40 * Wd, hc[2] - 0.12 * H])
        cheek_b = np.array([eye_x + 0.2 * L, sy * 0.30 * Wd, hc[2] - 0.22 * H])
        add(sdf.round_cone(cheek_a, cheek_b, 0.13 * H, 0.07 * H), "hide", 60.0)
        eyes.append(np.array([eye_x + 0.05 * L, sy * 0.30 * Wd, hc[2] + 0.17 * H]))
    # Lower jaw, hinged behind the eyes and opened a little.
    hinge = hc + np.array([-0.2 * L, 0.0, -0.2 * H])
    chin = hc + np.array([0.42 * L, 0.0, -0.27 * H])
    ang = math.radians(float(head.get("jaw_open_deg", 4.0)))
    rel = chin - hinge
    chin = hinge + np.array([rel[0] * math.cos(ang) + rel[2] * math.sin(ang), 0.0, -rel[0] * math.sin(ang) + rel[2] * math.cos(ang)])
    for sy in (-1.0, 1.0):
        add(sdf.round_cone(hinge + [0.0, sy * 0.36 * Wd, 0.0], chin + [0.0, sy * 0.03 * Wd, 0.0], 0.17 * H, 0.1 * H), "hide", 70.0)
    # Horns.
    for horn in params.get("horns", []):
        r0, r1 = horn["r"]
        cs, _, _ = chain(horn["points"], [r0, r1], 4)
        for c in cs:
            add(c, "horn", 40.0)
    # Limbs: upper arm, forearm, hand, digits and claws.
    claws = []
    for limb in params.get("limbs", []):
        cs, dense, rr = chain(limb["points"], limb["r"], 3)
        for c in cs:
            add(c, "hide")
        pts = np.asarray(limb["points"], np.float64)
        upper = 0.5 * (pts[0] + pts[1])
        add(sdf.ellipsoid((limb["r"][0] * 0.9, limb["r"][0] * 0.75, limb["r"][0] * 0.8), upper + [0.0, 0.0, limb["r"][0] * 0.25]), "hide")
        fore = 0.5 * (pts[1] + pts[2])
        add(sdf.ellipsoid((limb["r"][1] * 1.0, limb["r"][1] * 0.8, limb["r"][1] * 0.8), fore + [0.0, 0.0, limb["r"][1] * 0.2]), "hide")
        hand = pts[-1]
        side = math.copysign(1.0, hand[1])
        n_d = int(limb.get("digits", 4))
        dl = float(limb.get("digit_cm", 280.0))
        cl = float(limb.get("claw_cm", 160.0))
        for j in range(n_d):
            spread = (j - (n_d - 1) / 2.0) * 0.42
            out = np.array([math.cos(spread), side * math.sin(spread) * 0.9, 0.0])
            k1 = hand + out * dl * 0.45 + [0.0, 0.0, 25.0]
            k2 = hand + out * dl * 0.85 + [0.0, 0.0, 5.0]
            add(sdf.round_cone(hand, k1, limb["r"][-1] * 0.55, limb["r"][-1] * 0.38), "hide", 50.0)
            add(sdf.round_cone(k1, k2, limb["r"][-1] * 0.38, limb["r"][-1] * 0.28), "hide", 50.0)
            tip = k2 + out * cl * 0.7 + [0.0, 0.0, -cl * 0.75]
            claws.append((k2, tip, limb["r"][-1] * 0.26))
    for a, b, r in claws:
        mid = 0.5 * (a + b) + [0.0, 0.0, r * 0.4]
        add(sdf.round_cone(a, mid, r, r * 0.55), "horn", 30.0)
        add(sdf.round_cone(mid, b, r * 0.55, 3.0), "horn", 30.0)
    # Dorsal plates along the crest of the neck.
    plates = params.get("plates") or {}
    if plates.get("count"):
        n = int(plates["count"])
        h0, h1 = plates["height_cm"]
        l0, l1 = plates["length_cm"]
        along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(spine_line, axis=0), axis=1))])
        for i in range(n):
            t = plates["from_t"] + (plates["to_t"] - plates["from_t"]) * i / max(n - 1, 1)
            s = t * along[-1]
            c = np.array([np.interp(s, along, spine_line[:, k]) for k in range(3)])
            r = float(np.interp(s, along, spine_r))
            hgt = h0 + (h1 - h0) * math.sin(math.pi * t) if i else h0
            ln = l0 + (l1 - l0) * math.sin(math.pi * t)
            add(sdf.ellipsoid((ln * 0.5, 24.0 + 0.03 * r, hgt * 0.5), c + [0.0, 0.0, r * 0.95 + hgt * 0.22]), "plate", 60.0)
    # Teeth along both jaws.
    teeth = []
    nt = int(head.get("teeth", 12))
    tl = float(head.get("tooth_cm", 70.0))
    for sy in (-1.0, 1.0):
        for i in range(nt):
            f = i / (nt - 1)
            x = hinge[0] + 0.25 * L + f * (snout_b[0] - hinge[0] - 0.22 * L)
            y = sy * (0.27 * Wd * (1.0 - 0.55 * f))
            z_gum = hc[2] - 0.17 * H - 0.06 * H * f
            size = tl * (0.75 + 0.5 * math.sin(math.pi * (0.2 + 0.8 * f)) ** 2)
            a = np.array([x, y, z_gum + 10.0])
            b = np.array([x + 0.12 * size, y * 1.02, z_gum - size])
            teeth.append(sdf.round_cone(a, b, size * 0.2, 2.5))
    for tth in teeth:
        add(tth, "tooth", 15.0)
    return parts, spine_line, spine_r, eyes, hc, (L, Wd, H)


def preview_creature(spec, params, assets, out_dir):
    """A turntable sheet, and the visitor's view: from the gilt ring 25 m in front of the nose at
    eye height, over a stand-in ledge at Z = 0 that ends at the lip."""
    from PIL import Image
    from .. import preview as pv
    from . import kingdom_palette as kp
    mesh = assets[0].mesh
    folder = out_dir / spec.kit
    out = []
    sheet = kp.contact_sheet(mesh, spec.name, 512, 2, views=[("Front (+X)", 0.0, 8.0), ("Right (+Y)", 90.0, 6.0),
                                                              ("3/4 front", 35.0, 22.0), ("Above", 60.0, 55.0)])
    path = folder / f"{spec.name}.png"
    pv.save_png(sheet, path)
    out.append(path)
    lip = float(params.get("lip_x_cm", -750.0))
    ledge = Mesh(np.array([[lip, -4000.0, 0.0], [6000.0, -4000.0, 0.0], [6000.0, 4000.0, 0.0], [lip, 4000.0, 0.0],
                           [lip, -4000.0, -1600.0], [lip, 4000.0, -1600.0]], np.float64),
                 np.array([[0, 1, 2], [0, 2, 3], [0, 3, 5], [0, 5, 4]]), slot="Stone_SootBasalt")
    ledge.compute_normals(30.0)
    scene = merge([mesh, ledge])
    head = np.asarray(params["head"]["center"], np.float64)
    nose = head[0] + 0.5 * float(params["head"]["length_cm"])
    cam = pv.Camera(np.array([nose + 2500.0, 600.0, 170.0]), head + [0.0, 0.0, 120.0], 55.0, near=20.0)
    img = pv.render(scene, cam, 1024, 640, 2, lighting=pv.Lighting.outdoor(80.0, 18.0), slot_colors=kp.slot_colors(scene.slot_names),
                    background=((0.12, 0.1, 0.09), (0.55, 0.47, 0.32)))
    path = folder / f"{spec.name}_visitor.png"
    pv.save_png(img, path)
    out.append(path)
    cont = params.get("continent")
    if cont:
        for src in list(out):
            dest = kp.kingdom_preview_dir(cont) / src.name
            dest.parent.mkdir(parents=True, exist_ok=True)
            Image.open(src).save(dest)
            out.append(dest)
    return out


@generator("sdf_creature", ARKHMUTH, "SDF sculpt of a large monster (spine, head and jaw, horns, limbs, scales and plates): "
           "Arkhmuth's head, neck and forelimbs by default", preview=preview_creature)
def build(spec, params):
    parts, spine_line, spine_r, eyes, hc, (L, Wd, H) = _creature(params, spec.seed)
    k_body = 90.0
    sc = params["scales"]
    cell, fine, depth, groove = float(sc["cell_cm"]), float(sc["fine_cell_cm"]), float(sc["depth_cm"]), float(sc["groove_cm"])
    collar_t = float(params.get("collar_t", 0.4))
    collar_w = float(params.get("collar_cm", 70.0))
    cut_z = float(params.get("cut_z_cm", -1500.0))
    lip_x = float(params.get("lip_x_cm", -750.0))
    eye_r = 0.07 * H
    noise = Noise(spec.seed + 11)
    hide = PartSet([p for p in parts if p.tag in ("hide", "plate")], k_body)
    hard = PartSet([p for p in parts if p.tag in ("horn", "tooth")], 25.0)

    def fields(p):
        """(the whole field before scales, the horns' and teeth's share of it)."""
        d = hide(p)
        dh = hard(p)
        both = sdf._smin(d, dh, 20.0)
        return both, dh

    def base(p, with_hard=False):
        d, dh = fields(p)
        for e in eyes:
            d = np.maximum(d, -(np.linalg.norm(p - e, axis=1) - eye_r * 1.1))
        # Nostrils.
        tip = hc + np.array([0.5 * L, 0.0, -0.02 * H])
        for sy in (-1.0, 1.0):
            n_c = tip + [0.0, sy * 0.1 * Wd, 0.05 * H]
            d = np.maximum(d, -((np.linalg.norm((p - n_c) / [1.6, 1.0, 0.7], axis=1)) - 0.05 * H))
        d = np.maximum(d, cut_z - p[:, 2])
        return (d, dh) if with_hard else d

    groove_w = max(groove, 1.6 * float(params.get("voxel_cm", 10.0)))

    def detail(p):
        d, dh_all = base(p, with_hard=True)
        near = np.abs(d) < depth * 4.0 + groove_w
        if not near.any():
            return d
        q = p[near]
        dd = d[near]
        # Horns, claws and teeth are smooth keratin and bone: no scales on them.
        soft = smoothstep(4.0, 18.0, dh_all[near] - dd)
        t, dist = _spine_param(q, spine_line)
        on_neck = smoothstep(1.45, 1.15, dist / np.maximum(np.interp(t, np.linspace(0, 1, len(spine_r)), spine_r), 1.0))
        r_sp = np.interp(t, np.linspace(0, 1, len(spine_r)), spine_r)
        on_head = smoothstep(L * 0.9, L * 0.45, np.linalg.norm(q - hc, axis=1))
        f1, f2, ids = _worley(q, cell, spec.seed)
        g1, g2, _ = _worley(q, fine, spec.seed + 1)
        edge = np.where(on_head > 0.5, g2 - g1, f2 - f1)
        f_near = np.where(on_head > 0.5, g1 / fine, f1 / cell)
        head_depth = np.where(on_head > 0.5, 0.7, 1.0) * depth
        scale = head_depth * (1.0 - smoothstep(0.0, groove_w, edge)) + 0.35 * head_depth * f_near
        # Ventral plates: transverse bands on the underside of the neck.
        below = smoothstep(-0.25, -0.65, (q[:, 2] - np.interp(t, np.linspace(0, 1, len(spine_line)), spine_line[:, 2])) / np.maximum(r_sp, 1.0))
        below = below * on_neck * (1.0 - on_head)
        arc = t * np.sum(np.linalg.norm(np.diff(spine_line, axis=0), axis=1))
        band = np.abs(np.sin(np.pi * arc / float(sc["ventral_cm"])))
        scale = scale * (1.0 - below) + below * depth * 1.2 * (1.0 - smoothstep(0.0, 0.18, band))
        # The Collar-Scar: a knotted, raised ring round the spine.
        ring = np.exp(-((t - collar_t) * np.sum(np.linalg.norm(np.diff(spine_line, axis=0), axis=1)) / collar_w) ** 2) * on_neck
        knots = 0.5 + 0.5 * noise.ridged3(q, 1.0 / 60.0, 3)
        scale = scale * (1.0 - ring) - ring * (18.0 + 22.0 * knots)
        dd = dd + soft * (scale + 1.2 * noise.fbm3(q, 1.0 / 20.0, 2))
        out = d.copy()
        out[near] = dd
        return out
    lo = np.min([p.lo for p in parts], axis=0)
    hi = np.max([p.hi for p in parts], axis=0)
    lo[2] = max(lo[2], cut_z - 20.0)
    shape = sdf.SDF(detail, (lo, hi))
    voxel = float(params.get("voxel_cm", 10.0))
    voxel = max(voxel, float(np.max(hi - lo)) / 410.0)
    mesh = mesher.mesh_sdf(shape, voxel, (lo, hi), slot=params["slots"]["hide"], max_cells=420)
    pts, n = mesh.positions, mesh.normals
    # Slots: horns and claws, teeth, the scar, by which part the surface belongs to.
    s = params["slots"]
    names = [s["hide"], s["horn"], s["tooth"], s["scar"]]
    c = pts[mesh.faces].mean(axis=1)
    d_hide = hide(c)
    d_horn = PartSet([p for p in parts if p.tag == "horn"], 10.0)(c)
    d_tooth = PartSet([p for p in parts if p.tag == "tooth"], 5.0)(c)
    t, dist_c = _spine_param(c, spine_line)
    total = np.sum(np.linalg.norm(np.diff(spine_line, axis=0), axis=1))
    r_c = np.interp(t, np.linspace(0, 1, len(spine_r)), spine_r)
    slot = np.zeros(len(c), np.int32)
    slot[(d_horn < d_hide - 4.0) & (d_horn < 30.0)] = 1
    slot[(d_tooth < d_hide - 2.0) & (d_tooth < 20.0)] = 2
    slot[(np.abs(t - collar_t) * total < collar_w * 0.9) & (dist_c < 1.3 * r_c)] = 3
    mesh.slot_names = names
    mesh.face_slots = slot
    # Colours from the base form (cheap, no voxel-scale noise) plus the scale pattern.
    base_shape = sdf.SDF(base, (lo, hi))
    ao = sdf.ambient_occlusion(base_shape, pts, n, 260.0, steps=4, strength=1.0)
    crev = mesh.ambient_occlusion(voxel * 3.0, steps=3, strength=1.0)
    f1, f2, ids = _worley(pts, cell, spec.seed)
    convex = smoothstep(0.0, 0.15, mesh.convexity(smoothing=1) * voxel)
    soot = np.clip(1.0 - smoothstep(0.0, groove * 1.6, f2 - f1) + 0.6 * (1.0 - crev), 0.0, 1.0)
    mesh.colors = np.clip(np.stack([ao * (0.55 + 0.45 * crev), convex, ids, soot], 1), 0.0, 1.0)
    parts_out = [mesh]
    # Eyes: almost white with gold rims (sun-blind).
    for e in eyes:
        eye = pm.lathe(np.stack([eye_r * np.sin(np.linspace(0, np.pi, 12)), -eye_r * np.cos(np.linspace(0, np.pi, 12))], 1), 24,
                       slot=s["eye"], crease_deg=80.0)
        eye.translate(e)
        eye.colors[:, 0] = 0.8
        rim = pm.lathe([[eye_r * 0.92, -eye_r * 0.25], [eye_r * 1.12, -eye_r * 0.1], [eye_r * 1.12, eye_r * 0.12], [eye_r * 0.9, eye_r * 0.3]], 24,
                       slot=s["rim"], crease_deg=60.0)
        out_dir = (e - hc) * [0.3, 1.0, 0.4]
        out_dir /= np.linalg.norm(out_dir)
        from .airship_parts import z_to, matrix
        rim.transform(matrix(e + out_dir * eye_r * 0.55, z_to(out_dir)))
        parts_out += [eye, rim]
    out = merge(parts_out)
    lo2, hi2 = out.bounds()
    sockets = [{"name": "Head", "position_cm": [round(float(v), 1) for v in hc], "rotation_deg": [0, 0, 0], "tag": "attach"},
               {"name": "Lip", "position_cm": [lip_x, 0.0, 0.0], "rotation_deg": [0, 0, 0], "tag": "snap"}]
    for k, e in enumerate(eyes):
        sockets.append({"name": f"Eye_{k}", "position_cm": [round(float(v), 1) for v in e], "rotation_deg": [0, 0, 0], "tag": "attach"})
    collar = np.array([np.interp(collar_t * total, np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(spine_line, axis=0), axis=1))]),
                                 spine_line[:, k]) for k in range(3)])
    sockets.append({"name": "CollarScar", "position_cm": [round(float(v), 1) for v in collar], "rotation_deg": [0, 0, 0], "tag": "light"})
    extras = {"voxel_cm": round(voxel, 2), "size_cm": [round(float(v), 1) for v in hi2 - lo2],
              "note": "head, neck and forelimbs over the lip; the ledge surface is Z = 0"}
    return [Asset(spec.name, out, nanite=bool(params.get("nanite", True)), collision=params.get("collision", "complex"),
                  pivot="base", sockets=sockets, extras=extras, preview=False)]
