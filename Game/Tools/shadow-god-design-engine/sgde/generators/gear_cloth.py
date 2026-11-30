"""Cloth panels for the gear kit (characters review section 7: T-05..T-09 panels, B-01..B-04, N-02,
N-03, N-06, N-07): split skirt panels and coat tails on the thigh bones instead of cones, capes,
tabards, capelets, mantles, stoles, the eclipse halo and the fur mantle.

Skirt panels are quarters of a flared skirt round the body's axis, modelled for the right side
on the thigh frame (origin at the hip joint, idle pose, body axes): "front" runs from the centre
front round to the side, "back" from the side to the centre back. Each rides its thigh, so the
skirt splits front and back as the legs move; the left side is the mirror.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import merge, smoothstep
from ..noise import Noise
from . import gear_body
from .gear import grid_surface, part, piece, place, rivet, tube
from .gear_armor import edge_roll, torso_points


def _hip_axis(body="Manny"):
    """The body's axis (x, y) in the right thigh frame: the hip joint sits off it."""
    hip = gear_body.landmark_body("thigh_r", body)
    hips = gear_body.landmark_body("hips", body)
    return np.array([hips[0] - hip[0], hips[1] - hip[1]]), hip[2]


PANEL = {"side": "front", "open": 0.0, "top": 9.0, "hem": -80.0, "r_top": 19.0, "r_hem": 31.0, "folds": 5, "fold_depth": 1.6,
         "trim": 4.0, "overlap": 0.12, "tatter": 0.0, "point": 0.0, "lift_front": 0.0}


@piece("skirt_panel", PANEL, {"cloth": "Cloth_Violet", "trim": "Cloth_Linen", "lining": "Cloth_CultRobe"},
       "T-07/T-09 split robe or surcoat panel: a quarter of a flared skirt on the right thigh (front or back)")
def skirt_panel(p, roles, rng):
    axis, hip_z = _hip_axis()
    if p["side"] == "front":
        a0, a1 = -p["overlap"] + p["open"], math.pi / 2 + p["overlap"]
    else:
        a0, a1 = math.pi / 2 - p["overlap"], math.pi + p["overlap"]
    na, nz = 26, 22
    a = np.linspace(a0, a1, na)
    z = np.linspace(p["hem"], p["top"], nz)
    zz, aa = np.meshgrid(z, a, indexing="ij")
    u = (p["top"] - zz) / (p["top"] - p["hem"])                      # 0 at the top, 1 at the hem
    # The top follows the hips (measured), then flares to the hem.
    r_body, cx = gear_body.torso_radius(aa, np.clip(zz + hip_z, 82, 110))
    r_top = np.maximum(r_body + 2.5, p["r_top"] * 0.85)
    r = r_top + (p["r_hem"] - r_top) * smoothstep(0.0, 1.0, u) ** 0.9
    n = Noise(int(rng.integers(1 << 30)))
    folds = p["fold_depth"] * np.sin(aa * p["folds"] * 2.0 + 0.7 * n.noise3(aa * 2.0, zz * 0.02, 0.0)) * smoothstep(0.1, 0.8, u)
    r = r + folds
    lift = p["lift_front"] * np.cos(aa).clip(0, 1) * u
    x = cx - gear_body.landmark_body("thigh_r")[0] + r * np.cos(aa)
    y = r * np.sin(aa) + axis[1]
    zz2 = zz + lift
    if p["tatter"] > 0:
        cut = p["tatter"] * np.clip(n.noise3(aa * 6.0, 0.0, 3.0) * 1.6 + 0.4 * np.sin(aa * 23.0), 0, None)
        zz2 = np.maximum(zz2, p["hem"] + cut)
    pts = np.stack([x, y, zz2], 2)
    panel = grid_surface(pts, slot=roles["cloth"], thickness=0.45, crease_deg=75.0)
    fn = panel.face_normals()[0]
    out = panel.positions[panel.faces].mean(1)[:, :2] - axis
    if np.mean(np.einsum("ij,ij->i", fn[:, :2], out)) < 0:
        panel.faces = panel.faces[:, ::-1].copy()
        panel.compute_normals(75.0)
    parts = [part(panel, rng)]
    if p["trim"] > 0 and p["tatter"] <= 0:
        rows = int(max(2, round(p["trim"] / ((p["top"] - p["hem"]) / (nz - 1))))) + 1
        band = pts[:rows].copy()
        nrm = np.stack([np.cos(aa[:rows]), np.sin(aa[:rows]), np.zeros_like(aa[:rows])], 2)
        band = band + nrm * 0.35
        parts.append(part(grid_surface(band, slot=roles["trim"], thickness=0.2), rng))
    parts.append(part(edge_roll(pts[0], 0.45, roles["trim"] if p["tatter"] <= 0 else roles["cloth"]), rng))
    return merge(parts)


