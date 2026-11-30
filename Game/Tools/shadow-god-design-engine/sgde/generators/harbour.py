"""kind "harbour_prop": Galeport's harbour kit (airships review section 8).

`params.prop` picks the piece; every piece takes its sizes from the brief by default and any key
can be overridden:
    mooring_mast   14 m turned iron column on a stone plinth, ladder cage, rotating head with a
                   0.9 m mooring cone, 6 m boom, teal beacon in a brass cage, winch drum at the foot
    cargo_crane    slewing jib crane: 7 m post, 9 m jib at 35 degrees, counterweight, winch, cab with a
                   copper roof, brass slewing ring, chain and hook block
    gangway        brow 1.2 m wide, 6-10 m long, 1 m rails with stanchions every 1.2 m, pivot drum and
                   wheels
    cargo_net      a slung net of crates and barrels (1.6 / 2.0 / 2.4 m) with its hook ring
    cell_rack      shore aether cell rack 3.0 x 0.9 x 2.2 m with six cells, hazard bands, sight-gauge
                   and a copper bus pipe
    fuel_line      aether fuel station: hose reel on its stand, standpipe with a valve wheel, a hose
                   (canvas over copper bands) with clamps
    lamp_post      4.2 m harbour aether lamp on a granite base, or the hanging bracket variant

Frame: centimetres, Unreal axes. Each piece keeps its natural origin at ground level (z = 0 is
the bottom of the mesh): the mast's and the lamp's column axis, the crane's slewing axis, the
gangway's pier end, the net's hook ring, the rack's and the fuel station's centre, the hanging
lamp's wall plate. The mast's cone faces +X. Vertex colours as the kit material reads them: R ambient occlusion, G edge wear,
B per-part variation, A ground dirt. extras.sockets lists attachment points (the mast's cone,
the crane's hook and slewing axis, the gangway's ends, light positions).
"""
import math

import numpy as np

from ..mesh import merge, smoothstep
from ..noise import Noise
from . import Asset, generator
from . import airship_kit as kit
from . import airship_parts as ap

SLOTS = {
    "stone": "Stone_GraniteTrim",
    "iron": "Metal_IronCast",
    "brass": "Metal_Brass",
    "copper": "Metal_Copper",
    "wood": "Wood_Weathered",
    "deck": "Wood_DeckTeak",
    "rail": "Wood_HoneyOak",
    "roof": "Copper_Verdigris",
    "glow": "Glow_Aether",
    "lamp": "Glow_Candle",
    "rope": "Rope_Hemp",
    "canvas": "Cloth_Canvas",
    "hazard": "Cloth_Teal",
    "paint": "Plaster_Whitewash",
}

DEFAULTS = {
    "prop": "mooring_mast",
    "slots": {},
    "mooring_mast": {"height": 1400, "base": 160, "column": [45, 30], "cone_z": 1300, "cone_diameter": 90, "boom": 600, "beacon": 45,
                     "winch": 90, "ladder_width": 70},
    "cargo_crane": {"post": 700, "jib": 900, "jib_deg": 35, "counterweight": [150, 100, 120], "drum": 80, "hook": 40, "ring": 120,
                    "chain": 2.0, "drop": 380},
    "gangway": {"length": 800, "width": 120, "rail": 100, "stanchion": 120, "drum": 50, "wheel": 30},
    "cargo_net": {"diameter": 200},
    "cell_rack": {"size": [300, 90, 220], "cells": 6, "cell": [45, 160]},
    "fuel_line": {"reel": 140, "reel_stand": 110, "standpipe": 110, "valve": 40, "hose": 15, "hose_length": 900, "clamp_every": 150},
    "lamp_post": {"height": 420, "base": 50, "post": [14, 10], "globe": 45, "cap": 50, "variant": "post", "bracket": 120, "lantern": 35},
    "nanite": True,
}


def _slots(params):
    s = dict(SLOTS)
    s.update(params.get("slots") or {})
    return s


def _finish(mesh, seed, ao_radius, dirt=60.0):
    """Sit the prop on z = 0 (its origin stays on its natural axis) and bake the vertex colours."""
    lo, hi = mesh.bounds()
    mesh.translate((0.0, 0.0, -lo[2]))
    ap.bake_colors(mesh, seed, ao_small=min(25.0, ao_radius * 0.3), ao_large=ao_radius, large_samples=300000)
    n = Noise(seed + 5).fbm3(mesh.positions, 1.0 / 40.0, 3)
    ground = 1.0 - smoothstep(0.0, dirt, mesh.positions[:, 2] + 0.3 * dirt * n)
    mesh.colors[:, 3] = np.clip(np.maximum(mesh.colors[:, 3] * 0.6, ground * (0.7 + 0.3 * n)), 0.0, 1.0)
    return mesh, -np.array([0.0, 0.0, lo[2]])


