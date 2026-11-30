"""Armour for the gear kit (characters review section 7: N-01, S-, T-01/02, A-, L-, F-).

Torso pieces hug the measured torso (gear_body.torso_radius, Manny's bind pose) and are built in
their frame (chest, collar, waist: body axes, origin on the landmark). Pauldrons sit on the
shoulder frame (the idle pose, body axes), limb plates on limb frames (Z up the limb from the
lower joint's end: the elbow or the knee is the origin and the limb hangs along -Z).

Blackened steel is a dielectric coat (Metal_SteelBlackened); bare steel shows on rolled edges,
ridges and rivets (Metal_SteelBare), as the characters review asks.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import merge, smoothstep
from . import gear_body
from .gear import grid_surface, part, piece, place, rivet, tube


def torso_points(frame, theta, z_local, grow, body="Manny"):
    """Points on the torso surface grown by `grow` cm, in a torso frame's local coordinates
    (theta 0 = front, +pi/2 = right; z_local relative to the frame origin)."""
    origin = gear_body.landmark_body(frame if frame != "chest" else "chest", body)
    theta = np.asarray(theta, np.float64)
    zb = np.asarray(z_local, np.float64) + origin[2]
    r, cx = gear_body.torso_radius(theta, zb, body)
    r = r + grow
    x = cx + r * np.cos(theta) - origin[0]
    y = r * np.sin(theta) - origin[1]
    return np.stack([x, y, zb - origin[2]], axis=-1)


def torso_band(frame, theta, z_bottom, z_top, grow, rows=12, slot="Default", thickness=0.4, bulge=None):
    """A shell wrapped round the torso between z_bottom(theta) and z_top(theta) (arrays over
    theta, local z). bulge(s, theta) adds extra outward offset (a medial ridge, a flare)."""
    theta = np.asarray(theta, np.float64)
    s = np.linspace(0.0, 1.0, rows)
    ss, tt = np.meshgrid(s, theta, indexing="ij")
    zz = np.asarray(z_bottom)[None, :] + (np.asarray(z_top) - np.asarray(z_bottom))[None, :] * ss
    g = grow + (bulge(ss, tt) if bulge is not None else 0.0)
    pts = torso_points(frame, tt, zz, g)
    return grid_surface(pts, slot=slot, thickness=thickness, crease_deg=70.0), pts


def edge_roll(points, radius, slot, closed=False):
    return tube(points, radius, slot, sides=6, samples=2, closed=closed)


# ------------------------------------------------------------------------- breastplate (T-01)

CUIRASS = {"grow": 3.0, "top_front": 19.0, "top_side": 9.0, "bottom": -21.0, "ridge": 1.4, "faulds": 3, "fauld_h": 6.5,
           "sigil": False, "back": True, "rivets": True}


@piece("cuirass", CUIRASS, {"plate": "Metal_SteelBlackened", "edge": "Metal_SteelBare", "strap": "Leather_Oiled",
                            "sigil": "Metal_Gilt"},
       "T-01/T-02 breastplate and backplate with a medial ridge, rolled edges, armholes and three lames of faulds")
def cuirass(p, roles, rng):
    n = 72
    theta = np.linspace(-math.pi, math.pi, n + 1)
    side = np.abs(np.sin(theta))
    top = p["top_front"] - (p["top_front"] - p["top_side"]) * side ** 0.6         # armholes dip at the sides
    neck = np.exp(-(theta / 0.45) ** 2) * 5.0 + np.exp(-((np.abs(theta) - math.pi) / 0.5) ** 2) * 2.5
    top = top - neck                                                                  # neckline scoops
    bottom = np.full_like(theta, p["bottom"]) - 2.5 * np.cos(theta).clip(0, 1) ** 2  # a slight point at the front

    def bulge(ss, tt):
        ridge = p["ridge"] * np.exp(-(tt / 0.18) ** 2) * np.sin(ss * math.pi) ** 0.5
        belly = 1.2 * np.cos(tt).clip(0, 1) * smoothstep(0.0, 0.4, ss) * (1 - smoothstep(0.6, 1.0, ss))
        return ridge + belly
    plate, pts = torso_band("chest", theta, bottom, top, p["grow"], rows=16, slot=roles["plate"], thickness=0.35, bulge=bulge)
    parts = [part(plate, rng)]
    parts.append(part(edge_roll(pts[-1], 0.55, roles["edge"]), rng))
    parts.append(part(edge_roll(pts[0], 0.55, roles["edge"]), rng))
    # Faulds: overlapping lames below the plate, each a little wider.
    z = p["bottom"]
    for k in range(p["faulds"]):
        z0 = z - p["fauld_h"] * (k + 1) + 1.2 * k
        z1 = z0 + p["fauld_h"]
        th = np.linspace(-1.9, 1.9, 41)
        lame, lp = torso_band("chest", th, np.full_like(th, z0), np.full_like(th, z1), p["grow"] + 0.8 + 0.6 * k, rows=5,
                              slot=roles["plate"], thickness=0.3, bulge=lambda ss, tt: 0.8 * (1 - ss))
        parts.append(part(lame, rng))
        parts.append(part(edge_roll(lp[0], 0.45, roles["edge"]), rng))
        if p["rivets"]:
            for t in (-1.5, 0.0, 1.5):
                q = torso_points("chest", t, z1 - 1.2, p["grow"] + 1.3 + 0.6 * k)
                parts.append(rivet(q, (math.cos(t), math.sin(t), 0.0), 0.45, roles["edge"]))
    # Side straps and buckles under the arms.
    for s in (-1, 1):
        q = torso_points("chest", s * math.pi / 2, 0.0, p["grow"] + 0.4)
        strap = pm.bevel_box((10.0, 0.5, 3.0), 0.2, 1, slot=roles["strap"], center=(0, 0, 0))
        parts.append(part(place(strap, q, (0, s, 0), (1, 0, 0)), rng))
    if p["sigil"]:
        from .gear_weapons import _sigil
        sg = _sigil(6.0, roles["sigil"], depth=0.35)
        q = torso_points("chest", 0.0, 6.0, p["grow"] + p["ridge"] + 0.1)
        parts.append(part(place(sg, q, (1, 0, 0.12), (0, 0, 1)), rng))
    if p["rivets"]:
        for t in np.linspace(-2.6, 2.6, 9):
            zt = np.interp(t, theta, top) - 1.6
            q = torso_points("chest", t, zt, p["grow"] + 0.35)
            parts.append(rivet(q, (math.cos(t), math.sin(t), 0.25), 0.4, roles["edge"]))
    return merge(parts)


GORGET = {"lames": 3, "r_top": (9.0, 8.0), "r_bot": (15.0, 12.5), "height": 9.0}


@piece("gorget", GORGET, {"plate": "Metal_SteelBlackened", "edge": "Metal_SteelBare"},
       "N-01 gorget: three overlapping lames round the neck, flaring onto the collarbones")
def gorget(p, roles, rng):
    """Collar frame: origin at the base of the neck (front-back centre), body axes."""
    parts = []
    H = p["height"]
    lh = H / p["lames"] + 1.0
    th = np.linspace(-math.pi, math.pi, 61)
    for k in range(p["lames"]):
        z1 = H * 0.55 - k * (lh - 1.0)
        z0 = z1 - lh
        zz = np.linspace(z0, z1, 4)
        z2, t2 = np.meshgrid(zz, th, indexing="ij")
        u = (H * 0.55 - z2) / H
        rx = p["r_top"][0] + (p["r_bot"][0] - p["r_top"][0]) * u + 0.4 * (z1 - z2) / lh
        ry = p["r_top"][1] + (p["r_bot"][1] - p["r_top"][1]) * u + 0.4 * (z1 - z2) / lh
        dip = 2.0 * np.cos(t2).clip(0, 1) ** 2
        pts = np.stack([rx * np.cos(t2) - 0.5, ry * np.sin(t2) * 1.25, z2 - dip], 2)
        lame = grid_surface(pts, slot=roles["plate"], thickness=0.3)
        parts.append(part(lame, rng))
        parts.append(part(edge_roll(pts[0], 0.4, roles["edge"]), rng))
    return merge(parts)


# --------------------------------------------------------------------------- pauldrons (S-)

PAULDRON = {"lames": 3, "width": 22.0, "depth": 19.0, "cap_drop": 9.0, "lame_h": 6.0, "overlap": 1.5, "flare": 1.5,
            "thickness": 0.4, "ridge": 0.0, "rivets": True, "scale": 1.0, "sigil": False, "spike": 0}


@piece("pauldron", PAULDRON, {"plate": "Metal_SteelBlackened", "edge": "Metal_SteelBare", "strap": "Leather_Oiled",
                              "sigil": "Metal_Gilt"},
       "S-01/S-02 pauldron: a domed cap over the shoulder and lames stepping down the arm, rolled edges (right side)")
def pauldron(p, roles, rng):
    """Shoulder frame: origin on top of the shoulder, X forward, Y outward (right), Z up."""
    W, D = p["width"] * p["scale"], p["depth"] * p["scale"]
    parts = []
    # Cap: half an ellipsoid dome centred over the shoulder joint, open toward the neck.
    a = np.linspace(-1.35, 1.35, 33)                    # around (front to back over the outside)
    b = np.linspace(0.0, 1.0, 12)                       # from the crest down
    bb, aa = np.meshgrid(b, a, indexing="ij")
    rx, ry = D / 2.0, W / 2.0
    cz = -p["cap_drop"]
    elev = (1.0 - bb) * (math.pi / 2) * 0.98            # from the top down to the horizontal
    x = rx * np.cos(elev) * np.sin(aa) * 1.0
    y = ry * np.cos(elev) * np.cos(aa) * 0.95 - 4.0
    z = cz + (p["cap_drop"] + 1.5) * np.sin(elev)
    ridge = p["ridge"] * np.exp(-(aa / 0.2) ** 2) * np.sin(elev)
    pts = np.stack([x, y + ridge * 0.3, z + ridge], 2)
    pts = pts[::-1]                                     # rows bottom to top: faces point outward
    cap = grid_surface(np.transpose(pts, (0, 1, 2)), slot=roles["plate"], thickness=p["thickness"])
    fn = cap.face_normals()[0]
    cen = cap.positions[cap.faces].mean(1) - np.array([0, -4.0, cz])
    if np.mean(np.einsum("ij,ij->i", fn, cen)) < 0:
        cap.faces = cap.faces[:, ::-1].copy()
        cap.compute_normals(70.0)
    parts.append(part(cap, rng))
    parts.append(part(edge_roll(pts[0], 0.6, roles["edge"]), rng))
    # Lames: bands of the same ellipse, each lower and a little wider, overlapping the one above.
    for k in range(p["lames"]):
        top = cz + 1.0 - k * (p["lame_h"] - p["overlap"])
        bot = top - p["lame_h"]
        g = 1.0 + 0.06 * (k + 1) + p["flare"] * 0.02 * (k + 1)
        a2 = np.linspace(-1.2 + 0.08 * k, 1.2 - 0.08 * k, 29)
        zz = np.linspace(bot, top, 4)
        z2, a3 = np.meshgrid(zz, a2, indexing="ij")
        out = 1.0 + 0.05 * (top - z2) / p["lame_h"]
        lx = rx * g * np.sin(a3) * out
        ly = ry * g * 0.95 * np.cos(a3) * out - 4.0
        lpts = np.stack([lx, ly, z2], 2)
        lame = grid_surface(lpts, slot=roles["plate"], thickness=p["thickness"])
        fn = lame.face_normals()[0]
        cen = lame.positions[lame.faces].mean(1) - np.array([0, -4.0, 0])
        cen[:, 2] = 0
        if np.mean(np.einsum("ij,ij->i", fn, cen)) < 0:
            lame.faces = lame.faces[:, ::-1].copy()
            lame.compute_normals(70.0)
        parts.append(part(lame, rng))
        parts.append(part(edge_roll(lpts[0], 0.5, roles["edge"]), rng))
        if p["rivets"]:
            for t in (-0.8, 0.0, 0.8):
                q = np.array([rx * g * math.sin(t) * 1.02, ry * g * 0.95 * math.cos(t) * 1.02 - 4.0, top - 1.2])
                parts.append(rivet(q, (math.sin(t), math.cos(t), 0.0), 0.45, roles["edge"]))
    for s in range(p["spike"]):
        t = (s - (p["spike"] - 1) / 2.0) * 0.5
        base = np.array([rx * 0.5 * math.sin(t), ry * 0.5 * math.cos(t) - 4.0, cz + p["cap_drop"] * 0.85])
        sp = pm.lathe([[0, 0], [1.6, 0], [0.8, 3.5], [0, 8.0]], 8, slot=roles["edge"], crease_deg=30)
        parts.append(part(place(sp, base, (math.sin(t) * 0.5, 0.8, 1.0), (1, 0, 0)), rng))
    if p["sigil"]:
        from .gear_weapons import _sigil
        sg = _sigil(5.0, roles["sigil"], depth=0.3)
        q = np.array([0.0, ry * 0.92 - 4.0 + 0.4, cz + 2.5])
        parts.append(part(place(sg, q, (0, 1, 0.35), (0, 0, 1)), rng))
    # Strap under the arm.
    strap = tube([[rx * 0.9, ry * 0.4 - 4.0, cz - 10], [rx * 0.6, -2.0, cz - 14], [-rx * 0.6, -2.0, cz - 14], [-rx * 0.9, ry * 0.4 - 4.0, cz - 10]],
                 0.5, roles["strap"], sides=5, samples=3)
    parts.append(part(strap, rng))
    return merge(parts)


EPAULETTE = {"board_w": 12.0, "board_d": 8.0, "fringe": 7.0, "strands": 16}


@piece("epaulette", EPAULETTE, {"board": "Metal_Gilt", "fringe": "Metal_Gilt", "cloth": "Cloth_Navy"},
       "S-03 epaulette: a padded board on the shoulder with a gilt bullion fringe (right side)")
def epaulette(p, roles, rng):
    W, D = p["board_w"], p["board_d"]
    outline = pm.rounded_rect(D, W, 3.5, 4).points
    board = pm.extrude(outline, 1.2, bevel=0.45, slot=roles["cloth"])
    # Curve the board over the shoulder (lateral end lower).
    pz = board.positions
    pz[:, 2] -= 0.012 * (pz[:, 1] + W / 2) ** 2
    board.translate((0.0, 2.0, 0.6))
    board.compute_normals(50.0)
    parts = [part(board, rng)]
    rim = np.stack([outline[:, 0] * 1.02, outline[:, 1] * 1.02 + 2.0, 1.85 - 0.012 * (outline[:, 1] * 1.02 + W / 2) ** 2], 1)
    parts.append(part(tube(np.vstack([rim, rim[:1]]), 0.35, roles["board"], sides=5, samples=1, smooth=False), rng))
    # Fringe round the lateral end: bullion strands hanging down and out.
    for k in range(p["strands"]):
        a = -1.25 + 2.5 * k / (p["strands"] - 1)
        top = np.array([D / 2 * 0.9 * math.sin(a), 2.0 + W / 2 * 0.75 + 1.6 * math.cos(a), 0.8 - 0.012 * (W * 0.95) ** 2])
        bottom = top + np.array([0.6 * math.sin(a), 1.6 + 0.4 * math.cos(a), -p["fringe"]])
        parts.append(part(tube([top, (top + bottom) / 2 + [0, 0.3, 0], bottom], 0.42, roles["fringe"], sides=5, samples=2), rng))
    m = merge(parts)
    m.translate((0.0, -4.0, 0.2))
    return m


# ------------------------------------------------------------------------------ arms (A-)

BRACER = {"z0": -8.0, "z1": -25.5, "r_top": 5.6, "r_bot": 4.7, "flatten": 0.88, "kind": "leather", "lacing": True,
          "ridge": 0.0, "cuff_flare": 0.0, "plates": 0}


@piece("bracer", BRACER, {"shell": "Leather_Oiled", "edge": "Leather_Umber", "lace": "Cloth_Linen", "plate": "Metal_SteelBare",
                          "inlay": "Metal_IronCast", "glow": "Glow_Rune"},
       "A-01 bracer / A-02 vambrace / A-05 gauntlet cuff on the forearm: a tapered shell with lacing, a ridge or plates")
def bracer(p, roles, rng):
    """Forearm frame: origin at the elbow, the forearm hangs along -Z to the wrist (-27)."""
    z = np.linspace(p["z0"], p["z1"], 14)
    u = (z - p["z0"]) / (p["z1"] - p["z0"])
    r = p["r_top"] + (p["r_bot"] - p["r_top"]) * u
    r = r + p["cuff_flare"] * smoothstep(0.7, 1.0, u)
    n = 40
    th = np.linspace(-math.pi, math.pi, n + 1)
    tt, zz = np.meshgrid(th, z, indexing="xy")
    rr = r[:, None] * np.ones_like(tt)
    ridge = p["ridge"] * np.exp(-((tt - 0.0) / 0.25) ** 2) * np.sin(np.pi * (zz - p["z0"]) / (p["z1"] - p["z0"]))
    x = (rr + ridge) * np.cos(tt)
    y = (rr + ridge) * np.sin(tt) * p["flatten"]
    gap = 0.0
    pts = np.stack([x, y, zz], 2)[::-1]                 # rows bottom to top
    slot = roles["plate"] if p["kind"] == "plate" else roles["shell"]
    shell = grid_surface(pts, slot=slot, thickness=0.4)
    parts = [part(shell, rng)]
    edge = roles["edge"] if p["kind"] != "plate" else roles["plate"]
    parts.append(part(edge_roll(pts[0], 0.45, edge, closed=True), rng))
    parts.append(part(edge_roll(pts[-1], 0.45, edge, closed=True), rng))
    if p["lacing"]:
        # Criss-cross lacing on the inside of the forearm (-Y).
        laces = []
        zs = np.linspace(p["z0"] - 1.5, p["z1"] + 1.5, 7)
        for k in range(len(zs) - 1):
            for s in (-1, 1):
                a0 = -math.pi / 2 + s * 0.28
                a1 = -math.pi / 2 - s * 0.28
                r0 = np.interp(zs[k], z[::-1], r[::-1]) + 0.35
                r1 = np.interp(zs[k + 1], z[::-1], r[::-1]) + 0.35
                laces.append([[r0 * math.cos(a0), r0 * math.sin(a0) * p["flatten"], zs[k]],
                              [r1 * math.cos(a1), r1 * math.sin(a1) * p["flatten"], zs[k + 1]]])
        for seg in laces:
            parts.append(part(tube(seg, 0.18, roles["lace"], sides=4, samples=1, smooth=False), rng))
    for k in range(p["plates"]):
        # Splints on the back of the forearm (+X), or glowing rune inlays.
        zc = p["z0"] - 3.0 - k * 4.5
        rz = np.interp(zc, z[::-1], r[::-1])
        splint = pm.bevel_box((0.5, 2.0, 3.6), 0.2, 1, slot=roles["inlay"], center=(0, 0, 0))
        parts.append(part(place(splint, (rz + 0.35, 0.0, zc), (1, 0, 0), (0, 0, 1)), rng))
    return merge(parts)


GAUNTLET = {"z": -26.0, "length": 9.0, "r0": 4.8, "r1": 6.4}


@piece("gauntlet_cuff", GAUNTLET, {"plate": "Metal_SteelBare", "edge": "Metal_Brass", "leather": "Leather_Oiled"},
       "A-05 gauntlet cuff: a flared plate cuff over the wrist")
def gauntlet_cuff(p, roles, rng):
    z0 = p["z"]
    prof = [[p["r0"] - 0.4, z0 + 0.4], [p["r0"], z0], [p["r0"] + 0.4, z0 - p["length"] * 0.4], [p["r1"], z0 - p["length"]],
            [p["r1"] + 0.6, z0 - p["length"] - 0.3]]
    cuff = pm.lathe([[r, zz] for r, zz in prof[::-1]][::-1], 32, slot=roles["plate"], crease_deg=60.0)
    cuff.positions[:, 1] *= 0.88
    cuff.compute_normals(60.0)
    parts = [part(cuff, rng)]
    t = np.linspace(0, 2 * math.pi, 41)
    rim = np.stack([(p["r1"] + 0.6) * np.cos(t), (p["r1"] + 0.6) * np.sin(t) * 0.88, np.full_like(t, z0 - p["length"] - 0.3)], 1)
    parts.append(part(tube(rim, 0.4, roles["edge"], sides=5, samples=1, smooth=False, closed=True), rng))
    return merge(parts)


# ------------------------------------------------------------------------------ legs (L-)

GREAVE = {"z0": -7.0, "z1": -36.0, "r_top": 7.2, "r_bot": 5.4, "wrap": 2.2, "ridge": 0.9, "poleyn": True}


@piece("greave", GREAVE, {"plate": "Metal_SteelBlackened", "edge": "Metal_SteelBare", "strap": "Leather_Oiled"},
       "L-04 greave with an L-03 poleyn: a ridged shin plate wrapping the calf, a knee cup with a side wing")
def greave(p, roles, rng):
    """Knee frame: origin at the knee, the shin hangs along -Z to the ankle (-42), X forward."""
    z = np.linspace(p["z0"], p["z1"], 16)
    u = (z - p["z0"]) / (p["z1"] - p["z0"])
    r = p["r_top"] + (p["r_bot"] - p["r_top"]) * u - 0.8 * np.sin(u * math.pi) * (u > 0.6)
    w = p["wrap"]
    th = np.linspace(-w, w, 31)
    tt, zz = np.meshgrid(th, z, indexing="xy")
    ridge = p["ridge"] * np.exp(-(tt / 0.2) ** 2)
    rr = r[:, None] + ridge
    pts = np.stack([rr * np.cos(tt) + 1.2, rr * np.sin(tt) * 0.92, zz], 2)[::-1]
    shell = grid_surface(pts, slot=roles["plate"], thickness=0.4)
    fn = shell.face_normals()[0]
    if np.mean(fn[:, 0]) < 0:
        shell.faces = shell.faces[:, ::-1].copy()
        shell.compute_normals(70.0)
    parts = [part(shell, rng)]
    parts.append(part(edge_roll(pts[0], 0.45, roles["edge"]), rng))
    parts.append(part(edge_roll(pts[-1], 0.45, roles["edge"]), rng))
    for zc in (p["z0"] - 5.0, p["z1"] + 5.0):
        rz = np.interp(zc, z[::-1], r[::-1])
        t = np.linspace(w, 2 * math.pi - w, 25)
        strap = np.stack([(rz + 0.2) * np.cos(t) + 1.2, (rz + 0.2) * np.sin(t) * 0.92, np.full_like(t, zc)], 1)
        parts.append(part(tube(strap, 0.35, roles["strap"], sides=4, samples=1, smooth=False), rng))
    if p["poleyn"]:
        cup = pm.lathe([[0, 3.6], [3.0, 3.2], [5.2, 1.6], [6.0, 0.0], [6.2, -0.4]][::-1], 24, slot=roles["plate"], crease_deg=60)
        cup.rotate("y", 90.0)
        cup.translate((2.6, 0.0, 1.0))
        parts.append(part(cup, rng))
        wing = pm.lathe([[0, 0.8], [3.0, 0.6], [3.6, 0.0], [3.8, -0.2]][::-1], 18, slot=roles["plate"], crease_deg=60)
        wing.rotate("x", -90.0)
        wing.translate((3.0, 5.6, 1.0))
        parts.append(part(wing, rng))
        parts.append(rivet((8.9, 0.0, 1.0), (1, 0, 0), 0.6, roles["edge"]))
    return merge(parts)


BOOTSHELL = {"lames": 3, "toe": True, "width": 10.0}


@piece("sabaton", BOOTSHELL, {"plate": "Metal_SteelBlackened", "edge": "Metal_SteelBare"},
       "F-02 sabaton: overlapping lames over the instep and a toe cap, worn over a boot")
def sabaton(p, roles, rng):
    """Foot frame: origin at the ankle, X along the foot (the ball at about +15, z -7.5), Z up."""
    parts = []
    W = p["width"]
    for k in range(p["lames"] + 1):
        x0 = 1.0 + k * 3.6
        x1 = x0 + 4.4
        last = k == p["lames"]
        xs = np.linspace(x0, x1 + (3.5 if last else 0.0), 5)
        a = np.linspace(-1.35, 1.35, 21)
        xx, aa = np.meshgrid(xs, a, indexing="ij")
        h = 6.2 - 0.33 * xx - (1.5 * smoothstep(x1, x1 + 3.5, xx) if last else 0.0)
        rw = W / 2.0 * (1.0 - (0.25 * smoothstep(x1, x1 + 3.5, xx) if last else 0.0)) + 0.3
        y = rw * np.sin(aa)
        z = -7.0 + 1.0 + (h + 1.0) * np.cos(aa) ** 0.7 - 1.0
        pts = np.stack([xx, y, z], 2)
        lame = grid_surface(pts, slot=roles["plate"], thickness=0.3)
        fn = lame.face_normals()[0]
        if np.mean(fn[:, 2]) < 0:
            lame.faces = lame.faces[:, ::-1].copy()
            lame.compute_normals(70.0)
        parts.append(part(lame, rng))
        parts.append(part(edge_roll(pts[-1] if not last else pts[0], 0.35, roles["edge"]), rng))
    return merge(parts)


BOOTCUFF = {"z": -16.0, "height": 9.0, "r0": 6.6, "r1": 9.0, "turnover": True}


@piece("boot_cuff", BOOTCUFF, {"leather": "Leather_Oiled", "edge": "Leather_Umber"},
       "F-04/F-05 turned-over or bucket boot cuff at the top of the boot shaft")
def boot_cuff(p, roles, rng):
    """Knee frame (origin at the knee, shin along -Z): the cuff's lower edge at z."""
    z0, H = p["z"], p["height"]
    prof = [[p["r0"] - 0.2, z0 - 0.6], [p["r0"] + 0.5, z0], [p["r0"] + (p["r1"] - p["r0"]) * 0.55, z0 + H * 0.55],
            [p["r1"], z0 + H], [p["r1"] - 0.6, z0 + H + 0.4], [p["r1"] - 1.4, z0 + H]]
    if not p["turnover"]:
        prof = prof[:4] + [[p["r1"] - 0.5, z0 + H + 0.3], [p["r1"] - 1.0, z0 + H - 0.2]]
    cuff = pm.lathe(prof, 32, slot=roles["leather"], crease_deg=70.0,
                    modulate=lambda tt, zz, rr: 1.0 + 0.05 * np.cos(tt * 3.0) * smoothstep(z0, z0 + H, zz) + 0.08 * (np.cos(tt) > 0.6) * smoothstep(z0 + H * 0.5, z0 + H, zz))
    cuff.positions[:, 0] += 1.0
    parts = [part(cuff, rng)]
    t = np.linspace(0, 2 * math.pi, 41)
    return merge(parts)