TAILS = {"top": 9.0, "hem": -48.0, "r_top": 18.0, "r_hem": 23.0, "width_angle": 0.95, "lining_show": True, "buttons": True,
         "vent": 0.06}


@piece("coat_tail", TAILS, {"cloth": "Cloth_Navy", "lining": "Cloth_Crimson", "button": "Metal_Gilt"},
       "B-04 coat tail: one of the two back tails of a coat (right), lined, with a button at the vent")
def coat_tail(p, roles, rng):
    axis, hip_z = _hip_axis()
    a1 = math.pi - p["vent"]
    a0 = a1 - p["width_angle"]
    na, nz = 18, 20
    a = np.linspace(a0, a1, na)
    z = np.linspace(p["hem"], p["top"], nz)
    zz, aa = np.meshgrid(z, a, indexing="ij")
    u = (p["top"] - zz) / (p["top"] - p["hem"])
    r_body, cx = gear_body.torso_radius(aa, np.clip(zz + hip_z, 82, 110))
    r = np.maximum(r_body + 3.0, p["r_top"] * 0.85) + (p["r_hem"] - p["r_top"]) * u ** 1.2
    r = r + 0.8 * np.sin(aa * 9.0) * u
    # The outer corner of each tail is cut away on a curve (a swallow-tail coat's line).
    cut = (aa - a0) / (a1 - a0)
    zz2 = np.where(zz < p["hem"] + 10.0 * (1 - cut) ** 2, p["hem"] + 10.0 * (1 - cut) ** 2, zz)
    x = cx - gear_body.landmark_body("thigh_r")[0] + r * np.cos(aa)
    y = r * np.sin(aa) + axis[1]
    pts = np.stack([x, y, zz2], 2)
    outer = grid_surface(pts, slot=roles["cloth"], thickness=0.0)
    fn = outer.face_normals()[0]
    out = outer.positions[outer.faces].mean(1)[:, :2] - axis
    if np.mean(np.einsum("ij,ij->i", fn[:, :2], out)) < 0:
        outer.faces = outer.faces[:, ::-1].copy()
        outer.compute_normals(75.0)
    nrm_in = np.stack([np.cos(aa), np.sin(aa), np.zeros_like(aa)], 2)
    inner = grid_surface(pts - nrm_in * 0.5, slot=roles["lining"] if p["lining_show"] else roles["cloth"], thickness=0.0)
    fi = inner.face_normals()[0]
    if np.mean(np.einsum("ij,ij->i", fi[:, :2], inner.positions[inner.faces].mean(1)[:, :2] - axis)) > 0:
        inner.faces = inner.faces[:, ::-1].copy()
        inner.compute_normals(75.0)
    parts = [part(outer, rng), part(inner, rng)]
    parts.append(part(edge_roll(pts[0], 0.4, roles["cloth"]), rng))
    parts.append(part(edge_roll(pts[:, -1], 0.4, roles["cloth"]), rng))
    if p["buttons"]:
        q = pts[-3, -2] + np.array([math.cos(a1), math.sin(a1), 0]) * 0.5
        b = pm.lathe([[0, 0], [1.0, 0], [0.9, 0.4], [0, 0.6]], 10, slot=roles["button"])
        parts.append(part(place(b, q, (math.cos(a1), math.sin(a1), 0), (0, 0, 1)), rng))
    return merge(parts)