def _ladder_cage(x, y, z0, z1, width, slot, facing=(1.0, 0.0, 0.0)):
    """A vertical ladder with a safety cage of hoops every 90 cm (from 250 cm up)."""
    f = np.asarray(facing, np.float64)
    side = np.cross([0.0, 0.0, 1.0], f)
    base = np.array([x, y, 0.0])
    rails = [np.stack([base + side * s * width / 2 + [0, 0, z0], base + side * s * width / 2 + [0, 0, z1]]) for s in (-1, 1)]
    parts = [ap.tubes(np.stack([ap.resample(r, 3) for r in rails]), 2.8, 6, slot=slot)]
    rungs = [np.stack([base - side * width / 2 + [0, 0, z], base + side * width / 2 + [0, 0, z]]) for z in np.arange(z0 + 30, z1, 30)]
    parts.append(ap.tubes(np.stack([ap.resample(r, 2) for r in rungs]), 1.6, 6, slot=slot))
    hoops = []
    t = np.linspace(-0.5 * np.pi, 0.5 * np.pi, 13)
    for z in np.arange(z0 + 250, z1, 90):
        arc = base[None] + side[None] * (np.sin(t)[:, None] * width * 0.55) + f[None] * (np.cos(t)[:, None] * width * 0.7) + [0, 0, z]
        hoops.append(arc)
    if hoops:
        parts.append(ap.tubes(np.stack(hoops), 1.8, 6, slot=slot))
        straps = []
        for k in (-0.6, 0.0, 0.6):
            p0 = base + side * math.sin(k * 1.4) * width * 0.55 + f * math.cos(k * 1.4) * width * 0.7
            straps.append(np.stack([p0 + [0, 0, z0 + 250], p0 + [0, 0, z1]]))
        parts.append(ap.tubes(np.stack([ap.resample(s_, 3) for s_ in straps]), 1.5, 4, slot=slot))
    return merge(parts)


# ------------------------------------------------------------------------------- the pieces