TASSET = {"lames": 3, "width": 18.0, "lame_h": 8.0, "overlap": 1.6, "z_top": 4.0, "radius": 12.0, "arc": 1.5, "point": 3.0}


@piece("tasset", TASSET, {"plate": "Metal_SteelBlackened", "edge": "Metal_SteelBare", "strap": "Leather_Oiled"},
       "L-01 tasset: three lames hanging from the belt over the front of the thigh, the last cut to a lancet point")
def tasset(p, roles, rng):
    """Thigh frame (origin at the hip joint, idle pose, body axes): curves round the thigh's front
    and outside (right side)."""
    parts = []
    R = p["radius"]
    for k in range(p["lames"]):
        top = p["z_top"] - k * (p["lame_h"] - p["overlap"])
        bot = top - p["lame_h"]
        last = k == p["lames"] - 1
        a = np.linspace(-0.55, p["arc"], 25)
        zz = np.linspace(bot, top, 5)
        z2, a2 = np.meshgrid(zz, a, indexing="ij")
        mid = (a2 - (p["arc"] - 0.55) / 2.0 - 0.0)
        if last:
            z2 = np.where(z2 == bot, bot - p["point"] * (1.0 - np.abs(mid) / ((p["arc"] + 0.55) / 2.0)) ** 1.5, z2)
        rr = R + 1.0 + 0.6 * k + 0.5 * (top - z2) / p["lame_h"]
        pts = np.stack([rr * np.cos(a2) + 3.0, rr * np.sin(a2) - 1.0, z2], 2)
        lame = grid_surface(pts, slot=roles["plate"], thickness=0.3)
        fn = lame.face_normals()[0]
        if np.mean(fn[:, 0]) < 0:
            lame.faces = lame.faces[:, ::-1].copy()
            lame.compute_normals(70.0)
        parts.append(part(lame, rng))
        parts.append(part(edge_roll(pts[0], 0.4, roles["edge"]), rng))
    return merge(parts)