CAPE = {"length": 120.0, "w_top": 30.0, "w_hem": 56.0, "depth_top": 6.0, "folds": 7, "fold_depth": 2.4, "flare_back": 14.0,
        "tatter": 0.0, "collar": True, "clasps": True, "half": False, "half_side": -1.0}


@piece("cape", CAPE, {"outer": "Cloth_Crimson", "lining": "Cloth_FadedCrimson", "clasp": "Metal_Gilt"},
       "B-01 cape / B-02 tattered burial cloak / B-03 half-cape: hung from the shoulders, folds deepening to a weighted hem")
def cape(p, roles, rng):
    """Back frame (origin on the upper back, body axes; the cape hangs behind, -X)."""
    L = p["length"]
    na, nz = 40, 34
    s = np.linspace(-1.0, 1.0, na)                    # across (right is +Y)
    v = np.linspace(0.0, 1.0, nz)                     # top to hem
    vv, ss = np.meshgrid(v, s, indexing="ij")
    if p["half"]:
        ss = (ss + 1.0) / 2.0 * p["half_side"] * 1.0 - p["half_side"] * 0.25
    half_w = p["w_top"] + (p["w_hem"] - p["w_top"]) * vv ** 0.8
    y = ss * half_w
    n = Noise(int(rng.integers(1 << 30)))
    # Over the shoulders the top curls forward; down the back it bows out and folds.
    shoulder = smoothstep(0.55, 1.0, np.abs(ss)) * (1 - smoothstep(0.0, 0.1, vv))
    x = -1.5 - p["depth_top"] * (1 - np.abs(ss) ** 2) * (1 - vv) * 0.4 - p["flare_back"] * vv ** 1.4 + shoulder * 6.0
    folds = p["fold_depth"] * np.sin(ss * p["folds"] * math.pi + 0.8 * n.noise3(ss * 2.0, vv * 2.0, 0.5)) * smoothstep(0.05, 0.6, vv)
    x = x + folds - 2.0 * np.abs(ss) ** 3 * vv
    z = 9.0 - L * vv - 2.0 * shoulder
    hem = np.zeros_like(ss[0])
    if p["tatter"] > 0:
        t = np.clip(n.noise3(s * 5.0, 0.0, 7.0) * 1.8 + 0.5 * np.sin(s * 31.0 + 1.3) + 0.3, 0.0, None) * p["tatter"]
        z = np.maximum(z, 9.0 - L + t[:, None].T if False else 9.0 - L + t)
    pts = np.stack([x, y, z], 2)
    outer = grid_surface(pts, slot=roles["outer"], thickness=0.0)
    fn = outer.face_normals()[0]
    if np.mean(fn[:, 0]) > 0:
        outer.faces = outer.faces[:, ::-1].copy()
        outer.compute_normals(75.0)
    nrm = -np.cross(np.gradient(pts, axis=1), np.gradient(pts, axis=0))
    nrm /= np.maximum(np.linalg.norm(nrm, axis=2, keepdims=True), 1e-9)
    if np.mean(nrm[..., 0]) > 0:
        nrm = -nrm
    inner = grid_surface(pts + (-nrm) * 0.5, slot=roles["lining"], thickness=0.0)
    if np.mean(inner.face_normals()[0][:, 0]) < 0:
        inner.faces = inner.faces[:, ::-1].copy()
        inner.compute_normals(75.0)
    parts = [part(outer, rng), part(inner, rng)]
    parts.append(part(edge_roll(pts[-1], 0.5 if p["tatter"] <= 0 else 0.3, roles["outer"]), rng))
    for col in (0, -1):
        parts.append(part(edge_roll(pts[:, col], 0.35, roles["outer"]), rng))
    if p["collar"]:
        collar = tube(pts[0] + np.array([1.0, 0.0, 0.6]), 1.6, roles["outer"], sides=8, samples=2)
        parts.append(part(collar, rng))
    if p["clasps"]:
        for c in ((0, 1) if not p["half"] else (0,)):
            q = pts[0, 0 if c == 0 else -1] + np.array([2.5, 0, -1.0])
            b = pm.lathe([[0, 0], [2.2, 0], [2.0, 0.7], [0.8, 1.2], [0, 1.3]], 14, slot=roles["clasp"])
            parts.append(part(place(b, q, (1.0, 0.0, 0.0), (0, 0, 1)), rng))
    return merge(parts)