def mooring_mast(p, S, rng):
    h = float(p["height"])
    b = float(p["base"])
    r0, r1 = (float(v) / 2.0 for v in p["column"])
    zc = float(p["cone_z"])
    parts = [ap.bevel_slabs([[0, 0, 40.0]], [b, b, 80.0], None, 4.0, S["stone"], rng),
             ap.bevel_slabs([[0, 0, 95.0]], [b * 0.78, b * 0.78, 30.0], None, 3.0, S["stone"], rng)]
    # Iron foot with bolts.
    parts.append(ap.lathe([[0, 110], [r0 * 2.2, 110], [r0 * 2.2, 122], [r0 * 1.5, 140], [r0 * 1.2, 175], [0, 175]], 24, slot=S["iron"]))
    bolt = ap.lathe([[0, 0], [3.0, 0], [3.0, 3], [2.0, 5], [0, 5]], 6, slot=S["iron"])
    parts.append(ap.instance(bolt, np.stack([ap.matrix((math.cos(a) * r0 * 1.9, math.sin(a) * r0 * 1.9, 122.0)) for a in np.linspace(0, 2 * np.pi, 8, endpoint=False)])))
    # Turned column with collars.
    zs = np.linspace(175.0, zc - 60.0, 12)
    rs = r0 + (r1 - r0) * (zs - zs[0]) / (zs[-1] - zs[0])
    parts.append(ap.lathe(np.vstack([[[0, 175]], np.stack([rs, zs], 1), [[0, zs[-1]]]]), 24, slot=S["iron"]))
    for z in np.linspace(400.0, zc - 120.0, 4):
        rz = float(np.interp(z, zs, rs))
        parts.append(ap.lathe([[rz - 1, z - 8], [rz + 5, z - 8], [rz + 6, z], [rz + 5, z + 8], [rz - 1, z + 8]], 24, slot=S["brass"]))
    # Ladder cage on the back (-X).
    parts.append(_ladder_cage(-(r0 + 40.0), 0.0, 120.0, zc - 70.0, float(p["ladder_width"]), S["iron"], facing=(-1.0, 0.0, 0.0)))
    # Rotating head: a drum with a platform ring and a rail.
    head = ap.lathe([[0, zc - 70], [r1 * 1.8, zc - 70], [r1 * 2.2, zc - 50], [r1 * 2.2, zc + 50], [r1 * 1.6, zc + 70], [0, zc + 70]], 24, slot=S["iron"])
    parts.append(head)
    parts.append(ap.lathe([[r1 * 2.2 - 2, zc - 60], [r1 * 2.2 + 4, zc - 60], [r1 * 2.2 + 4, zc - 48], [r1 * 2.2 - 2, zc - 48]], 32, slot=S["brass"]))
    plat = ap.lathe([[0, zc - 80], [120, zc - 80], [120, zc - 70], [0, zc - 70]], 32, slot=S["deck"])
    parts.append(plat)
    t = np.linspace(0, 2 * np.pi, 33)
    rail = np.stack([np.cos(t) * 118, np.sin(t) * 118, np.full(33, zc + 30)], 1)
    parts.append(ap.tube(rail, 2.5, 6, slot=S["iron"]))
    posts = [np.stack([[math.cos(a) * 118, math.sin(a) * 118, zc - 70], [math.cos(a) * 118, math.sin(a) * 118, zc + 30]])
             for a in np.linspace(0, 2 * np.pi, 12, endpoint=False) if abs(math.cos(a) + 1) > 0.2]
    parts.append(ap.tubes(np.stack([ap.resample(q, 2) for q in posts]), 2.0, 6, slot=S["iron"]))
    # Mooring cone facing +X.
    cd = float(p["cone_diameter"])
    cone = ap.lathe([[r1 * 1.2, 0], [r1 * 1.3, 20], [cd / 2.0 * 0.45, 80], [cd / 2.0, 140], [cd / 2.0 + 6, 146], [cd / 2.0 - 4, 150],
                     [cd / 2.0 * 0.4, 110], [0, 100]], 32, slot=S["brass"])
    cone.transform(ap.matrix((r1 * 1.8, 0, zc), ap.z_to([1.0, 0.0, 0.0])))
    parts.append(cone)
    cone_tip = np.array([r1 * 1.8 + 150.0, 0.0, zc])
    # Boom arm out the other side (-Y), an I-beam with a stay and a hanging block.
    boom_end = np.array([0.0, -float(p["boom"]), zc + 40.0])
    parts.append(kit.outrigger(np.array([0.0, -r1 * 2.0, zc + 30.0]), boom_end, 24.0, S["iron"], S["brass"]))
    parts.append(ap.tube(ap.catenary(np.array([0.0, 0.0, h - 60.0]), boom_end + [0, 0, 10], 0.005, 8), 1.8, 6, slot=S["rope"]))
    parts.append(ap.tube(np.stack([boom_end, boom_end - [0, 0, 300]]), 1.6, 6, slot=S["rope"]))
    parts.append(ap.lathe([[0, -16], [10, -14], [10, 14], [0, 16]], 10, slot=S["iron"]).translate(boom_end - [0, 0, 310]))
    # Top: mast cap and beacon in a brass cage.
    parts.append(ap.lathe([[0, zc + 70], [r1 * 1.1, zc + 70], [r1 * 0.9, h - 70], [r1 * 1.6, h - 64], [r1 * 1.6, h - 56], [0, h - 56]], 16, slot=S["iron"]))
    g = float(p["beacon"]) / 2.0
    parts.append(ap.lathe([[0, h - 58], [g * 0.9, h - 50], [g, h - 58 + g], [g * 0.9, h - 66 + 2 * g], [0, h - 58 + 2 * g]], 20, slot=S["glow"]))
    bars = [np.stack([[math.cos(a) * g * 1.1, math.sin(a) * g * 1.1, h - 60], [math.cos(a) * g * 1.15, math.sin(a) * g * 1.15, h - 58 + g],
                      [math.cos(a) * g * 0.6, math.sin(a) * g * 0.6, h - 52 + 2 * g]]) for a in np.linspace(0, 2 * np.pi, 4, endpoint=False)]
    parts.append(ap.tubes(np.stack(bars), 1.6, 6, slot=S["brass"]))
    parts.append(ap.lathe([[0, h - 54 + 2 * g], [g * 0.8, h - 54 + 2 * g], [0, h - 40 + 2 * g]], 16, slot=S["brass"]))
    # Winch drum at the foot (+Y side).
    wd = float(p["winch"])
    drum = ap.lathe([[0, -50], [wd / 2 + 8, -50], [wd / 2 + 8, -44], [wd / 2, -40], [wd / 2, 40], [wd / 2 + 8, 44], [wd / 2 + 8, 50], [0, 50]], 24, slot=S["iron"])
    drum.transform(ap.matrix((0.0, b * 0.5 + 70.0, 30.0 + wd / 2), ap.z_to([0, 0, 1.0]) @ ap.rot("x", 90)))
    parts.append(drum)
    parts.append(ap.boxes([[-55, b * 0.5 + 70, 50], [55, b * 0.5 + 70, 50]], [10.0, 60.0, 100.0 + wd * 0.3], None, S["iron"]))
    coil_t = np.linspace(0, 10 * np.pi, 120)
    coil = np.stack([np.linspace(-38, 38, 120), b * 0.5 + 70 + np.cos(coil_t) * (wd / 2 + 2.5), 30.0 + wd / 2 + np.sin(coil_t) * (wd / 2 + 2.5)], 1)
    parts.append(ap.tube(coil, 2.2, 6, slot=S["rope"]))
    sockets = [{"name": "cone", "type": "mooring", "position_cm": cone_tip.round(2).tolist(), "rotation_deg": [0, 0, 0],
                "note": "the envelope nose bridle (3 lines) runs from here to the ship's bridle socket"},
               {"name": "beacon", "type": "light", "position_cm": [0.0, 0.0, round(h - 58 + g, 2)], "rotation_deg": [0, 0, 0], "colour": "aether"},
               {"name": "head_yaw", "type": "pivot", "position_cm": [0.0, 0.0, zc], "rotation_deg": [0, 0, 0], "axis": "Z"},
               {"name": "boom_hook", "type": "attach", "position_cm": (boom_end - [0, 0, 330]).round(2).tolist(), "rotation_deg": [0, 0, 0]}]
    return merge(parts), sockets, "convex"


