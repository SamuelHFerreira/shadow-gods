"""Weapons and shields for the gear kit (characters review section 7, WP- and SH-).

Weapon frame (frames "grip_r" / "grip_l"): the origin is the middle of the grip, where the fist
closes; +Z runs toward the business end (blade tip, mace head, staff crown, muzzle); a blade's
edges face +-X and its flats +-Y. Pole weapons and staves put the hand about 40% up the shaft.
The frame's rest orientation (blade down and forward at about 25 degrees, out from the leg) comes
from the idle pose in gear_body, so a closed grip would sit round the handle.

Shield frame (frames "shield_l", "buckler_l"): +X is the face, +Z the top, the origin at the
forearm or the fist behind it.
"""
import math

import numpy as np

from .. import parametric as pm
from ..mesh import Mesh, merge, smoothstep
from ..noise import Noise
from .gear import grid_surface, part, piece, place, rivet, tube


# ------------------------------------------------------------------------------- parts

def blade(length, w0, w1, thickness, point_len, fuller=(0.0, 0.0, 0.0), sections=26, slot="Metal_SteelBare",
          single_edge=False, curve=0.0, clip=0.0, notches=0, rng=None, edge_bevel=0.18):
    """A lofted blade along +Z from z = 0: width w0 -> w1 (cm, along X), lenticular section of
    the given thickness (along Y), tapering to a point over the last point_len. fuller =
    (length, width, depth) of the groove from the base. single_edge: the spine is at +X (thick)
    and the edge at -X; curve sweeps the blade toward +X (a sabre) by that many cm at the tip;
    clip raises the edge to the spine over the last `clip` cm (a clipped point)."""
    k = 18
    z = np.linspace(0.0, length, sections)
    u = z / length
    width = w0 + (w1 - w0) * u
    tip = smoothstep(length - point_len, length, z)
    width = width * (1.0 - tip ** 1.4 * 0.97)
    profiles = []
    for i in range(sections):
        w = max(width[i], 0.05)
        t = thickness * (1.0 - 0.75 * tip[i]) + 0.04
        v = np.cos(np.linspace(0.0, 2.0 * math.pi, k, endpoint=False))
        side = np.sign(np.sin(np.linspace(0.0, 2.0 * math.pi, k, endpoint=False)) + 1e-9)
        if single_edge:
            x = -w / 2.0 + w * (1.0 - (v + 1.0) / 2.0)                    # from the spine (+w/2) round to the edge
            spine = (x + w / 2.0) / w                                      # 0 at the edge, 1 at the spine
            half = t / 2.0 * np.clip(spine, 0.0, 1.0) ** 0.6
        else:
            x = v * w / 2.0
            half = t / 2.0 * (1.0 - np.abs(v) ** 2.2) ** 0.75
            half = np.maximum(half, edge_bevel * 0.15)
        fl, fw, fd = fuller
        if fl > 0 and z[i] < fl and not single_edge:
            groove = np.exp(-(x / max(fw / 2.0, 1e-3)) ** 4) * fd * smoothstep(fl, fl * 0.85, z[i])
            half = np.maximum(half - groove, 0.05)
        y = side * half
        profiles.append(pm.Profile(np.stack([y, x], 1), True))
    path = np.stack([np.zeros(sections), np.zeros(sections), z], 1)
    if curve:
        path[:, 0] = curve * u ** 2
    if clip > 0:
        c = smoothstep(length - clip, length, z)
        for i in range(sections):
            pts = profiles[i].points.copy()
            edge_side = pts[:, 1] < 0
            pts[edge_side, 1] *= (1.0 - 0.8 * c[i])
            profiles[i] = pm.Profile(pts, True)
    if notches and rng is not None:
        for _ in range(notches):
            zc = rng.uniform(0.2, 0.8) * length
            depth = rng.uniform(0.3, 0.9)
            side = rng.choice([-1, 1])
            for i in range(sections):
                d = math.exp(-((z[i] - zc) / 2.0) ** 2) * depth
                if d > 0.01:
                    pts = profiles[i].points.copy()
                    m = np.sign(pts[:, 1]) == side
                    pts[m, 1] -= side * d
                    profiles[i] = pm.Profile(pts, True)
    mesh = pm.loft(path, profiles, up=(1.0, 0.0, 0.0), slot=slot, crease_deg=55.0)
    return mesh


def grip(length, radius, slot, ridges=8, flare=0.08, z0=0.0):
    """A lathed grip centred on z = z0 with wire or cord ridges."""
    zs = np.linspace(-length / 2.0, length / 2.0, max(ridges * 3, 8))
    r = radius * (1.0 + flare * (2.0 * np.abs(zs) / length) ** 2)
    rr = r * (1.0 + 0.045 * np.cos(zs / length * ridges * 2 * math.pi))
    prof = np.column_stack([rr, zs + z0])
    prof = np.vstack([[0.0, prof[0, 1]], prof, [0.0, prof[-1, 1]]])
    return pm.lathe(prof, 12, slot=slot, crease_deg=70.0)


def wheel_pommel(radius, thickness, slot, z):
    prof = [[0.0, -thickness / 2], [radius * 0.55, -thickness / 2], [radius, -thickness * 0.25], [radius, thickness * 0.25],
            [radius * 0.55, thickness / 2], [0.0, thickness / 2]]
    m = pm.lathe(prof, 20, slot=slot, crease_deg=50.0)
    m.rotate("y", 90.0)          # disc face toward +-X, so it reads edge-on in the hand
    m.rotate("z", 90.0)
    return m.translate((0.0, 0.0, z))


def cross_guard(width, depth, height, slot, z, curl=0.0):
    pts = []
    for s in np.linspace(-1.0, 1.0, 9):
        pts.append([s * width / 2.0, 0.0, z + curl * abs(s) ** 2])
    rs = 0.5 + 0.5 * (1.0 - np.abs(np.linspace(-1, 1, 9))) ** 0.5
    bar = tube(pts, height / 2.0, slot, sides=8, samples=3, radius_scale=0.75 + 0.35 * rs)
    knob = []
    for s in (-1, 1):
        k = pm.lathe([[0.0, -0.9], [0.8, -0.6], [0.9, 0.0], [0.8, 0.6], [0.0, 0.9]], 10, slot=slot)
        knob.append(k.translate((s * width / 2.0, 0.0, z + curl)))
    block = pm.bevel_box((2.6, depth, height * 1.4), 0.4, 2, slot=slot, center=(0, 0, z))
    return merge([bar, block] + knob)


# ----------------------------------------------------------------------------- swords