TABARD = {"z_top": 22.0, "z_waist": -20.0, "width": 40.0, "grow": 3.4, "sigil": True}


@piece("tabard_top", TABARD, {"cloth": "Cloth_Crimson", "trim": "Metal_Gilt"},
       "T-06 tabard, upper part: front and back panels over the chest to the belt, with the crescent-and-star")
def tabard_top(p, roles, rng):
    """Chest frame: two panels lying on the torso (front and back), joined over the shoulders."""
    parts = []
    half = p["width"] / 2.0
    for side in (0.0, math.pi):
        nz, nt = 18, 15
        z = np.linspace(p["z_waist"], p["z_top"], nz)
        t = np.linspace(-1.0, 1.0, nt)
        zz, tt = np.meshgrid(z, t, indexing="ij")
        # Angle spanned by half the panel width at this height.
        r, _ = gear_body.torso_radius(np.full_like(tt, side), zz + gear_body.landmark_body("chest")[2])
        th = side + tt * (half / np.maximum(r, 8.0)) * (1.0 - 0.35 * smoothstep(p["z_top"] - 12.0, p["z_top"], zz))
        pts = torso_points("chest", th, zz, p["grow"])
        panel = grid_surface(pts, slot=roles["cloth"], thickness=0.35)
        fn = panel.face_normals()[0]
        c = panel.positions[panel.faces].mean(1)
        if np.mean(fn[:, 0] * (1 if side == 0 else -1)) < 0:
            panel.faces = panel.faces[:, ::-1].copy()
            panel.compute_normals(70.0)
        parts.append(part(panel, rng))
        parts.append(part(edge_roll(pts[0], 0.35, roles["cloth"]), rng))
        for col in (0, -1):
            parts.append(part(edge_roll(pts[:, col], 0.3, roles["trim"]), rng))
    if p["sigil"]:
        from .gear_weapons import _sigil
        sg = _sigil(7.0, roles["trim"], depth=0.25)
        q = torso_points("chest", 0.0, 4.0, p["grow"] + 0.3)
        parts.append(part(place(sg, q, (1, 0, 0.1), (0, 0, 1)), rng))
    return merge(parts)


TABARD_LOW = {"top": 3.0, "hem": -55.0, "width": 38.0, "front": True, "point": 6.0, "flare": 6.0, "tatter": 0.0}


@piece("tabard_low", TABARD_LOW, {"cloth": "Cloth_Crimson", "trim": "Metal_Gilt"},
       "T-06 tabard, lower part: a front (or back) panel hanging from the belt with a shallow point")