def cargo_crane(p, S, rng):
    post_h = float(p["post"])
    jib = float(p["jib"])
    ang = math.radians(float(p["jib_deg"]))
    parts = [ap.bevel_slabs([[0, 0, 25]], [220, 220, 50], None, 3.0, S["stone"], rng)]
    # Slewing ring (brass) and the post: a riveted iron box column.
    ring_r = float(p["ring"]) / 2.0
    parts.append(ap.lathe([[0, 50], [ring_r, 50], [ring_r, 62], [ring_r - 6, 70], [0, 70]], 32, slot=S["brass"]))
    parts.append(ap.bevel_slabs([[0, 0, 70 + post_h / 2]], [70.0, 70.0, post_h], None, 3.0, S["iron"], rng))
    dome = ap.lathe([[0, 0], [1.4, 0], [1.1, 0.8], [0, 1.1]], 6, slot=S["iron"])
    mats = []
    for z in np.arange(110.0, 70 + post_h - 20, 18.0):
        for k in range(4):
            a = k * math.pi / 2
            d = np.array([math.cos(a), math.sin(a), 0.0])
            for s_ in (-25.0, 25.0):
                tang = np.cross([0, 0, 1.0], d)
                mats.append(ap.matrix(d * 35.0 + tang * s_ + [0, 0, z], ap.z_to(d)))
    parts.append(ap.instance(dome, np.stack(mats)))
    top = np.array([0.0, 0.0, 70 + post_h])
    # Cab on the post at 2.2 m with a copper roof.
    cab_z = 220.0
    parts.append(ap.bevel_slabs([[-60, 0, cab_z + 100]], [160.0, 150.0, 200.0], None, 4.0, S["wood"], rng))
    roof = ap.lathe([[0, 0], [120, 0], [110, 10], [0, 50]], 4, slot=S["roof"])
    roof.transform(ap.matrix((-60, 0, cab_z + 200), ap.rot("z", 45), [0.75, 0.7, 1.0]))
    parts.append(roof)
    for y in (-76.0, 76.0):
        parts.append(ap.boxes([[-60, y, cab_z + 130]], [70.0, 2.0, 60.0], None, S["lamp"]))
    # Jib: two lattice chords from the post foot region up and out along +X.
    heel = np.array([30.0, 0.0, 260.0])
    tip = heel + np.array([math.cos(ang), 0.0, math.sin(ang)]) * jib
    chords = []
    for y in (-28.0, 28.0):
        for dz in (-22.0, 22.0):
            chords.append(np.stack([heel + [0, y, dz], tip + [0, y * 0.4, dz * 0.4]]))
    parts.append(ap.tubes(np.stack([ap.resample(c, 6) for c in chords]), 4.0, 6, slot=S["iron"]))
    lace = []
    n = 14
    for i in range(n):
        f0, f1 = i / n, (i + 1) / n
        for y in (-28.0, 28.0):
            a = heel + (tip - heel) * f0 + [0, y * (1 - 0.6 * f0), 22 * (1 - 0.6 * f0) * (1 if i % 2 else -1)]
            b = heel + (tip - heel) * f1 + [0, y * (1 - 0.6 * f1), 22 * (1 - 0.6 * f1) * (-1 if i % 2 else 1)]
            lace.append(np.stack([a, b]))
    parts.append(ap.tubes(np.stack([ap.resample(l_, 2) for l_ in lace]), 2.2, 4, slot=S["iron"]))
    # Stays from the post top to the jib tip, and a backstay to the counterweight.
    cw = [float(v) for v in p["counterweight"]]
    cw_c = np.array([-190.0, 0.0, 260.0 + cw[2] / 2])
    parts.append(ap.bevel_slabs([cw_c], cw, None, 4.0, S["stone"], rng))
    parts.append(ap.boxes([[-110, 0, 250]], [190.0, 40.0, 20.0], None, S["iron"]))
    for end in (tip, cw_c + [0, 0, cw[2] / 2]):
        parts.append(ap.tube(ap.catenary(top, end, 0.004, 10), 2.2, 6, slot=S["iron"]))
    parts.append(ap.lathe([[0, 0], [24, 0], [24, 10], [0, 30]], 12, slot=S["iron"]).translate(top))
    # Winch drum on the post side.
    wd = float(p["drum"])
    drum = ap.lathe([[0, -40], [wd / 2 + 6, -40], [wd / 2, -34], [wd / 2, 34], [wd / 2 + 6, 40], [0, 40]], 20, slot=S["iron"])
    drum.transform(ap.matrix((80, 0, 140), ap.rot("x", 90)))
    parts.append(drum)
    # Sheave at the tip, the chain and the hook block.
    sheave = ap.lathe([[0, -6], [22, -6], [22, 6], [0, 6]], 16, slot=S["brass"])
    parts.append(sheave.transform(ap.matrix(tip, ap.rot("x", 90))))
    drop = float(p["drop"])
    links = []
    link_len = 9.0
    k = int(drop / link_len)
    t_ = np.linspace(0, 2 * np.pi, 10, endpoint=False)
    link = ap.sweep(np.stack([np.zeros(10), np.cos(t_) * 2.6, np.sin(t_) * 4.5], 1)[None], ap.circle_profile(float(p["chain"]) * 0.5, 5),
                    slot=S["iron"], closed_path=True, caps=False)
    for i in range(k):
        rot = ap.rot("z", 90.0 * (i % 2))
        links.append(ap.matrix(tip - [0, 0, 24 + i * link_len * 0.82], rot))
    parts.append(ap.instance(link, np.stack(links)))
    hook_z = tip[2] - 24 - k * link_len * 0.82
    hb = float(p["hook"])
    parts.append(ap.bevel_slabs([[tip[0], 0, hook_z - hb * 0.5]], [hb * 0.5, hb * 0.35, hb], None, 3.0, S["iron"], rng))
    ht = np.linspace(0.2 * np.pi, 1.7 * np.pi, 16)
    hook = np.stack([np.full(16, tip[0]) + np.cos(ht) * hb * 0.35, np.zeros(16), hook_z - hb * 1.2 - np.sin(ht) * hb * 0.35], 1)
    parts.append(ap.tube(hook, 3.5, 8, slot=S["iron"], scale=np.linspace(1.0, 0.5, 16)))
    sockets = [{"name": "slew", "type": "pivot", "position_cm": [0.0, 0.0, 70.0], "rotation_deg": [0, 0, 0], "axis": "Z"},
               {"name": "hook", "type": "attach", "position_cm": [round(float(tip[0]), 2), 0.0, round(float(hook_z - hb * 1.5), 2)], "rotation_deg": [0, 0, 0]}]
    return merge(parts), sockets, "convex"