SWORD = {"blade": 78.0, "w0": 5.0, "w1": 2.6, "thickness": 0.7, "point": 16.0, "fuller": [40.0, 1.2, 0.18],
         "guard": 20.0, "grip": 11.0, "grip_r": 1.45, "pommel": 2.6, "notches": 0, "curl": 0.8}


@piece("sword", SWORD, {"blade": "Metal_SteelBare", "grip": "Leather_Oiled", "fittings": "Metal_SteelBare"},
       "WP-01 arming sword: lenticular blade with a fuller, cross guard, cord grip, wheel pommel (95 cm)")
def sword(p, roles, rng):
    g = p["grip"]
    parts = []
    b = blade(p["blade"], p["w0"], p["w1"], p["thickness"], p["point"], tuple(p["fuller"]), slot=roles["blade"],
              notches=p["notches"], rng=rng)
    b.translate((0.0, 0.0, g / 2.0 + 1.0))
    parts.append(part(b, rng))
    parts.append(part(cross_guard(p["guard"], 2.2, 1.5, roles["fittings"], g / 2.0 + 0.4, curl=p["curl"]), rng))
    parts.append(part(grip(g, p["grip_r"], roles["grip"], ridges=9), rng))
    parts.append(part(wheel_pommel(p["pommel"], 1.8, roles["fittings"], -g / 2.0 - 1.4), rng))
    return merge(parts)


GREAT = {"blade": 125.0, "w0": 7.0, "w1": 4.2, "thickness": 0.95, "point": 20.0, "ricasso": 15.0, "guard": 34.0,
         "grip": 28.0, "grip_r": 1.7, "sigil": True}


@piece("greatblade", GREAT, {"blade": "Metal_Rust", "edge": "Metal_SteelBare", "grip": "Leather_Oiled",
                             "fittings": "Metal_IronCast", "sigil": "Metal_Gilt"},
       "WP-02 greatblade: a 165 cm two-hander with a ricasso, wide guard and a gilt crescent-and-star")
def greatblade(p, roles, rng):
    g = p["grip"]
    z0 = g * 0.25
    parts = []
    b = blade(p["blade"], p["w0"], p["w1"], p["thickness"], p["point"], (p["blade"] * 0.5, 1.8, 0.25), slot=roles["blade"],
              notches=3, rng=rng)
    b.translate((0.0, 0.0, z0 + 1.0))
    # Bright honed edges: the outer 12% of the width.
    c = b.positions[b.faces].mean(1)
    w_at = np.interp(c[:, 2] - z0 - 1.0, [0, p["blade"]], [p["w0"], p["w1"]])
    edge = np.abs(c[:, 0]) > 0.38 * w_at
    b.slot_names.append(roles["edge"])
    b.face_slots[edge] = 1
    b._dedupe_slots()
    parts.append(part(b, rng))
    ric = pm.bevel_box((p["w0"] * 0.9, p["thickness"] * 1.3, p["ricasso"]), 0.2, 2, slot=roles["fittings"],
                       center=(0, 0, z0 + p["ricasso"] / 2.0 + 0.6))
    parts.append(part(ric, rng))
    parts.append(part(cross_guard(p["guard"], 3.0, 2.2, roles["fittings"], z0 + 0.2, curl=-2.5), rng))
    gr = grip(g, p["grip_r"], roles["grip"], ridges=14)
    gr.translate((0, 0, z0 - g / 2.0))
    parts.append(part(gr, rng))
    pom = pm.lathe([[0, -3.5], [2.2, -3.0], [3.0, -1.5], [2.6, 0.0], [1.2, 0.8], [0, 0.9]], 12, slot=roles["fittings"])
    parts.append(part(pom.translate((0, 0, z0 - g - 0.6)), rng))
    if p["sigil"]:
        for side in (-1, 1):
            s = _sigil(3.0, roles["sigil"])
            s.rotate("x", -90.0 * side)
            s.translate((0.0, side * (p["thickness"] * 0.62 + 0.1), z0 + 9.0))
            parts.append(part(s, rng))
    return merge(parts)


def _sigil(radius, slot, depth=0.25):
    """Antiga Alexandria's crescent-and-star as a thin relief in the XY plane (faces +Z)."""
    t = np.linspace(0, 2 * math.pi, 40, endpoint=False)
    outer = np.stack([radius * np.cos(t), radius * np.sin(t)], 1)
    inner_c = np.array([radius * 0.38, 0.0])
    keep = np.linalg.norm(outer - inner_c, axis=1) > radius * 0.78
    pts = []
    for a in np.linspace(0.55 * math.pi, 1.45 * math.pi, 24):
        pts.append([radius * math.cos(a), radius * math.sin(a)])
    for a in np.linspace(1.35 * math.pi, 0.65 * math.pi, 24):
        pts.append([inner_c[0] * 0.2 + radius * 0.78 * math.cos(a) * 0.95 - 0.2, radius * 0.78 * math.sin(a)])
    crescent = pm.extrude(np.asarray(pts), depth, bevel=0.06, bevel_segments=1, slot=slot)
    star = []
    for k in range(10):
        a = math.pi / 2 + k * math.pi / 5
        r = radius * (0.42 if k % 2 == 0 else 0.17)
        star.append([radius * 0.35 + r * math.cos(a), r * math.sin(a)])
    star_m = pm.extrude(np.asarray(star), depth, bevel=0.05, bevel_segments=1, slot=slot)
    return merge([crescent, star_m])


CUTLASS = {"blade": 62.0, "w0": 3.8, "w1": 4.4, "spine": 0.6, "curve": 4.5, "clip": 9.0, "grip": 10.5, "shell": 9.0,
           "bow": True}


@piece("cutlass", CUTLASS, {"blade": "Metal_SteelBare", "grip": "Leather_Oiled", "fittings": "Metal_Brass"},
       "WP-07 cutlass: a broad curved single-edged blade with a clipped point, shell guard and knuckle bow (78 cm)")