def tabard_low(p, roles, rng):
    """Hips frame (pelvis, body axes): the panel stands off the legs and flares forward."""
    W = p["width"]
    nz, ny = 20, 13
    z = np.linspace(p["hem"], p["top"], nz)
    y = np.linspace(-W / 2, W / 2, ny)
    zz, yy = np.meshgrid(z, y, indexing="ij")
    u = (p["top"] - zz) / (p["top"] - p["hem"])
    sgn = 1.0 if p["front"] else -1.0
    r, cx = gear_body.torso_radius(np.full_like(yy, 0.0 if p["front"] else math.pi), np.full_like(zz, 98.0))
    x0 = sgn * (r + 3.0) + cx - gear_body.landmark_body("hips")[0]
    curve = -sgn * 0.004 * yy ** 2
    x = x0 + curve + sgn * p["flare"] * u ** 1.5
    zz2 = zz - p["point"] * (1.0 - np.abs(yy) / (W / 2)) * smoothstep(0.85, 1.0, u)
    n = Noise(int(rng.integers(1 << 30)))
    if p["tatter"] > 0:
        cut = np.clip(n.noise3(yy * 0.25, 0.0, 1.0) * 1.5 + 0.4 * np.sin(yy * 1.7), 0, None) * p["tatter"]
        zz2 = np.maximum(zz2, p["hem"] + cut)
    x = x + sgn * 0.6 * np.sin(yy * 0.35) * u
    pts = np.stack([x, yy, zz2], 2)
    panel = grid_surface(pts, slot=roles["cloth"], thickness=0.4)
    if np.mean(panel.face_normals()[0][:, 0]) * sgn < 0:
        panel.faces = panel.faces[:, ::-1].copy()
        panel.compute_normals(70.0)
    parts = [part(panel, rng)]
    if p["tatter"] <= 0:
        parts.append(part(edge_roll(pts[0], 0.4, roles["trim"]), rng))
    for col in (0, -1):
        parts.append(part(edge_roll(pts[:, col], 0.3, roles["trim"] if p["tatter"] <= 0 else roles["cloth"]), rng))
    return merge(parts)


CAPELET = {"z_top": 6.0, "drop": 24.0, "r_hem": 31.0, "grow": 3.0, "points": 0, "collar": 0.0, "clasp": True,
           "trim": True, "hem_front": 4.0}


@piece("capelet", CAPELET, {"cloth": "Cloth_Linen", "trim": "Metal_Gilt", "lining": "Cloth_ChapelBlue", "clasp": "Metal_Gilt"},
       "N-03 capelet (a bell over the shoulders) or, with points and a high collar, the N-02 mantle")
def capelet(p, roles, rng):
    """Collar frame (origin at the base of the neck)."""
    nz, nt = 14, 72
    th = np.linspace(-math.pi, math.pi, nt + 1)
    v = np.linspace(0.0, 1.0, nz)
    vv, tt = np.meshgrid(v, th, indexing="ij")
    neck_r = 9.0
    lateral = np.abs(np.sin(tt))
    r = neck_r + (p["r_hem"] - neck_r) * smoothstep(0.0, 0.45, vv) ** 0.8 * (0.82 + 0.18 * lateral)
    r = r + 0.8 * np.sin(tt * 10.0) * vv ** 2
    drop = p["drop"] * (1.0 + 0.0 * lateral) - p["hem_front"] * np.cos(tt).clip(0, 1) ** 2
    z = p["z_top"] - drop * vv - 6.0 * smoothstep(0.0, 0.4, vv) * (1 - lateral) * 0
    # The shoulders' slope: lower at the sides.
    z = z - 5.0 * lateral * smoothstep(0.0, 0.5, vv)
    if p["points"]:
        k = p["points"]
        pt = np.abs(np.sin(tt * k / 2.0)) ** 3
        z = z - 9.0 * pt * smoothstep(0.7, 1.0, vv)
    x = r * np.cos(tt) * 0.86 - 1.5
    y = r * np.sin(tt) * 1.12
    pts = np.stack([x, y, z], 2)[::-1]
    shell = grid_surface(pts, slot=roles["cloth"], thickness=0.0)
    if np.mean(np.einsum("ij,ij->i", shell.face_normals()[0][:, :2], shell.positions[shell.faces].mean(1)[:, :2])) < 0:
        shell.faces = shell.faces[:, ::-1].copy()
        shell.compute_normals(75.0)
    lining = shell.copy().flip()
    lining.positions = lining.positions - lining.normals * -0.45
    lining.set_slot(roles["lining"])
    parts = [part(shell, rng), part(lining, rng, ao=0.4)]
    if p["trim"]:
        parts.append(part(edge_roll(pts[0], 0.5, roles["trim"], closed=True), rng))
    if p["collar"] > 0:
        cz = np.linspace(p["z_top"] - 1.0, p["z_top"] + p["collar"], 5)
        cc, ct = np.meshgrid(cz, th, indexing="ij")
        cr = neck_r + 0.8 + 1.5 * (cc - p["z_top"]) / p["collar"]
        open_front = np.cos(ct) > 0.8
        cpts = np.stack([cr * np.cos(ct) * 0.9 - 1.5, cr * np.sin(ct) * 1.05, cc - 3.0 * open_front * (cc - p["z_top"]) / p["collar"]], 2)
        parts.append(part(grid_surface(cpts, slot=roles["cloth"], thickness=0.6), rng))
    if p["clasp"]:
        from .gear_weapons import _sigil
        b = pm.lathe([[0, 0], [2.4, 0], [2.2, 0.6], [0.9, 1.1], [0, 1.2]], 16, slot=roles["clasp"])
        parts.append(part(place(b, (neck_r * 0.86 - 1.0, 0.0, p["z_top"] - 4.0), (1, 0, 0), (0, 0, 1)), rng))
    return merge(parts)