def gangway(p, S, rng):
    ln, w = float(p["length"]), float(p["width"])
    rail_h = float(p["rail"])
    slope = math.radians(8.0)
    d = np.array([math.cos(slope), 0.0, -math.sin(slope)])
    p0 = np.array([0.0, 0.0, 60.0])
    p1 = p0 + d * ln
    parts = []
    # Stringers and treads (planks across with cleats).
    for y in (-w / 2.0, w / 2.0):
        parts.append(ap.sweep(ap.resample(np.stack([p0 + [0, y, 0], p1 + [0, y, 0]]), 6)[None], ap.rect_profile(8.0, 24.0, 1.0), slot=S["rail"], flat=True))
    n = int(ln / 22.0)
    centres = [p0 + d * ln * (i + 0.5) / n + [0, 0, 10.0] for i in range(n)]
    rot = ap.frame(d)
    parts.append(ap.bevel_slabs(centres, [20.0, w - 8.0, 4.0], [rot] * n, 0.8, S["deck"], rng))
    cleats = [p0 + d * ln * (i + 0.5) / n * 1.0 + [0, 0, 13.5] for i in range(0, n, 2)]
    parts.append(ap.boxes(cleats, [4.0, w - 20.0, 3.0], [rot] * len(cleats), S["rail"]))
    # Rails and stanchions every 1.2 m.
    k = int(ln / float(p["stanchion"])) + 1
    for y in (-w / 2.0, w / 2.0):
        posts = [p0 + d * ln * i / (k - 1) + [0, y, 12.0] for i in range(k)]
        parts.append(ap.tubes(np.stack([ap.resample(np.stack([q, q + [0, 0, rail_h]]), 2) for q in posts]), 2.6, 8, slot=S["brass"]))
        parts.append(ap.tube(np.stack([posts[0] + [0, 0, rail_h], posts[-1] + [0, 0, rail_h]]), 3.0, 8, slot=S["brass"]))
        parts.append(ap.tube(ap.catenary(posts[0] + [0, 0, rail_h * 0.5], posts[-1] + [0, 0, rail_h * 0.5], 0.01, 12), 1.2, 6, slot=S["rope"]))
    # Pivot drum at the pier end and wheels at the ship end.
    dd = float(p["drum"])
    drum = ap.lathe([[0, -w / 2 - 10], [dd / 2, -w / 2 - 10], [dd / 2, w / 2 + 10], [0, w / 2 + 10]], 20, slot=S["iron"])
    parts.append(drum.transform(ap.matrix(p0 - [0, 0, 20.0], ap.rot("x", 90))))
    parts.append(ap.boxes([p0 - [0, w / 2 + 16, 40], p0 + [0, w / 2 + 16, -40]], [40.0, 10.0, 80.0], None, S["iron"]))
    wr = float(p["wheel"]) / 2.0
    wheel = ap.lathe([[0, -5], [wr, -5], [wr, 5], [0, 5]], 16, slot=S["iron"])
    for y in (-w / 2 - 8, w / 2 + 8):
        parts.append(wheel.copy().transform(ap.matrix(p1 + [0, y, -wr - 4.0], ap.rot("x", 90))))
    mesh = merge(parts)
    sockets = [{"name": "pier_end", "type": "pivot", "position_cm": (p0 - [0, 0, 20]).round(2).tolist(), "rotation_deg": [0, 0, 0], "axis": "Y"},
               {"name": "ship_end", "type": "attach", "position_cm": (p1 + [0, 0, 14.0]).round(2).tolist(), "rotation_deg": [0, 0, 0]}]
    return mesh, sockets, "complex"