def cutlass(p, roles, rng):
    g = p["grip"]
    parts = []
    b = blade(p["blade"], p["w0"], p["w1"], p["spine"], 5.0, slot=roles["blade"], single_edge=True, curve=p["curve"],
              clip=p["clip"])
    b.translate((0.4, 0.0, g / 2.0 + 0.8))
    parts.append(part(b, rng))
    shell = pm.lathe([[0.0, -0.4], [p["shell"] / 2, -0.4], [p["shell"] / 2 + 0.3, 0.2], [p["shell"] / 2 - 0.5, 1.0], [0.0, 1.2]],
                     28, slot=roles["fittings"], modulate=lambda tt, zz, rr: 1.0 + 0.12 * np.cos(tt) - 0.25 * (np.cos(tt) > 0.7))
    shell.positions[:, 0] *= 0.9
    shell.translate((-0.8, 0.0, g / 2.0))
    parts.append(part(shell, rng))
    parts.append(part(grip(g, 1.35, roles["grip"], ridges=8), rng))
    if p["bow"]:
        bow = [[-2.5, 0.0, g / 2.0 + 0.3], [-4.0, 0.0, g / 2.0 - 2.0], [-4.2, 0.0, -g / 2.0 + 2.0], [-2.0, 0.0, -g / 2.0 - 0.6], [0.0, 0.0, -g / 2.0 - 1.0]]
        parts.append(part(tube(bow, 0.45, roles["fittings"], sides=7, samples=5), rng))
    cap = pm.lathe([[0, -1.6], [1.1, -1.4], [1.5, -0.6], [1.4, 0.0], [0, 0.0]], 12, slot=roles["fittings"])
    parts.append(part(cap.translate((0, 0, -g / 2.0)), rng))
    return merge(parts)


SABRE = {"blade": 76.0, "w0": 3.0, "w1": 2.4, "spine": 0.55, "curve": 3.5, "grip": 11.0}


@piece("basket_sabre", SABRE, {"blade": "Metal_SteelBare", "grip": "Leather_Oiled", "fittings": "Metal_SteelBare"},
       "WP-11 basket-hilt sabre: a long slender sabre inside a cage of swept bars (90 cm)")
def basket_sabre(p, roles, rng):
    g = p["grip"]
    parts = []
    b = blade(p["blade"], p["w0"], p["w1"], p["spine"], 10.0, slot=roles["blade"], single_edge=True, curve=p["curve"], clip=4.0)
    b.translate((0.3, 0.0, g / 2.0 + 0.8))
    parts.append(part(b, rng))
    parts.append(part(grip(g, 1.3, roles["grip"], ridges=10), rng))
    # The basket: bars from the guard ring sweeping round the knuckles to the pommel.
    ring_z = g / 2.0 + 0.5
    for k, a in enumerate(np.linspace(-1.1, 1.1, 6)):
        side = math.sin(a)
        pts = [[-2.0 * math.cos(a) + 0.3, 3.5 * side, ring_z], [-5.5 * math.cos(a), 6.0 * side, ring_z - 3.0],
               [-6.0 * math.cos(a), 5.5 * side, -g / 2.0 + 2.5], [-2.0, 1.5 * side, -g / 2.0 - 0.8]]
        parts.append(part(tube(pts, 0.32, roles["fittings"], sides=6, samples=5), rng))
    disc = pm.lathe([[0, -0.3], [3.5, -0.3], [3.6, 0.2], [0, 0.4]], 20, slot=roles["fittings"])
    disc.positions[:, 0] -= 1.2
    parts.append(part(disc.translate((0, 0, ring_z)), rng))
    pom = pm.lathe([[0, -2.0], [1.4, -1.6], [1.6, -0.6], [1.0, 0.0], [0, 0.0]], 12, slot=roles["fittings"])
    parts.append(part(pom.translate((0, 0, -g / 2.0)), rng))
    return merge(parts)


DAGGER = {"blade": 24.0, "w0": 3.5, "w1": 2.4, "thickness": 0.6, "point": 8.0, "curve": 0.0, "guard": 8.0, "grip": 9.5,
          "single_edge": False}


@piece("dagger", DAGGER, {"blade": "Metal_SteelBare", "grip": "Leather_Oiled", "fittings": "Metal_IronCast"},
       "WP-04 dagger, straight or curved: a 24 cm blade, short guard, wrapped grip, round pommel (34 cm)")
def dagger(p, roles, rng):
    g = p["grip"]
    parts = []
    b = blade(p["blade"], p["w0"], p["w1"], p["thickness"], p["point"], (p["blade"] * 0.6, 0.7, 0.12) if not p["single_edge"] else (0, 0, 0),
              slot=roles["blade"], single_edge=p["single_edge"], curve=p["curve"], clip=4.0 if p["single_edge"] else 0.0)
    b.translate((0.0, 0.0, g / 2.0 + 0.6))
    parts.append(part(b, rng))
    parts.append(part(cross_guard(p["guard"], 1.6, 1.0, roles["fittings"], g / 2.0 + 0.2, curl=0.6), rng))
    parts.append(part(grip(g, 1.2, roles["grip"], ridges=7), rng))
    pom = pm.lathe([[0, -1.7], [1.0, -1.5], [1.4, -0.8], [1.0, 0.0], [0, 0.0]], 12, slot=roles["fittings"])
    parts.append(part(pom.translate((0, 0, -g / 2.0)), rng))
    return merge(parts)


# ------------------------------------------------------------------------------ hafted

MACE = {"haft": 58.0, "haft_r": 1.5, "head_r": 5.5, "head_h": 11.0, "flanges": 7, "grip_z": 0.0}


@piece("flanged_mace", MACE, {"head": "Metal_SteelBare", "haft": "Wood_Walnut", "grip": "Leather_Oiled", "fittings": "Metal_Brass"},
       "WP-03 flanged mace: a lathed haft, a leather grip, seven pierced flanges and a top spike")
