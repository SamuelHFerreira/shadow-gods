"""Belts, straps and carried kit for the gear kit (characters review section 7, W- and B-05/06).

Belts follow the measured hip section (gear_armor.torso_points) on the waist frame; diagonal
straps (bandolier, baldric, harness) follow the torso on the chest frame. Packs and coils sit on
the back frame.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import merge, smoothstep
from ..noise import Noise
from .gear import grid_surface, part, piece, place, rivet, tube
from .gear_armor import edge_roll, torso_points


def strap_along(frame, theta, z_local, grow, width, thickness, slot, closed=False):
    """A flat strap lying on the torso along (theta, z) samples: width across the path, normal
    outward from the body."""
    pts = torso_points(frame, theta, z_local, grow)
    if closed:
        pts = np.vstack([pts, pts[:1]])
    d = np.gradient(pts, axis=0)
    d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
    th = np.asarray(theta, np.float64) * np.ones(len(pts) - (1 if closed else 0))
    if closed:
        th = np.append(th, th[:1])
    out = np.stack([np.cos(th), np.sin(th), np.zeros_like(th)], 1)
    side = np.cross(out, d)
    side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-9)
    rows = np.stack([pts - side * width / 2.0, pts + side * width / 2.0], 0)
    return grid_surface(rows, slot=slot, thickness=thickness, crease_deg=60.0), pts


def buckle(w, h, slot, bar=0.5):
    frame = pm.extrude(pm.rounded_rect(w, h, 0.8, 3).points, 0.5, bevel=0.15, slot=slot)
    hole = pm.extrude(pm.rounded_rect(w - 2 * bar * 2, h - 2 * bar * 2, 0.4, 2).points, 0.7, bevel=0.0, slot=slot)
    # A frame: keep the faces outside the hole's footprint.
    c = frame.positions[frame.faces].mean(1)
    inner = (np.abs(c[:, 0]) < (w / 2 - bar * 1.6)) & (np.abs(c[:, 1]) < (h / 2 - bar * 1.6)) & (c[:, 2] > 0.45)
    prong = pm.bevel_box((0.35, h * 0.7, 0.35), 0.1, 1, slot=slot, center=(0, 0, 0.55))
    return merge([frame.subset(~inner), prong])


def pouch(w, h, d, slot, flap_slot, button_slot, rng):
    body = pm.bevel_box((d, w, h), 1.6, 3, slot=slot, flat_cells=(2, 3, 3))
    p = body.positions
    p[:, 0] += 0.6 * np.cos(p[:, 1] / w * math.pi) * (p[:, 0] > 0)          # a bellied front
    body.compute_normals(50.0)
    flap = pm.bevel_box((d + 0.6, w + 0.4, h * 0.45), 0.8, 2, slot=flap_slot, center=(0.15, 0, h * 0.3))
    fp = flap.positions
    fp[:, 2] -= 1.2 * (1 - np.cos(fp[:, 1] / (w / 2 + 0.2) * math.pi / 2)) * (fp[:, 0] > 0)
    flap.compute_normals(50.0)
    button = pm.lathe([[0, 0], [0.7, 0], [0.6, 0.35], [0, 0.45]], 10, slot=button_slot)
    btn = place(button, (d / 2 + 0.8, 0.0, h * 0.12), (1, 0, 0), (0, 0, 1))
    return merge([part(body, rng), part(flap, rng), part(btn, rng)])


BELT = {"z": 0.0, "width": 5.0, "grow": 2.2, "buckle": True, "pouches": [[0.9, 12, 13, 6], [-2.3, 10, 11, 5]], "tilt": 2.0,
        "frog": False}


@piece("belt", BELT, {"strap": "Leather_Oiled", "buckle": "Metal_Brass", "pouch": "Leather_Umber", "flap": "Leather_Oiled"},
       "W-01 belt with W-07 pouches: a strap following the hips, a buckle, a hanging tip and bellied pouches with flaps")
def belt(p, roles, rng):
    """Waist frame. pouches: [theta (0 front, + right), width, height, depth]."""
    th = np.linspace(-math.pi, math.pi, 97)[:-1]
    z = p["z"] - p["tilt"] * np.cos(th)            # lower at the front, like a belt on the hips
    strap, pts = strap_along("waist", th, z, p["grow"], p["width"], 0.5, roles["strap"], closed=True)
    parts = [part(strap, rng)]
    front = torso_points("waist", 0.0, p["z"] - p["tilt"], p["grow"] + 0.7)
    if p["buckle"]:
        parts.append(part(place(buckle(6.0, 6.5, roles["buckle"]), front, (1, 0, 0), (0, 0, 1)), rng))
        parts.append(part(strap_along("waist", np.linspace(-0.05, -0.32, 6), p["z"] - p["tilt"] - np.linspace(0, 1.0, 6),
                                      p["grow"] + 0.6, p["width"] * 0.9, 0.4, roles["strap"])[0], rng))
    for t, w, h, d in p["pouches"]:
        q = torso_points("waist", t, p["z"] - p["tilt"] * math.cos(t) - h * 0.35, p["grow"] + 0.5 + d / 2.0)
        pc = pouch(w, h, d, roles["pouch"], roles["flap"], roles["buckle"], rng)
        parts.append(place(pc, q, (0, 0, 1), (math.cos(t), math.sin(t), 0)))
    return merge(parts)


SASH = {"z": 1.0, "width": 12.0, "grow": 2.8, "knot": 1.2, "tail": 38.0}


@piece("sash", SASH, {"cloth": "Cloth_Navy"},
       "W-03 sash with tails: a wide cloth wrap with a knot on the hip and two hanging tails")
def sash(p, roles, rng):
    th = np.linspace(-math.pi, math.pi, 97)[:-1]
    n = Noise(int(rng.integers(1 << 30)))
    z = p["z"] + 0.6 * np.sin(th * 3.0)
    wrap, pts = strap_along("waist", th, z, p["grow"], p["width"], 0.5, roles["cloth"], closed=True)
    parts = [part(wrap, rng)]
    k = p["knot"]
    centre = torso_points("waist", k, p["z"], p["grow"] + 2.2)
    knot = pm.bevel_box((4.0, 6.0, 5.5), 1.8, 3, slot=roles["cloth"], center=(0, 0, 0))
    parts.append(part(place(knot, centre, (math.cos(k), math.sin(k), 0), (0, 0, 1)), rng))
    out = np.array([math.cos(k), math.sin(k), 0.0])
    tang = np.array([-math.sin(k), math.cos(k), 0.0])
    for s, L in ((-1, p["tail"]), (1, p["tail"] * 0.8)):
        top = centre + tang * s * 1.5 - np.array([0, 0, 2.0])
        path = [top + out * 0.5, top + out * 1.5 + tang * s * 2.0 - [0, 0, L * 0.35], top + out * 1.2 + tang * s * 3.5 - [0, 0, L * 0.7],
                top + out * 0.6 + tang * s * 4.5 - [0, 0, L]]
        path = pm.catmull_rom(np.asarray(path), 6)
        w = np.linspace(p["width"] * 0.55, p["width"] * 0.48, len(path))
        rows = np.stack([path - tang * (w / 2)[:, None], path + tang * (w / 2)[:, None]], 0)
        wave = 0.8 * np.sin(np.linspace(0, 3, len(path)))[None, :, None] * out[None, None, :]
        tail = grid_surface(rows + wave, slot=roles["cloth"], thickness=0.35)
        parts.append(part(tail, rng))
    return merge(parts)


STRAP = {"from": [0.55, 26.0], "to": [3.7, -22.0], "width": 5.0, "grow": 3.6, "items": "vials", "count": 6,
         "back": True, "trim": False}


@piece("cross_strap", STRAP, {"strap": "Leather_Oiled", "metal": "Metal_Brass", "item": "Glow_Aether", "item2": "Leather_Umber",
                              "trim": "Metal_Gilt"},
       "W-04 bandolier / W-10 baldric: a diagonal strap from one shoulder to the other hip, with vials, knives or cartridges")
def cross_strap(p, roles, rng):
    """Chest frame. from/to: (theta, z) where the strap crosses the front (theta about the body,
    0 = front, +pi/2 = right); it goes over the shoulder and down the back when back = True."""
    (t0, z0), (t1, z1) = p["from"], p["to"]
    # Front run: from the left shoulder (theta < 0 is left... here theta measured toward +Y = right).
    n = 40
    s = np.linspace(0, 1, n)
    th = t0 + (t1 - t0) * s
    zz = z0 + (z1 - z0) * s
    parts = []
    strap, pts = strap_along("chest", th, zz, p["grow"], p["width"], 0.45, roles["strap"])
    parts.append(part(strap, rng))
    if p["back"]:
        th_b = t0 - (s * (2 * math.pi - abs(t1 - t0))) * np.sign(t1 - t0)
        strap_b, _ = strap_along("chest", th_b, zz, p["grow"] - 0.4, p["width"], 0.45, roles["strap"])
        parts.append(part(strap_b, rng))
    if p["trim"]:
        for off in (-1, 1):
            e = torso_points("chest", th, zz + off * (p["width"] / 2.0 - 0.3), p["grow"] + 0.3)
            parts.append(part(tube(e, 0.22, roles["trim"], sides=4, samples=1, smooth=False), rng))
    # Items along the front run.
    for k in range(p["count"]):
        u = 0.25 + 0.5 * k / max(p["count"] - 1, 1)
        t = t0 + (t1 - t0) * u
        z = z0 + (z1 - z0) * u
        q = torso_points("chest", t, z, p["grow"] + 0.8)
        nrm = np.array([math.cos(t), math.sin(t), 0.0])
        along = torso_points("chest", t + 0.02 * (t1 - t0), z + 0.02 * (z1 - z0), p["grow"]) - torso_points("chest", t, z, p["grow"])
        along /= np.linalg.norm(along)
        if p["items"] == "vials":
            vial = pm.lathe([[0, -3.5], [1.2, -3.2], [1.25, 2.0], [0.6, 2.8], [0.6, 3.6], [0, 3.8]], 10, slot=roles["item"])
            cap = pm.lathe([[0, 2.6], [0.8, 2.6], [0.8, 3.9], [0, 4.1]], 8, slot=roles["metal"])
            loop = pm.bevel_box((0.6, 3.2, 1.6), 0.2, 1, slot=roles["strap"], center=(0.0, 0.0, 0.0))
            v = merge([vial, cap])
            parts.append(part(place(v, q + nrm * 0.8, np.cross(along, nrm) * 0 + np.array([0, 0, 1.0]) * 0.3 + along * 0.0 + [0, 0, 1], nrm), rng))
            parts.append(part(place(loop, q + nrm * 1.3, nrm, (0, 0, 1)), rng))
        elif p["items"] == "knives":
            hilt = pm.lathe([[0, -4.5], [0.7, -4.2], [0.75, 0.0], [1.6, 0.3], [1.6, 0.8], [0, 1.0]], 8, slot=roles["item2"])
            sheath = pm.bevel_box((1.0, 3.0, 11.0), 0.4, 2, slot=roles["strap"], center=(0, 0, -6.0))
            parts.append(part(place(merge([hilt, sheath]), q + nrm * 0.6, along * -1.0, nrm), rng))
        elif p["items"] == "cartridges":
            c = pm.lathe([[0, -2.5], [0.75, -2.4], [0.75, 2.0], [0.4, 2.6], [0, 2.7]], 8, slot=roles["item"] if k % 2 else roles["metal"])
            parts.append(part(place(c, q + nrm * 0.9, np.array([0, 0, 1.0]), nrm), rng))
    return merge(parts)


HARNESS = {"grow": 3.2, "width": 3.2, "rings": True}


@piece("harness", HARNESS, {"strap": "Leather_Oiled", "metal": "Metal_Brass", "tag": "Cloth_Teal"},
       "W-09 harness: crossing straps over the chest and back, D-rings and a carabiner")
def harness(p, roles, rng):
    parts = []
    n = 30
    s = np.linspace(0, 1, n)
    for side in (-1, 1):
        # Shoulder straps: from the top of the shoulder down the front to the waist, crossing.
        th = side * (0.62 - 0.9 * s)
        zz = 22.0 - 38.0 * s
        st, _ = strap_along("chest", th, zz, p["grow"], p["width"], 0.4, roles["strap"])
        parts.append(part(st, rng))
        th_b = side * (math.pi - 0.62 + 0.9 * s)
        stb, _ = strap_along("chest", th_b, zz, p["grow"] - 0.3, p["width"], 0.4, roles["strap"])
        parts.append(part(stb, rng))
    th = np.linspace(-math.pi, math.pi, 73)[:-1]
    band, _ = strap_along("chest", th, np.full(len(th), -14.0), p["grow"] + 0.2, p["width"] + 0.8, 0.45, roles["strap"], closed=True)
    parts.append(part(band, rng))
    if p["rings"]:
        for t, z in ((0.0, -2.0), (0.55, -14.0), (-0.55, -14.0)):
            q = torso_points("chest", t, z, p["grow"] + 0.7)
            ring = pm.sweep_tube([[2.0 * math.cos(a), 0.0, 2.0 * math.sin(a)] for a in np.linspace(0, 2 * math.pi, 17)], 0.32,
                                 sides=6, smooth=False, closed=True, slot=roles["metal"])
            parts.append(part(place(ring, q, (math.cos(t), math.sin(t), 0), (0, 0, 1)), rng))
        q = torso_points("chest", 0.55, -18.0, p["grow"] + 1.0)
        cara = pm.sweep_tube([[1.4 * math.cos(a), 0, 3.4 * math.sin(a) - 3.0] for a in np.linspace(0, 2 * math.pi, 17)], 0.3,
                             sides=6, smooth=False, closed=True, slot=roles["metal"])
        parts.append(part(place(cara, q, (math.cos(0.55), math.sin(0.55), 0), (0, 0, 1)), rng))
        tag = pm.bevel_box((0.3, 3.0, 5.0), 0.1, 1, slot=roles["tag"], center=(0, 0, -3.0))
        q = torso_points("chest", -0.55, -16.0, p["grow"] + 0.9)
        parts.append(part(place(tag, q, (math.cos(-0.55), math.sin(-0.55), 0), (0, 0, 1)), rng))
    return merge(parts)


SCABBARD = {"length": 80.0, "width": 5.5, "throat_r": 2.0, "theta": -1.9, "z": -2.0, "angle": 28.0, "hilt": True}


@piece("scabbard", SCABBARD, {"leather": "Leather_Oiled", "metal": "Metal_SteelBare", "hilt": "Leather_Umber", "fittings": "Metal_Brass"},
       "W-06 scabbard on the hip: a tapered leather sheath with locket and chape, hanging back at an angle")
def scabbard(p, roles, rng):
    """Waist frame; theta places it round the hips (-1.9: the left hip, toward the back)."""
    L, W = p["length"], p["width"]
    n = 20
    z = np.linspace(0, -L, n)
    w = W * (1.0 - 0.45 * (np.arange(n) / (n - 1)) ** 1.5)
    prof = pm.superellipse(1.0, 1.0, 2.6, 14)
    path = np.stack([np.zeros(n), np.zeros(n), z], 1)
    sheath = pm.loft(path, prof, scale=np.stack([w * 0.25, w * 0.5], 1), up=(1, 0, 0), slot=roles["leather"])
    parts = [part(sheath, rng)]
    for zc, h, slot in ((-1.5, 4.0, roles["fittings"]), (-L + 4.0, 7.5, roles["metal"])):
        fit = pm.bevel_box((W * 0.3, W * 1.05, h), 0.4, 2, slot=slot, center=(0, 0, zc - h / 2 + 1.5))
        parts.append(part(fit, rng))
    m = merge(parts)
    m.rotate("x", 90.0)
    m.rotate("x", -90.0)
    m.rotate("y", -p["angle"])               # tip swings back
    t = p["theta"]
    q = torso_points("waist", t, p["z"], 6.0)
    m.rotate("z", math.degrees(t) + 90.0)
    return m.translate(q)


BOOK = {"w": 16.0, "h": 22.0, "d": 5.0, "chain": 22.0, "theta": 1.7, "clasp": True}


@piece("grimoire", BOOK, {"cover": "Leather_Oiled", "pages": "Cloth_Linen", "metal": "Metal_Brass"},
       "W-05 book on a chain at the hip: a leather-bound book with brass corners and a clasp")
def grimoire(p, roles, rng):
    W, H, D = p["w"], p["h"], p["d"]
    cover = pm.bevel_box((D, W, H), 0.6, 2, slot=roles["cover"], center=(0, 0, 0))
    pages = pm.bevel_box((D - 1.0, W - 0.6, H - 1.2), 0.2, 1, slot=roles["pages"], center=(0, 0.6, 0))
    cut = pages.positions[pages.faces].mean(1)[:, 1] > W / 2 - 0.4
    parts = [part(cover, rng), part(pages.subset(cut), rng)]
    for sy in (-1, 1):
        for sz in (-1, 1):
            c = pm.bevel_box((D + 0.4, 2.6, 2.6), 0.4, 1, slot=roles["metal"], center=(0, sy * (W / 2 - 1.1), sz * (H / 2 - 1.1)))
            parts.append(part(c, rng))
    if p["clasp"]:
        parts.append(part(pm.bevel_box((D + 0.6, 3.0, 2.0), 0.3, 1, slot=roles["metal"], center=(0, W / 2, 0)), rng))
    links = [[0, -W / 2 + 1, H / 2 + 0.5]]
    for k in range(1, 9):
        links.append([0.4 * math.sin(k), -W / 2 + 1 - k * 0.3, H / 2 + 0.5 + k * p["chain"] / 8.0])
    parts.append(part(tube(links, 0.35, roles["metal"], sides=5, samples=2), rng))
    m = merge(parts)
    t = p["theta"]
    q = torso_points("waist", t, -H / 2 - 6.0, 3.0 + D / 2)
    m.rotate("z", math.degrees(t))
    return m.translate(q)


PACK = {"w": 30.0, "h": 40.0, "d": 15.0, "roll": True, "frame": False, "lantern": False}


@piece("pack", PACK, {"canvas": "Cloth_Canvas", "leather": "Leather_Umber", "metal": "Metal_IronCast", "wood": "Wood_Walnut",
                      "roll": "Cloth_Russet", "glow": "Glow_Candle"},
       "B-05 pack: a canvas pack with flap, straps and a bedroll (optionally on a wooden frame)")
def pack(p, roles, rng):
    """Back frame (origin on the upper back's surface, body axes): the pack hangs behind (-X)."""
    W, H, D = p["w"], p["h"], p["d"]
    body = pm.bevel_box((D, W, H), 4.0, 3, slot=roles["canvas"], flat_cells=(2, 3, 4))
    bp = body.positions
    bp[:, 0] -= 1.2 * np.cos(bp[:, 1] / W * math.pi) * (bp[:, 0] < 0)
    body.compute_normals(50.0)
    body.translate((-D / 2 - 1.0, 0, -H / 2 + 2.0))
    parts = [part(body, rng)]
    flap = pm.bevel_box((D + 1.0, W + 0.6, H * 0.35), 1.5, 2, slot=roles["leather"], center=(-D / 2 - 1.0, 0, 2.0 - H * 0.15))
    parts.append(part(flap, rng))
    for y in (-W * 0.25, W * 0.25):
        strap = pm.bevel_box((D + 1.4, 3.0, 0.5), 0.2, 1, slot=roles["leather"], center=(-D / 2 - 1.0, y, -H * 0.35))
        strap.rotate("y", 90)
        strap.translate((0, 0, 0))
        parts.append(part(pm.bevel_box((0.6, 3.0, H * 0.9), 0.2, 1, slot=roles["leather"], center=(-D - 1.6, y, -H / 2 + 4)), rng))
        # Shoulder straps from the pack's top over the shoulders.
        parts.append(part(tube([[-1.0, y * 1.4, 4.0], [3.0, y * 1.5, 9.0], [10.0, y * 1.5, 6.0]], 1.0, roles["leather"], sides=5, samples=3), rng))
    if p["roll"]:
        roll = pm.lathe([[0, -W * 0.6], [5.0, -W * 0.58], [5.4, 0.0], [5.0, W * 0.58], [0, W * 0.6]], 18, slot=roles["roll"])
        roll.rotate("x", 90.0)
        parts.append(part(roll.translate((-D / 2 - 1.0, 0, 7.5)), rng))
    if p["lantern"]:
        cage = pm.lathe([[0, -9], [3.0, -8.5], [3.2, -2], [1.5, 0], [0, 0.5]], 8, slot=roles["metal"], crease_deg=30)
        glow = pm.lathe([[0, -7.5], [2.6, -7], [2.6, -2.5], [0, -2]], 12, slot=roles["glow"])
        lan = merge([cage, glow])
        parts.append(part(lan.translate((-D - 4.0, W / 2 + 2.0, -H + 6.0)), rng))
    return merge(parts)


COIL = {"radius": 17.0, "rope": 1.5, "turns": 5, "grapnel": True, "across": True}


@piece("rope_coil", COIL, {"rope": "Rope_Hemp", "metal": "Metal_IronCast"},
       "B-06 rope coil worn across the body (35 cm), with a grapnel")
def rope_coil(p, roles, rng):
    """Back frame: the coil sits diagonally on the back, the bottom on the right hip."""
    R, r = p["radius"], p["rope"]
    parts = []
    for k in range(p["turns"]):
        t = np.linspace(0, 2 * math.pi, 41)
        rr = R - k * 0.35 + 0.3 * np.sin(t * 2 + k)
        pts = np.stack([np.full_like(t, -2.0 - (k - p["turns"] / 2) * r * 1.6 * 0.5), rr * np.cos(t), rr * np.sin(t)], 1)
        parts.append(part(pm.rope(pts, r * 0.62, smooth=False, closed=True, slot=roles["rope"]), rng))
    m = merge(parts)
    m.rotate("x", -35.0 if p["across"] else 0.0)
    m.translate((-3.5, 0.0, -10.0))
    out = [m]
    if p["grapnel"]:
        shank = pm.lathe([[0, -10], [0.9, -9.5], [0.8, 0], [0, 0.5]], 8, slot=roles["metal"])
        hooks = []
        for k in range(3):
            a = 2 * math.pi * k / 3
            hooks.append(tube([[0, 0, -9.5], [3.5 * math.cos(a), 3.5 * math.sin(a), -8.0], [5.0 * math.cos(a), 5.0 * math.sin(a), -4.5],
                               [3.8 * math.cos(a), 3.8 * math.sin(a), -2.5]], 0.45, roles["metal"], sides=6, samples=3,
                              radius_scale=[1, 1, 0.8, 0.3]))
        g = merge([shank] + hooks)
        g.rotate("y", 160.0)
        out.append(part(g.translate((-6.0, 12.0, -30.0)), rng))
    return merge(out)