def cargo_net_prop(p, S, rng):
    d = float(p["diameter"])
    mesh = kit.cargo_net(d, S["rope"], S["wood"], S["iron"], rng, hook_height=d * 0.35)
    mesh.translate([0, 0, -mesh.bounds()[0][2]])
    top = float(mesh.bounds()[1][2])
    return mesh, [{"name": "hook_ring", "type": "attach", "position_cm": [0.0, 0.0, round(top - 6.0, 2)], "rotation_deg": [0, 0, 0]}], "simple"


def cell_rack(p, S, rng):
    sx, sy, sz = (float(v) for v in p["size"])
    n = int(p["cells"])
    cd, ch = (float(v) for v in p["cell"])
    parts = [ap.bevel_slabs([[0, 0, 8]], [sx, sy, 16.0], None, 2.0, S["iron"], rng)]
    # Brass cradle: corner posts, top rails, cross bars.
    posts = [np.stack([[x, y, 16], [x, y, sz]]) for x in (-sx / 2 + 6, sx / 2 - 6) for y in (-sy / 2 + 6, sy / 2 - 6)]
    rails = [np.stack([[-sx / 2 + 6, y, z], [sx / 2 - 6, y, z]]) for y in (-sy / 2 + 6, sy / 2 - 6) for z in (60.0, sz - 8.0)]
    parts.append(ap.sweep(np.stack([ap.resample(q, 2) for q in posts + rails]), ap.rect_profile(8.0, 8.0, 1.2), slot=S["brass"], flat=True))
    cell = kit.aether_cell(cd, ch, S["glow"], S["brass"], S["copper"])
    xs = (np.arange(n) - (n - 1) / 2.0) * (sx - 40) / n
    parts.append(ap.instance(cell, np.stack([ap.matrix((x, 0.0, 20.0)) for x in xs])))
    # Teal hazard bands on the plinth, a sight-gauge, the copper bus pipe with stubs.
    bands = [[x, sy / 2 + 0.5, 8] for x in np.linspace(-sx / 2 + 20, sx / 2 - 20, 9)]
    parts.append(ap.boxes(bands, [14.0, 1.5, 15.0], [ap.rot("y", 30)] * len(bands), S["hazard"]))
    parts.append(ap.tube(np.array([[sx / 2 - 14, sy / 2 - 2, 40], [sx / 2 - 14, sy / 2 - 2, 180]]), 4.0, 12, slot=S["glow"]))
    parts.append(ap.boxes([[sx / 2 - 14, sy / 2 - 2, 38], [sx / 2 - 14, sy / 2 - 2, 182]], [12.0, 12.0, 6.0], None, S["brass"]))
    bus_z = sz + 6.0
    parts.append(ap.tube(np.array([[-sx / 2 - 10, 0, bus_z], [sx / 2 + 10, 0, bus_z]]), 5.0, 12, slot=S["copper"]))
    stubs = [np.stack([[x, 0, 20 + ch + 12], [x, 0, bus_z]]) for x in xs]
    parts.append(ap.tubes(np.stack([ap.resample(s_, 2) for s_ in stubs]), 2.5, 8, slot=S["copper"]))
    flanges = [[x, 0, bus_z] for x in np.linspace(-sx / 2, sx / 2, 5)]
    parts.append(ap.instance(ap.lathe([[0, -3], [8, -3], [8, 3], [0, 3]], 12, slot=S["brass"]), np.stack([ap.matrix(f, ap.rot("y", 90)) for f in flanges])))
    sockets = [{"name": f"cell_{i}", "type": "light", "position_cm": [round(float(x), 2), 0.0, round(20 + ch / 2, 2)], "rotation_deg": [0, 0, 0], "colour": "aether"}
               for i, x in enumerate(xs)]
    return merge(parts), sockets, "simple"