def flanged_mace(p, roles, rng):
    L = p["haft"]
    z_top = L * 0.78
    z_bot = -L * 0.22
    parts = []
    shaft = pm.lathe([[0, z_bot - 1.0], [p["haft_r"] * 1.15, z_bot - 0.8], [p["haft_r"], z_bot + 1.0],
                      [p["haft_r"] * 0.95, z_top - 2.0], [p["haft_r"] * 1.1, z_top], [0, z_top + 0.5]], 12, slot=roles["haft"])
    parts.append(part(shaft, rng))
    gr = grip(12.0, p["haft_r"] + 0.2, roles["grip"], ridges=10)
    parts.append(part(gr, rng))
    for z in (6.5, z_top - 3.0):
        band = pm.lathe([[p["haft_r"] - 0.1, z - 0.8], [p["haft_r"] + 0.35, z - 0.6], [p["haft_r"] + 0.35, z + 0.6], [p["haft_r"] - 0.1, z + 0.8]], 14, slot=roles["fittings"])
        parts.append(part(band, rng))
    zc = z_top + p["head_h"] / 2.0 - 1.0
    core = pm.lathe([[0, zc - p["head_h"] / 2 - 1.5], [2.2, zc - p["head_h"] / 2 - 1.0], [2.0, zc], [2.4, zc + p["head_h"] / 2],
                     [1.2, zc + p["head_h"] / 2 + 1.0], [0, zc + p["head_h"] / 2 + 1.2]], 14, slot=roles["head"])
    parts.append(part(core, rng))
    H = p["head_h"]
    R = p["head_r"]
    outline = [[1.0, -H / 2 - 0.5], [R * 0.75, -H / 2 + 0.5], [R, -H / 2 + 3.0], [R + 0.3, H / 2 - 2.0], [R * 0.7, H / 2 + 0.2], [1.0, H / 2 + 0.5]]
    for k in range(p["flanges"]):
        a = 2 * math.pi * k / p["flanges"]
        fl = pm.extrude(np.asarray(outline), 1.2, bevel=0.3, bevel_segments=2, slot=roles["head"])
        fl.translate((0, 0, -0.6))
        fl.rotate("x", 90.0)                     # outline now in the XZ plane, thickness along Y
        fl.rotate("z", math.degrees(a))
        fl.translate((0, 0, zc))
        parts.append(part(fl, rng))
    spike = pm.lathe([[0, 0], [1.4, 0], [1.0, 2.0], [0.0, 5.0]], 10, slot=roles["head"], crease_deg=40)
    parts.append(part(spike.translate((0, 0, zc + H / 2 + 0.8)), rng))
    knob = pm.lathe([[0, -2.5], [1.8, -2.0], [2.0, -1.0], [1.2, 0.0], [0, 0.0]], 12, slot=roles["fittings"])
    parts.append(part(knob.translate((0, 0, z_bot - 0.6)), rng))
    return merge(parts)


STAFF = {"length": 185.0, "grip_at": 0.42, "r0": 1.5, "r1": 1.3, "band_every": 30.0, "head": "cage", "crystal": 8.0,
         "ring_r": 13.0}


@piece("staff", STAFF, {"shaft": "Wood_Walnut", "iron": "Metal_IronCast", "crystal": "Glow_Rune", "bands": "Metal_Bronze"},
       "WP-05 staff: a lathed shaft with carved bands, crowned by a caged crystal, an eclipse ring or a lantern hook")
def staff(p, roles, rng):
    L = p["length"]
    z0 = -L * p["grip_at"]
    z1 = z0 + L - 22.0
    n = Noise(int(rng.integers(1 << 30)))
    zs = np.linspace(z0, z1, 60)
    r = p["r0"] + (p["r1"] - p["r0"]) * (zs - z0) / (z1 - z0)
    r = r * (1.0 + 0.04 * n.noise3(zs * 0.05, np.zeros_like(zs), np.zeros_like(zs)))
    prof = np.vstack([[0, z0 - 0.4], np.column_stack([r, zs]), [0, z1 + 0.4]])
    parts = [part(pm.lathe(prof, 12, slot=roles["shaft"], crease_deg=70.0), rng)]
    for z in np.arange(z0 + 15.0, z1 - 5.0, p["band_every"]):
        rb = np.interp(z, zs, r)
        band = pm.lathe([[rb - 0.1, z - 1.0], [rb + 0.3, z - 0.7], [rb + 0.3, z + 0.7], [rb - 0.1, z + 1.0]], 14, slot=roles["bands"])
        parts.append(part(band, rng))
    ferrule = pm.lathe([[0, z0 - 3.0], [1.0, z0 - 2.5], [1.7, z0], [1.6, z0 + 3.0], [0, z0 + 3.0]], 12, slot=roles["iron"])
    parts.append(part(ferrule, rng))
    top = z1
    collar = pm.lathe([[0, top - 3.0], [1.7, top - 3.0], [2.2, top - 1.0], [2.6, top + 1.0], [1.6, top + 2.0], [0, top + 2.0]], 14, slot=roles["iron"])
    parts.append(part(collar, rng))
    if p["head"] == "cage":
        c = p["crystal"]
        zc = top + 2.0 + c * 0.9
        crystal = pm.lathe([[0, zc - c], [c * 0.32, zc - c * 0.35], [c * 0.38, zc + c * 0.2], [0, zc + c]], 6, slot=roles["crystal"], crease_deg=20.0)
        parts.append(part(crystal, rng))
        for k in range(4):
            a = 2 * math.pi * k / 4 + 0.4
            pts = [[1.8 * math.cos(a), 1.8 * math.sin(a), top + 1.5], [5.5 * math.cos(a), 5.5 * math.sin(a), zc - c * 0.6],
                   [5.8 * math.cos(a + 0.5), 5.8 * math.sin(a + 0.5), zc + c * 0.3], [2.5 * math.cos(a + 1.0), 2.5 * math.sin(a + 1.0), zc + c + 3.5],
                   [0.6 * math.cos(a + 1.2), 0.6 * math.sin(a + 1.2), zc + c + 6.5]]
            parts.append(part(tube(pts, 0.42, roles["iron"], sides=6, samples=5, radius_scale=[1.0, 1.0, 0.9, 0.7, 0.35]), rng))
    elif p["head"] == "ring":
        R = p["ring_r"]
        zc = top + 2.0 + R
        t = np.linspace(0, 2 * math.pi, 64)
        ring = np.stack([R * np.cos(t) * 0.0 + R * np.sin(t), np.zeros_like(t), zc + R * np.cos(t)], 1)
        ring[:, 0] = R * np.sin(t)
        notched = 1.0 - 0.25 * (np.abs(np.sin(t * 6)) > 0.97)
        parts.append(part(tube(ring, 0.9, roles["iron"], sides=8, samples=1, closed=True, smooth=False, radius_scale=notched), rng))
        orb = pm.lathe([[0, -3.2], [2.2, -2.4], [3.2, 0.0], [2.2, 2.4], [0, 3.2]], 12, slot=roles["crystal"])
        parts.append(part(orb.translate((0, 0, zc)), rng))
        for a in (0.0, math.pi):
            spoke = [[0, 0, top + 2.0 + R * 0.2], [R * 0.0, 0, zc - 3.0]]
        parts.append(part(tube([[0, 0, top + 1.5], [0, 0, zc - R + 0.2]], 0.7, roles["iron"], sides=6, samples=1, smooth=False), rng))
    elif p["head"] == "lantern":
        hook = [[0, 0, top + 1.0], [0.0, 0.0, top + 8.0], [6.0, 0.0, top + 13.0], [12.0, 0.0, top + 10.0], [12.5, 0.0, top + 6.0]]
        parts.append(part(tube(hook, 0.55, roles["iron"], sides=7, samples=6), rng))
        lz = top + 6.0
        cage = pm.lathe([[0, lz - 13], [3.2, lz - 12.5], [3.6, lz - 10], [3.6, lz - 3.5], [2.0, lz - 1.0], [0.5, lz]], 8, slot=roles["iron"], crease_deg=30)
        glass = pm.lathe([[0, lz - 11.0], [3.0, lz - 10.5], [3.1, lz - 4.0], [0, lz - 3.5]], 16, slot=roles["crystal"])
        cage.positions[:, 0] += 12.5
        glass.positions[:, 0] += 12.5
        keep = np.abs(cage.positions[cage.faces].mean(1)[:, 2] - (lz - 7.0)) > 3.0
        parts.append(part(cage.subset(keep), rng))
        parts.append(part(glass, rng))
        for k in range(4):
            a = math.pi / 4 + k * math.pi / 2
            parts.append(part(tube([[12.5 + 3.4 * math.cos(a), 3.4 * math.sin(a), lz - 10.2], [12.5 + 3.4 * math.cos(a), 3.4 * math.sin(a), lz - 3.6]], 0.25, roles["iron"], sides=5, samples=1, smooth=False), rng))
    return merge(parts)