STOLE = {"length": 75.0, "width": 9.0, "offset": 6.0, "grow": 3.6}


@piece("stole", STOLE, {"cloth": "Cloth_ChapelBlue", "trim": "Metal_Gilt"},
       "T-08 stole: two embroidered strips hanging from the neck down the front")
def stole(p, roles, rng):
    """Collar frame."""
    parts = []
    for side in (-1, 1):
        y0 = side * p["offset"]
        zs = np.linspace(2.0, -p["length"], 26)
        xs = []
        for z in zs:
            r, cx = gear_body.torso_radius(0.0 + side * 0.25, z + gear_body.landmark_body("collar")[2])
            xs.append(max(cx + r - gear_body.landmark_body("collar")[0] + p["grow"], 8.0))
        xs = np.maximum.accumulate(np.asarray(xs) * 0 + np.asarray(xs)) if False else np.asarray(xs)
        # Hanging straight below the chest: never tuck back in under the belly.
        for i in range(1, len(xs)):
            xs[i] = max(xs[i], xs[i - 1] - 0.25)
        y = y0 + side * 0.03 * (-zs).clip(0)
        center = np.stack([xs, y + 0.0 * zs, zs], 1)
        rows = np.stack([center - [0, p["width"] / 2, 0], center + [0, p["width"] / 2, 0]], 1)
        strip = grid_surface(np.transpose(rows, (0, 1, 2)), slot=roles["cloth"], thickness=0.3)
        if np.mean(strip.face_normals()[0][:, 0]) < 0:
            strip.faces = strip.faces[:, ::-1].copy()
            strip.compute_normals(70.0)
        parts.append(part(strip, rng))
        for e in (0, 1):
            parts.append(part(edge_roll(rows[:, e] + [0.3, 0, 0], 0.25, roles["trim"]), rng))
        fringe = rows[-1]
        parts.append(part(edge_roll(fringe + [0.3, 0, 0], 0.5, roles["trim"]), rng))
    return merge(parts)


HALO = {"radius": 19.0, "section": 1.5, "notches": 8, "offset": [-12.0, 0.0, 26.0]}


@piece("halo", HALO, {"iron": "Metal_IronCast", "rim": "Glow_CultFire"},
       "N-07 eclipse halo: a thin black notched ring (38 cm) behind the head, rimmed in cult fire")
def halo(p, roles, rng):
    """Collar frame: the ring stands upright behind the head."""
    R = p["radius"]
    t = np.linspace(0, 2 * math.pi, 97)
    notch = 1.0 - 0.35 * (np.abs(np.sin(t * p["notches"] / 2.0)) > 0.985)
    ring = np.stack([np.zeros_like(t), R * np.cos(t), R * np.sin(t)], 1)
    parts = [part(tube(ring, p["section"], roles["iron"], sides=8, samples=1, closed=True, smooth=False, radius_scale=notch), rng)]
    inner = np.stack([np.full_like(t, 0.4), (R - p["section"] * 0.9) * np.cos(t), (R - p["section"] * 0.9) * np.sin(t)], 1)
    parts.append(part(tube(inner, 0.25, roles["rim"], sides=5, samples=1, closed=True, smooth=False), rng))
    for k in range(2):
        a = math.radians(-60 - 60 * k)
        parts.append(part(tube([[0, R * math.cos(a), R * math.sin(a)], [6.0, R * 0.4 * math.cos(a), -R * 0.95]], 0.6, roles["iron"], sides=6, samples=1, smooth=False), rng))
    m = merge(parts)
    return m.translate(p["offset"])