def fuel_line(p, S, rng):
    reel = float(p["reel"])
    stand = float(p["reel_stand"])
    parts = []
    # Hose reel: two side discs with spokes on an A-frame stand, hose coiled on the drum.
    rx = -150.0
    for y in (-55.0, 55.0):
        disc = ap.lathe([[0, -3], [reel / 2, -3], [reel / 2, 3], [0, 3]], 28, slot=S["iron"])
        parts.append(disc.transform(ap.matrix((rx, y, stand), ap.rot("x", 90))))
        legs = [np.stack([[rx - 60, y * 1.15, 0], [rx, y * 1.1, stand]]), np.stack([[rx + 60, y * 1.15, 0], [rx, y * 1.1, stand]])]
        parts.append(ap.sweep(np.stack([ap.resample(l_, 2) for l_ in legs]), ap.rect_profile(8.0, 8.0, 1.0), slot=S["iron"], flat=True))
    hose_r = float(p["hose"]) / 2.0
    t = np.linspace(0, 6 * np.pi, 160)
    coil_r = reel * 0.3
    coil = np.stack([rx + np.cos(t) * coil_r, np.linspace(-45, 45, 160), stand + np.sin(t) * coil_r], 1)
    parts.append(ap.tube(coil, hose_r, 10, slot=S["canvas"]))
    parts.append(ap.tube(np.array([[rx, -70, stand], [rx, 70, stand]]), 5.0, 10, slot=S["iron"]))
    crank = np.array([[rx, 62, stand], [rx + 30, 66, stand + 20], [rx + 30, 80, stand + 20]])
    parts.append(ap.tube(crank, 2.2, 6, slot=S["iron"]))
    # Standpipe with a valve wheel.
    sp_h = float(p["standpipe"])
    sx = 120.0
    parts.append(ap.lathe([[0, 0], [16, 0], [16, 6], [9, 12], [8, sp_h - 20], [11, sp_h - 16], [11, sp_h], [0, sp_h]], 16, slot=S["copper"]).translate([sx, 0, 0]))
    vw = float(p["valve"]) / 2.0
    tt = np.linspace(0, 2 * np.pi, 24, endpoint=False)
    rim = np.stack([np.full(24, sx), np.cos(tt) * vw, sp_h + 18 + np.sin(tt) * vw], 1)
    parts.append(ap.sweep(rim[None], ap.circle_profile(2.0, 6), up=np.array([1.0, 0, 0]), slot=S["brass"], closed_path=True, caps=False))
    spokes = [np.stack([[sx, 0, sp_h + 18], [sx, math.cos(a) * vw, sp_h + 18 + math.sin(a) * vw]]) for a in np.linspace(0, 2 * np.pi, 5, endpoint=False)]
    parts.append(ap.tubes(np.stack([ap.resample(s_, 2) for s_ in spokes]), 1.5, 6, slot=S["brass"]))
    parts.append(ap.tube(np.array([[sx - 4, 0, sp_h + 6], [sx, 0, sp_h + 18]]), 3.0, 8, slot=S["brass"]))
    # The hose: from the reel along the ground to the standpipe's outlet, then off towards the ship.
    pts = np.array([[rx + coil_r, 40, stand - coil_r * 0.2], [rx + 40, 60, 30], [rx + 100, 40, hose_r], [sx - 60, 20, hose_r], [sx - 10, 0, 40],
                    [sx + 2, 0, sp_h * 0.6]])
    hose = ap.tube(pts, hose_r, 12, slot=S["canvas"], smooth=8)
    parts.append(hose)
    out_len = float(p["hose_length"]) * 0.5
    out_pts = np.array([[sx + 14, 0, sp_h * 0.55], [sx + 60, -10, hose_r + 4], [sx + 60 + out_len * 0.5, -40, hose_r], [sx + 60 + out_len, -20, hose_r * 1.2]])
    out = ap.tube(out_pts, hose_r, 12, slot=S["canvas"], smooth=10)
    parts.append(out)
    # Copper bands on the hose every 30 cm and clamps every clamp_every.
    dense = np.vstack([ap.pm.catmull_rom(pts, 8), ap.pm.catmull_rom(out_pts, 10)])
    along = ap.arc_length(dense, axis=0)
    band = ap.lathe([[hose_r - 0.5, -2], [hose_r + 0.8, -2], [hose_r + 0.8, 2], [hose_r - 0.5, 2], [hose_r - 0.5, -2]], 12, slot=S["copper"])
    mats = []
    for s_ in np.arange(20.0, along[-1] - 10.0, 30.0):
        i = int(np.searchsorted(along, s_))
        i = min(max(i, 1), len(dense) - 2)
        mats.append(ap.matrix(dense[i], ap.z_to(dense[i + 1] - dense[i - 1])))
    parts.append(ap.instance(band, np.stack(mats)))
    clamp = ap.boxes([[0, 0, 0]], [10.0, hose_r * 2 + 8, 6.0], None, S["iron"])
    cm = []
    for s_ in np.arange(40.0, along[-1], float(p["clamp_every"])):
        i = min(int(np.searchsorted(along, s_)), len(dense) - 1)
        if dense[i][2] < hose_r * 2.5:
            cm.append(ap.matrix(dense[i] - [0, 0, hose_r - 2], ap.frame(dense[min(i + 1, len(dense) - 1)] - dense[max(i - 1, 0)])))
    if cm:
        parts.append(ap.instance(clamp, np.stack(cm)))
    sockets = [{"name": "hose_end", "type": "attach", "position_cm": out_pts[-1].round(2).tolist(), "rotation_deg": [0, 0, 0],
                "note": "runs on to the ship's cell-house intake"},
               {"name": "valve", "type": "interact", "position_cm": [sx, 0.0, round(sp_h + 18, 2)], "rotation_deg": [0, 0, 0]}]
    return merge(parts), sockets, "simple"