POLE = {"length": 210.0, "grip_at": 0.4, "r": 1.6, "head": "spear", "head_len": 32.0, "pennant": 60.0}


@piece("polearm", POLE, {"shaft": "Wood_Walnut", "head": "Metal_SteelBare", "iron": "Metal_IronCast", "pennant": "Cloth_Crimson",
                         "trim": "Metal_Gilt"},
       "WP-06 spear, bill or banner pole: a shaft with a leaf spear head, a halberd blade, or a swallow-tail pennant")
def polearm(p, roles, rng):
    L = p["length"]
    z0 = -L * p["grip_at"]
    z1 = z0 + L - p["head_len"]
    parts = [part(pm.lathe([[0, z0], [p["r"], z0 + 0.5], [p["r"] * 0.92, z1], [0, z1 + 0.3]], 12, slot=roles["shaft"]), rng)]
    butt = pm.lathe([[0, z0 - 4.0], [1.0, z0 - 3.5], [1.9, z0 + 0.5], [1.8, z0 + 4.0], [0, z0 + 4.0]], 12, slot=roles["iron"])
    parts.append(part(butt, rng))
    socket = pm.lathe([[0, z1 - 10.0], [p["r"] + 0.2, z1 - 10.0], [p["r"] + 0.5, z1 - 1.0], [1.3, z1 + 1.5], [0, z1 + 1.5]], 12, slot=roles["iron"])
    parts.append(part(socket, rng))
    if p["head"] in ("spear", "halberd"):
        hb = blade(p["head_len"], 5.5, 3.0, 1.1, p["head_len"] * 0.55, (p["head_len"] * 0.6, 0.8, 0.2), slot=roles["head"])
        parts.append(part(hb.translate((0, 0, z1 + 1.0)), rng))
    if p["head"] == "halberd":
        axe = pm.extrude(np.array([[0, -6], [10, -10], [15, -4], [15, 6], [10, 11], [0, 5]]), 1.0, bevel=0.3, slot=roles["head"])
        axe.translate((0, 0, -0.5))
        axe.rotate("x", 90.0)
        parts.append(part(axe.translate((1.0, 0.0, z1 - 2.0)), rng))
        spike = pm.lathe([[0, 0], [1.2, 0], [0.0, 9.0]], 8, slot=roles["head"])
        spike.rotate("y", -90.0)
        parts.append(part(spike.translate((-1.0, 0.0, z1 - 2.0)), rng))
    if p["head"] == "banner":
        finial = pm.lathe([[0, 0], [1.4, 0.5], [2.4, 3.0], [1.6, 6.0], [0, 9.0]], 12, slot=roles["trim"])
        parts.append(part(finial.translate((0, 0, z1 + 1.0)), rng))
        bar = tube([[0.0, -1.0, z1 - 4.0], [0.0, 0.0, z1 - 4.0], [p["pennant"] * 0.5, 0.0, z1 - 4.0]], 0.6, roles["iron"], sides=6, samples=1, smooth=False)
        parts.append(part(bar, rng))
        # Swallow-tail pennant hanging from the bar, gently waving (two-sided cloth).
        W, Hh = p["pennant"] * 0.5, p["pennant"]
        xs = np.linspace(0.0, W, 10)
        zs = np.linspace(0.0, -Hh, 14)
        gx, gz = np.meshgrid(xs, zs, indexing="ij")
        notch = np.where(gz < -Hh * 0.62, np.abs(gx - W / 2.0) / (W / 2.0), 1.0)
        tail = -Hh * 0.62 - (Hh * 0.38) * np.clip(notch, 0.0, 1.0)
        gz2 = np.maximum(gz, tail)
        wave = 1.6 * np.sin(gz2 * 0.12 + gx * 0.15) * smoothstep(0.0, 25.0, -gz2)
        pts = np.stack([gx, wave, gz2 + z1 - 4.5], 2)
        cloth = grid_surface(np.transpose(pts, (1, 0, 2)), slot=roles["pennant"], thickness=0.25)
        parts.append(part(cloth, rng))
        # A gilt crescent-and-star on both faces.
        for side in (-1, 1):
            s = _sigil(5.0, roles["trim"], depth=0.15)
            s.rotate("x", -90.0 * side)
            s.translate((W / 2.0, side * 0.3 + 1.6 * math.sin((-Hh * 0.3) * 0.12 + W / 2 * 0.15) * smoothstep(0, 25, Hh * 0.3), z1 - 4.5 - Hh * 0.3))
            parts.append(part(s, rng))
    return merge(parts)


# ------------------------------------------------------------------------------ firearms

PISTOL = {"barrel": 26.0, "bore_r": 1.2, "muzzle_r": 1.5, "stock_drop": 11.0, "cell": True, "bands": 3}


@piece("flintlock", PISTOL, {"stock": "Wood_Walnut", "barrel": "Metal_SteelBare", "brass": "Metal_Brass", "cell": "Glow_Aether"},
       "WP-08 aether flintlock: a curved walnut stock, round barrel with a muzzle swell, lock plate, brass bands and a glass cell")