FURMANTLE = {"w": 64.0, "d": 36.0, "hump": 22.0, "voxel": 1.2}


@piece("fur_mantle", FURMANTLE, {"fur": "Fur_Coarse", "under": "Fur_Underfur", "bone": "Bone_Aged", "cord": "Leather_Oiled"},
       "N-06 fur mantle: a shaggy hump over the shoulders and up behind the head, with a bone-and-tooth necklace")
def fur_mantle(p, roles, rng):
    from .. import sdf
    from ..mesher import mesh_sdf
    W, D, H = p["w"], p["d"], p["hump"]
    base = sdf.ellipsoid((D / 2, W / 2, 10.0), (-3.0, 0.0, -2.0))
    hump = sdf.ellipsoid((D * 0.35, W * 0.3, H * 0.6), (-6.0, 0.0, 8.0))
    shape = sdf.union(base, hump, k=6.0)
    neck = sdf.capsule((1.5, 0.0, -10.0), (-1.5, 0.0, 30.0), 8.5)
    shape = sdf.subtract(shape, neck, k=2.0)
    shape = sdf.intersect(shape, sdf.plane((0, 0, -1), 8.0))
    shaggy = sdf.ridged_displacement(int(rng.integers(1 << 30)), 2.2, 5.0, 3)
    shape = shape.displace(shaggy, 2.5)
    m = mesh_sdf(shape, p["voxel"], slot=roles["fur"], project_steps=1)
    c = m.positions[m.faces].mean(1)
    under = c[:, 2] < -7.0
    m.slot_names.append(roles["under"])
    m.face_slots[under] = 1
    parts = [part(m, rng)]
    cord = [[9.0 * math.cos(a) * 1.0 + 1.0, 10.5 * math.sin(a), -9.0 - 4.0 * math.cos(a)] for a in np.linspace(-1.4, 1.4, 15)]
    parts.append(part(tube(cord, 0.3, roles["cord"], sides=4, samples=2), rng))
    for k, a in enumerate(np.linspace(-1.1, 1.1, 9)):
        tooth = pm.lathe([[0, 0], [0.7, 0], [0.4, 2.0], [0.0, 4.0 + 1.5 * (k % 2)]], 6, slot=roles["bone"], crease_deg=30)
        tooth.rotate("y", 180.0)
        parts.append(part(tooth.translate((9.0 * math.cos(a) + 1.6, 10.5 * math.sin(a), -9.0 - 4.0 * math.cos(a))), rng))
    return merge(parts)


ORB = {"radius": 6.0, "offset": [1.0, 0.0, 0.0], "rings": 2}


@piece("glow_orb", ORB, {"glow": "Glow_Aether", "metal": "Metal_Brass"},
       "An emissive core (the Aether Wraith's light where a face would be), with broken rings")
def glow_orb(p, roles, rng):
    R = p["radius"]
    orb = pm.lathe([[0, -R], [R * 0.7, -R * 0.7], [R, 0.0], [R * 0.7, R * 0.7], [0, R]], 16, slot=roles["glow"])
    orb.positions *= np.array([0.8, 1.0, 1.15])
    parts = [part(orb, rng, ao=1.0)]
    for k in range(p["rings"]):
        t = np.linspace(0.3, 2 * math.pi - 0.6, 30)
        rr = R * (1.5 + 0.35 * k)
        ring = np.stack([rr * np.cos(t), rr * np.sin(t), np.zeros_like(t)], 1)
        m = tube(ring, 0.25, roles["metal"], sides=5, samples=1, smooth=False)
        m.rotate("x", 60.0 * (k + 1))
        parts.append(part(m, rng))
    return merge(parts).translate(p["offset"])