def lamp_post_prop(p, S, rng):
    h = float(p["height"])
    if p.get("variant") == "hanging":
        br = float(p["bracket"])
        plate = ap.bevel_slabs([[0, 0, 0]], [6.0, 30.0, 40.0], None, 1.0, S["iron"], rng)
        arm = np.array([[3, 0, 10], [br * 0.5, 0, 14], [br, 0, 0]])
        scroll_t = np.linspace(0, 1.6 * np.pi, 20)
        scroll = np.stack([3 + br * 0.45 * (1 - np.cos(scroll_t * 0.5)) * 0.8, np.zeros(20), -14 + np.sin(scroll_t) * 12], 1)
        lan = kit.lantern(float(p["lantern"]), S["glow"], S["brass"]).translate([br, 0, -2])
        mesh = merge([plate, ap.tube(arm, 2.4, 8, slot=S["iron"]), ap.tube(scroll, 1.6, 6, slot=S["iron"]), lan])
        mesh.translate([0, 0, 260.0])
        light = [br, 0.0, 260.0 - float(p["lantern"]) * 0.55]
        return mesh, [{"name": "light", "type": "light", "position_cm": light, "rotation_deg": [0, 0, 0], "colour": "aether"}], "simple"
    base = float(p["base"])
    r0, r1 = (float(v) / 2.0 for v in p["post"])
    parts = [ap.bevel_slabs([[0, 0, 35]], [base, base, 70.0], None, 3.0, S["stone"], rng)]
    parts.append(ap.lathe([[0, 70], [r0 * 1.9, 70], [r0 * 1.9, 82], [r0 * 1.3, 95], [r0, 120], [r1, h - 70], [r1 * 1.6, h - 64], [r1 * 1.6, h - 58],
                          [0, h - 58]], 16, slot=S["iron"]))
    for z in (150.0, h - 120):
        rz = r0 + (r1 - r0) * (z - 120) / (h - 190)
        parts.append(ap.lathe([[rz - 0.5, z - 4], [rz + 2.5, z - 4], [rz + 3, z], [rz + 2.5, z + 4], [rz - 0.5, z + 4]], 16, slot=S["brass"]))
    g = float(p["globe"]) / 2.0
    zg = h - 58 + g
    parts.append(ap.lathe([[0, h - 58], [g * 0.7, h - 54], [g, zg], [g * 0.8, zg + g * 0.7], [0, zg + g * 0.9]], 20, slot=S["glow"]))
    bars = [np.stack([[math.cos(a) * g * 0.75, math.sin(a) * g * 0.75, h - 58], [math.cos(a) * g * 1.08, math.sin(a) * g * 1.08, zg],
                      [math.cos(a) * g * 0.55, math.sin(a) * g * 0.55, zg + g]]) for a in np.linspace(0, 2 * np.pi, 4, endpoint=False)]
    parts.append(ap.tubes(np.stack(bars), 1.4, 6, slot=S["brass"]))
    cap = float(p["cap"]) / 2.0
    parts.append(ap.lathe([[0, zg + g * 0.85], [cap, zg + g * 0.85], [cap * 0.9, zg + g * 0.95], [cap * 0.15, zg + g * 0.95 + cap * 0.7], [0, zg + g + cap * 0.8]],
                          16, slot=S["brass"]))
    return merge(parts), [{"name": "light", "type": "light", "position_cm": [0.0, 0.0, round(zg, 2)], "rotation_deg": [0, 0, 0], "colour": "aether"}], "simple"


ORIGINS = {"mooring_mast": "column axis at ground level", "cargo_crane": "slewing axis at ground level",
           "gangway": "pier end (pivot drum) at ground level", "cargo_net": "under the hook ring",
           "cell_rack": "centre of the plinth at ground level", "fuel_line": "between the reel and the standpipe at ground level",
           "lamp_post": "post axis at ground level (hanging variant: the wall plate)"}

BUILDERS = {"mooring_mast": mooring_mast, "cargo_crane": cargo_crane, "gangway": gangway, "cargo_net": cargo_net_prop,
            "cell_rack": cell_rack, "fuel_line": fuel_line, "lamp_post": lamp_post_prop}


@generator("harbour_prop", DEFAULTS, "Galeport harbour kit: mooring mast, crane, gangway, cargo net, cell rack, fuel line, lamp post")
def build(spec, params):
    prop = params["prop"]
    if prop not in BUILDERS:
        raise ValueError(f"{spec.name}: unknown harbour prop '{prop}' (known: {', '.join(BUILDERS)})")
    rng = np.random.default_rng(spec.seed)
    S = _slots(params)
    mesh, sockets, collision = BUILDERS[prop](params[prop], S, rng)
    span = float(np.max(mesh.bounds()[1] - mesh.bounds()[0]))
    mesh, shift = _finish(mesh, spec.seed, ao_radius=float(np.clip(span * 0.12, 30.0, 250.0)))
    for s in sockets:
        s["position_cm"] = [round(float(a + b), 2) for a, b in zip(s["position_cm"], shift)]
        s["rotation_deg"] = [float(v) for v in s.get("rotation_deg", (0.0, 0.0, 0.0))]
    name = spec.name if spec.name.startswith("Harbour_") else f"Harbour_{''.join(w.capitalize() for w in prop.split('_'))}"
    lo, hi = mesh.bounds()
    return [Asset(name, mesh, nanite=bool(params.get("nanite", True)), collision=collision, pivot="world", kit="Harbour",
                  extras={"prop": prop, "sockets": sockets, "size_cm": [round(float(v), 1) for v in hi - lo],
                          "origin": ORIGINS[prop]},
                  sockets=[{"name": s["name"], "position_cm": s["position_cm"], "rotation_deg": s["rotation_deg"], "tag": s["type"]}
                           for s in sockets])]