def flintlock(p, roles, rng):
    """In the weapon frame the barrel runs along +Z (the muzzle is the business end); the grip
    hangs from the breech along -X and back (the hand holds it at the origin)."""
    B = p["barrel"]
    parts = []
    bz0 = 2.5
    barrel = pm.lathe([[0, bz0], [p["bore_r"] + 0.2, bz0], [p["bore_r"], bz0 + B * 0.6], [p["bore_r"] * 0.95, bz0 + B - 3.0],
                       [p["muzzle_r"], bz0 + B - 1.2], [p["muzzle_r"], bz0 + B], [p["bore_r"] * 0.6, bz0 + B], [0.0, bz0 + B - 0.6]],
                      14, slot=roles["barrel"])
    barrel.translate((3.6, 0.0, 0.0))
    parts.append(part(barrel, rng))
    # Fore-stock under the barrel, the butt curving down and back into the hand.
    path = np.array([[2.0, 0.0, bz0 + B * 0.7], [2.0, 0.0, bz0 + 4.0], [1.0, 0.0, bz0], [-1.5, 0.0, -1.0], [-4.5, 0.0, -5.0],
                     [-7.5, 0.0, -9.5]])
    path = pm.catmull_rom(path, 5)
    n = len(path)
    u = np.linspace(0, 1, n)
    sx = 1.1 + 0.6 * smoothstep(0.35, 0.6, u) + 0.9 * smoothstep(0.75, 1.0, u)
    sy = 1.2 + 0.5 * smoothstep(0.35, 0.6, u) + 0.8 * smoothstep(0.75, 1.0, u)
    stock = pm.loft(path, pm.superellipse(1.0, 1.0, 2.6, 16), scale=np.stack([sy, sx], 1), slot=roles["stock"], up=(1, 0, 0))
    parts.append(part(stock, rng))
    cap = pm.lathe([[0, -1.0], [2.0, -0.8], [2.4, 0.0], [0, 0.4]], 14, slot=roles["brass"])
    parts.append(part(place(cap, path[-1], path[-1] - path[-3], (1, 0, 0)), rng))
    lock = pm.bevel_box((3.2, 0.8, 9.0), 0.3, 2, slot=roles["barrel"], center=(2.4, 1.2, bz0 + 1.5))
    parts.append(part(lock, rng))
    hammer = tube([[3.0, 1.6, bz0 - 1.0], [5.0, 1.6, bz0 - 2.5], [6.2, 1.6, bz0 - 1.0]], 0.45, roles["barrel"], sides=6, samples=4)
    parts.append(part(hammer, rng))
    guard = tube([[1.2, 0.0, bz0 + 1.5], [-1.5, 0.0, bz0 + 2.0], [-2.4, 0.0, bz0 - 1.0], [-0.5, 0.0, bz0 - 3.5]], 0.28, roles["brass"], sides=6, samples=5)
    parts.append(part(guard, rng))
    for k in range(p["bands"]):
        z = bz0 + 6.0 + k * (B * 0.7 - 6.0) / max(p["bands"] - 1, 1)
        band = pm.lathe([[p["bore_r"] + 0.8, z - 0.5], [p["bore_r"] + 1.3, z - 0.35], [p["bore_r"] + 1.3, z + 0.35], [p["bore_r"] + 0.8, z + 0.5]], 12, slot=roles["brass"])
        band.translate((2.8, 0.0, 0.0))
        parts.append(part(band, rng))
    if p["cell"]:
        cell = pm.lathe([[0, -3.0], [1.1, -2.7], [1.25, 0.0], [1.1, 2.7], [0, 3.0]], 10, slot=roles["cell"])
        cell.translate((5.8, 0.0, bz0 + 7.0))
        parts.append(part(cell, rng))
        for z in (bz0 + 3.9, bz0 + 10.1):
            parts.append(part(pm.lathe([[0, -0.4], [1.5, -0.4], [1.5, 0.4], [0, 0.4]], 10, slot=roles["brass"]).translate((5.8, 0.0, z)), rng))
    return merge(parts)


MUSKET = {"barrel": 95.0, "stock": 45.0, "bell": 0.0, "bands": 3}


@piece("musket", MUSKET, {"stock": "Wood_Walnut", "barrel": "Metal_SteelBare", "brass": "Metal_Brass", "cell": "Glow_Aether"},
       "WP-09 long aether musket (135 cm) or, with a bell, WP-12 blunderbuss (75 cm)")
def musket(p, roles, rng):
    B = p["barrel"]
    S = p["stock"]
    parts = []
    bell = p["bell"]
    prof = [[0, 0], [1.6, 0], [1.4, B * 0.5], [1.3, B - 4.0]]
    if bell > 0:
        prof += [[bell * 0.6, B - 1.5], [bell, B], [bell - 0.5, B], [0.0, B - 1.0]]
    else:
        prof += [[1.7, B - 1.5], [1.7, B], [0.9, B], [0, B - 0.5]]
    barrel = pm.lathe(prof, 14, slot=roles["barrel"])
    parts.append(part(barrel.translate((2.6, 0.0, -2.0)), rng))
    path = pm.catmull_rom(np.array([[1.0, 0, B * 0.8], [1.0, 0.0, 8.0], [0.0, 0.0, -4.0], [-3.5, 0, -S * 0.5], [-7.5, 0.0, -S]]), 5)
    u = np.linspace(0, 1, len(path))
    sc = 1.5 + 0.4 * smoothstep(0.3, 0.45, u) + 2.6 * smoothstep(0.55, 1.0, u)
    sw = 1.5 + 0.2 * smoothstep(0.3, 0.45, u) + 0.9 * smoothstep(0.55, 1.0, u)
    stock = pm.loft(path, pm.superellipse(1.0, 1.0, 2.6, 16), scale=np.stack([sw, sc], 1), slot=roles["stock"], up=(1, 0, 0))
    parts.append(part(stock, rng))
    for k in range(p["bands"]):
        z = 12.0 + k * (B * 0.62) / max(p["bands"], 1)
        parts.append(part(pm.lathe([[2.4, z - 0.6], [3.0, z - 0.4], [3.0, z + 0.4], [2.4, z + 0.6]], 12, slot=roles["brass"]).translate((1.2, 0, 0)), rng))
    parts.append(part(pm.bevel_box((3.0, 0.8, 11.0), 0.3, 2, slot=roles["barrel"], center=(1.8, 1.5, 2.0)), rng))
    parts.append(part(tube([[1.0, 0, 3.0], [-2.0, 0, 3.5], [-3.0, 0, 0.0], [-1.0, 0, -3.0]], 0.3, roles["brass"], sides=6, samples=5), rng))
    cell = pm.lathe([[0, -3.5], [1.2, -3.0], [1.3, 0.0], [1.2, 3.0], [0, 3.5]], 10, slot=roles["cell"])
    parts.append(part(cell.translate((5.0, 0.0, 8.0)), rng))
    butt = pm.bevel_box((10.0, 4.0, 1.2), 0.4, 2, slot=roles["brass"], center=(0, 0, 0))
    parts.append(part(place(butt, path[-1] + (path[-1] - path[-2]) * 0.1, path[-1] - path[-2], (1, 0, 0)), rng))
    return merge(parts)


FLASK = {"bulb": 13.0, "neck": 9.0}


@piece("flask", FLASK, {"glass": "Glow_Aether", "brass": "Metal_Brass", "cork": "Wood_Walnut"},
       "WP-10 alchemist's flask: a glowing glass bulb in a brass cage, held by the neck")
def flask(p, roles, rng):
    R = p["bulb"] / 2.0
    zc = R + 3.0
    glass = pm.lathe([[0, zc - R], [R * 0.7, zc - R * 0.9], [R, zc - R * 0.2], [R * 0.9, zc + R * 0.5], [1.4, zc + R * 0.95],
                      [1.3, zc + R + 4.0], [0, zc + R + 4.0]], 20, slot=roles["glass"])
    glass.positions[:, 2] = -glass.positions[:, 2] + 5.0   # held by the neck: bulb hangs below the fist
    glass.faces = glass.faces[:, ::-1].copy()
    glass.compute_normals(50.0)
    parts = [part(glass, rng)]
    parts.append(part(pm.lathe([[1.0, -1.5], [2.0, -1.2], [2.1, 1.5], [1.0, 1.8]], 12, slot=roles["brass"]).translate((0, 0, 5.0 - R - 4.0 - 0.5 + R + 3.0 - zc + 0.0)), rng))
    for k in range(4):
        a = 2 * math.pi * k / 4
        pts = [[1.8 * math.cos(a), 1.8 * math.sin(a), 0.5], [R * 1.05 * math.cos(a), R * 1.05 * math.sin(a), 5.0 - zc + R * 0.3 - 1.0],
               [R * 0.95 * math.cos(a), R * 0.95 * math.sin(a), 5.0 - zc - R * 0.4], [0.3 * math.cos(a), 0.3 * math.sin(a), 5.0 - zc - R - 0.3]]
        parts.append(part(tube(pts, 0.3, roles["brass"], sides=5, samples=5), rng))
    cork = pm.lathe([[0, 0], [1.2, 0], [1.4, 2.5], [0, 2.7]], 10, slot=roles["cork"])
    parts.append(part(cork.translate((0, 0, 4.0)), rng))
    return merge(parts)


CLAWS = {"length": 23.0, "base_r": 1.3, "count": 3, "spread": 3.2, "curl": 8.0}


@piece("claws", CLAWS, {"claw": "Horn_Pale", "wrap": "Leather_Oiled"},
       "A-07 claws: three curved, tapering hooks from the knuckles (20-25 cm)")
def claws(p, roles, rng):
    parts = []
    for k in range(p["count"]):
        y = (k - (p["count"] - 1) / 2.0) * p["spread"]
        L = p["length"] * (1.0 - 0.12 * abs(k - (p["count"] - 1) / 2.0))
        ctrl = np.array([[0.0, y, 0.0], [1.0, y * 1.1, L * 0.35], [-p["curl"] * 0.35, y * 1.25, L * 0.75], [-p["curl"], y * 1.3, L]])
        path = pm.catmull_rom(ctrl, 8)
        u = np.linspace(0, 1, len(path))
        r = p["base_r"] * (1.0 - u) ** 0.8 + 0.08
        claw = pm.loft(path, pm.superellipse(1.0, 0.7, 2.0, 10), scale=np.stack([r * 0.8, r * 1.2], 1), slot=roles["claw"], up=(1, 0, 0))
        parts.append(part(claw, rng))
    wrap = pm.bevel_box((4.0, p["spread"] * p["count"] + 2.0, 3.0), 1.0, 2, slot=roles["wrap"], center=(0.5, 0, -0.5))
    parts.append(part(wrap, rng))
    return merge(parts)


# ------------------------------------------------------------------------------- shields

KITE = {"height": 90.0, "width": 52.0, "curve_r": 60.0, "thickness": 2.5, "rim": 1.5, "boss": True, "sigil": True,
        "grip_z": 8.0}


@piece("kite_shield", KITE, {"face": "Cloth_Crimson", "rim": "Metal_IronCast", "back": "Wood_Walnut", "sigil": "Metal_Gilt",
                             "straps": "Leather_Oiled", "boss": "Metal_SteelBare"},
       "SH-01 kite shield: 90 x 52 cm, curved round a 60 cm radius, iron rim, painted field with the crescent-and-star")
def kite_shield(p, roles, rng):
    H, W, R = p["height"], p["width"], p["curve_r"]
    # Outline in (y, z): a rounded top, straight-ish flanks, a point at the bottom.
    t = np.linspace(0.0, 1.0, 64)
    top_z = H * 0.42
    pts = []
    for a in np.linspace(math.pi, 0.0, 25):                       # top arc from left to right
        pts.append([W / 2 * math.cos(a), top_z + W * 0.12 * math.sin(a)])
    for s in np.linspace(0.0, 1.0, 22)[1:]:                       # right flank to the point
        y = W / 2 * (1.0 - s) ** 1.25 * (1.0 + 0.1 * math.sin(s * math.pi))
        pts.append([y, top_z - s * H * 0.92])
    for s in np.linspace(1.0, 0.0, 22)[1:-1]:
        y = -W / 2 * (1.0 - s) ** 1.25 * (1.0 + 0.1 * math.sin(s * math.pi))
        pts.append([y, top_z - s * H * 0.92])
    outline = np.asarray(pts)
    # Fill: a grid over the bounding box clipped to the outline, wrapped round the cylinder.
    ny, nz = 26, 44
    ys = np.linspace(-W / 2, W / 2, ny)
    zs = np.linspace(outline[:, 1].min(), outline[:, 1].max(), nz)
    face = _outline_plate(outline, R, p["thickness"], roles["face"], roles["back"])
    parts = [part(face, rng)]
    rim_pts = np.vstack([outline, outline[:1]])
    rim3 = np.stack([_bulge(rim_pts[:, 0], R) + 0.15, rim_pts[:, 0], rim_pts[:, 1]], 1)
    parts.append(part(tube(rim3, p["rim"] * 0.75, roles["rim"], sides=8, samples=2, closed=False, smooth=True), rng))
    if p["sigil"]:
        s = _sigil(11.0, roles["sigil"], depth=0.4)
        s.rotate("y", 90.0)
        s.rotate("x", 90.0)
        s.translate((_bulge(0.0, R) + 0.05, 0.0, 6.0))
        parts.append(part(s, rng))
    for k in range(10):
        a = k / 10.0
        idx = int(a * len(outline))
        y, z = outline[idx]
        parts.append(rivet((_bulge(y, R) + 0.6, y * 0.93, z * 0.96 + 1.0), (1, -y / R, 0), 0.6, roles["rim"]))
    # Back: two straps and a grip.
    for z in (p["grip_z"] + 12.0, p["grip_z"] - 4.0):
        strap = pm.bevel_box((1.5, 20.0, 4.0), 0.4, 2, slot=roles["straps"], center=(-p["thickness"] - 1.2, 0, z))
        parts.append(part(strap, rng))
    return merge(parts)


def _bulge(y, R):
    """X offset of a cylinder of radius R (axis along Z) at lateral position y (0 at the centre)."""
    return np.sqrt(np.maximum(R * R - np.asarray(y) ** 2, 0.0)) - R


def _outline_plate(outline, R, thickness, face_slot, back_slot):
    """A curved plate filling a closed (y, z) outline: front face (+X) on a cylinder of radius R,
    back face offset by thickness, side wall along the outline."""
    tris = pm.triangulate_polygon(outline)
    # Refine by inserting a grid: simple approach - subdivide triangles twice.
    verts = np.asarray(outline, np.float64)
    faces = tris
    for _ in range(3):
        verts, faces = _subdivide(verts, faces)
    y, z = verts[:, 0], verts[:, 1]
    front = np.stack([_bulge(y, R), y, z], 1)
    back = front - np.array([thickness, 0, 0])
    # CCW in (y, z) seen from +X faces +X: (b - a) x (c - a) along +X when the outline is CCW in (y, z).
    from ..mesh import Mesh
    f_mesh = Mesh(front, faces, slot=face_slot)
    fn, _ = f_mesh.face_normals()
    if (fn[:, 0] < 0).mean() > 0.5:
        faces = faces[:, ::-1]
        f_mesh = Mesh(front, faces, slot=face_slot)
    b_mesh = Mesh(back, faces[:, ::-1], slot=back_slot)
    n = len(outline)
    loop = np.arange(n)
    a = front[loop]
    b = back[loop]
    a = np.vstack([a, a[:1]])
    b = np.vstack([b, b[:1]])
    from .gear import _strip_faces
    wall = Mesh(np.concatenate([a, b]), _strip_faces(len(a)), slot=back_slot)
    wn, _ = wall.face_normals()
    centre = np.array([0.0, outline[:, 0].mean(), outline[:, 1].mean()])
    out = (wall.positions[wall.faces].mean(1) - centre)
    out[:, 0] = 0
    if np.mean(np.einsum("ij,ij->i", wn, out)) < 0:
        wall.faces = wall.faces[:, ::-1].copy()
    parts = []
    for m in (f_mesh, b_mesh, wall):
        m.uvs = np.stack([m.positions[:, 1], -m.positions[:, 2]], 1)
        m.remove_degenerate(1e-10)
        m.compute_normals(50.0)
        parts.append(m)
    return merge(parts)


def _subdivide(verts, faces):
    """Split every triangle in four (midpoints shared)."""
    edges = {}
    v = list(map(tuple, verts))
    out = []

    def mid(a, b):
        key = (min(a, b), max(a, b))
        if key not in edges:
            edges[key] = len(v)
            v.append(tuple((np.asarray(v[a]) + np.asarray(v[b])) / 2.0))
        return edges[key]
    for a, b, c in faces:
        ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
        out += [(a, ab, ca), (ab, b, bc), (ca, bc, c), (ab, bc, ca)]
    return np.asarray(v), np.asarray(out, np.int64)


BUCKLER = {"diameter": 36.0, "dome": 6.0, "boss": 10.0, "window": True}


@piece("buckler", BUCKLER, {"plate": "Metal_SteelBare", "rim": "Metal_Brass", "boss": "Metal_Gilt", "window": "Glow_Shrine",
                            "grip": "Leather_Oiled"},
       "SH-02 domed buckler: 36 cm, a 6 cm dome, rolled rim and a reliquary boss with a glowing window")
def buckler(p, roles, rng):
    R = p["diameter"] / 2.0
    D = p["dome"]
    rs = np.linspace(R, 0.0, 14)
    zs = D * (1.0 - (rs / R) ** 2) ** 0.8
    prof = np.column_stack([rs, zs])[::-1]
    prof = np.vstack([[R - 0.5, -0.3], prof[::-1]])[::-1]
    prof = np.column_stack([rs, zs])
    prof = np.vstack([[R - 0.4, -0.4], prof])
    dome = pm.lathe(prof[::-1][::-1][np.argsort(-prof[:, 0])][::-1] if False else np.vstack([[0, D], np.column_stack([rs, zs])[::-1][1:]])[::-1][::-1], 40, slot=roles["plate"])
    parts = []
    dome = pm.lathe(np.vstack([np.column_stack([rs[::-1], zs[::-1]])[::-1]]), 40, slot=roles["plate"])
    # lathe wants bottom to top: from the rim (r = R, z = 0) up to the pole (r = 0, z = D).
    dome = pm.lathe(np.column_stack([rs, zs]), 40, slot=roles["plate"])
    parts.append(part(dome, rng))
    t = np.linspace(0, 2 * math.pi, 73)
    rim = np.stack([R * np.cos(t), R * np.sin(t), np.full_like(t, 0.0)], 1)
    parts.append(part(tube(rim, 0.9, roles["rim"], sides=8, samples=1, closed=True, smooth=False), rng))
    b = p["boss"] / 2.0
    boss = pm.lathe([[b, D - 1.5], [b, D - 0.2], [b * 0.85, D + 1.8], [b * 0.55, D + 3.0], [0, D + 3.2]], 24, slot=roles["boss"])
    parts.append(part(boss, rng))
    if p["window"]:
        win = pm.lathe([[1.8, 0.0], [1.6, 0.3], [0.0, 0.35]], 16, slot=roles["window"])
        win.translate((0, 0, D + 3.05))
        parts.append(part(win, rng))
    for k in range(8):
        a = 2 * math.pi * k / 8
        r = R * 0.72
        z = D * (1.0 - (r / R) ** 2) ** 0.8
        parts.append(rivet((r * math.cos(a), r * math.sin(a), z + 0.1), (math.cos(a) * 0.4, math.sin(a) * 0.4, 1.0), 0.6, roles["rim"]))
    grip_bar = tube([[-1.0, -5.0, -0.2], [-1.0, -5.0, -3.5], [-1.0, 5.0, -3.5], [-1.0, 5.0, -0.2]], 1.1, roles["grip"], sides=8, samples=3)
    parts.append(part(grip_bar, rng))
    m = merge(parts)
    m.rotate("y", 90.0)          # dome faces +X; the grip is behind it
    return m
