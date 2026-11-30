"""The airship kit: screws, ducts, nacelles, outriggers, aether cells, lanterns, deck furniture,
guns, sail-wings, masts, cargo nets, small boats and SDF figureheads (airships review 7.5).

Every builder returns an sgde Mesh in its own local frame (documented per function) with slots
given by the caller; the assembler (airship.py) places them. Repeated parts are built once and
instanced (airship_parts.instance).
"""
import math

import numpy as np

from .. import mesher, sdf
from ..mesh import merge, smoothstep
from . import airship_parts as ap


def orient_outward(mesh, centre_fn=None):
    """Flip a closed-ish part whose faces point inward (judged against its centroid)."""
    if not mesh.n_faces:
        return mesh
    fn, area = mesh.face_normals()
    fc = mesh.positions[mesh.faces].mean(axis=1)
    c = mesh.positions.mean(axis=0) if centre_fn is None else centre_fn(fc)
    if float(np.sum(np.einsum("ij,ij->i", fn, fc - c) * area)) < 0:
        mesh.flip()
    return mesh


# ------------------------------------------------------------------------------------ screws

def _airfoil(n=14, thickness=0.08, camber=0.04):
    """A closed cambered airfoil loop (x along the chord 0..1, y up), counter-clockwise."""
    b = 0.5 - 0.5 * np.cos(np.linspace(0.0, np.pi, n))
    yt = 5.0 * thickness * (0.2969 * np.sqrt(b) - 0.126 * b - 0.3516 * b ** 2 + 0.2843 * b ** 3 - 0.1036 * b ** 4)
    yc = camber * 4.0 * b * (1.0 - b)
    upper = np.stack([b, yc + yt], 1)
    lower = np.stack([b, yc - yt], 1)
    loop = np.vstack([lower[::-1][:-1], upper[:-1]])     # TE -> LE along the lower, LE -> TE along the upper
    return loop[::-1]


def screw_rotor(diameter, blades, blade_slot, hub_slot, detail=1.0):
    """A screw rotor: hub with a spinner pointing +X, blades in the YZ plane, pivot at the hub
    centre (the game spins it about local X). 3-5 twisted, tapered blades with rounded tips."""
    R = diameter / 2.0
    hub_r = max(8.0, 0.1 * diameter)
    hub_len = max(16.0, 0.16 * diameter)
    spinner = ap.lathe([[0.0, -hub_len * 0.5], [hub_r * 0.9, -hub_len * 0.5], [hub_r, -hub_len * 0.35], [hub_r, hub_len * 0.25],
                        [hub_r * 0.85, hub_len * 0.5], [hub_r * 0.55, hub_len * 0.85], [hub_r * 0.2, hub_len * 1.05], [0.0, hub_len * 1.1]],
                       40, slot=hub_slot, crease=35.0)
    spinner.transform(ap.matrix(rotate=ap.z_to([1.0, 0.0, 0.0])))
    n_r = int(32 * detail)
    n_a = 24
    r0 = hub_r * 0.75
    rs = r0 + (R - r0) * (0.5 - 0.5 * np.cos(np.linspace(0.0, np.pi, n_r)))
    f = (rs - r0) / (R - r0)
    chord = diameter * (0.11 + 0.08 * np.sin(np.pi * np.clip(f / 1.4, 0, 1)) ** 0.8)
    tip = f > 0.82
    chord[tip] *= np.sqrt(np.clip(1.0 - ((f[tip] - 0.82) / 0.18) ** 2, 0.0, 1.0))
    twist = np.radians(38.0 - 24.0 * f)
    thick = 0.11 - 0.06 * f
    rows = []
    for r, c, tw, th in zip(rs, chord, twist, thick):
        foil = _airfoil(n_a // 2 + 1, th, 0.035)
        x = (foil[:, 0] - 0.32) * c
        y = foil[:, 1] * c
        # Blade 0 along +Z: tangential direction -Y, axial +X; pitch tw rotates the chord out of plane.
        tang = np.array([0.0, -1.0, 0.0])
        axial = np.array([1.0, 0.0, 0.0])
        cd = math.cos(tw) * tang + math.sin(tw) * axial
        td = -math.sin(tw) * tang + math.cos(tw) * axial
        pts = np.array([0.0, 0.0, r])[None] + x[:, None] * cd[None] + y[:, None] * td[None]
        rows.append(pts)
    grid = np.stack(rows)
    blade = ap.grid(grid, blade_slot, wrap=True)
    blade = orient_outward(blade, lambda fc: np.stack([np.zeros(len(fc)), np.zeros(len(fc)), fc[:, 2]], 1))
    mats = [ap.matrix(rotate=ap.rot("x", 360.0 * k / blades)) for k in range(blades)]
    parts = [spinner, ap.instance(blade, np.stack(mats))]
    return merge(parts)


def duct(diameter, chord, wall_slot, ring_slot, struts=3, strut_slot=None, nacelle_r=0.0):
    """A ducted fan's shroud about +X centred on the origin: an airfoil-section ring with
    brass lips, stator struts behind the rotor plane."""
    R = diameter / 2.0 + max(4.0, 0.015 * diameter)
    t = max(6.0, 0.09 * chord)
    zs = np.linspace(-chord / 2.0, chord / 2.0, 14)
    bulge = t * np.clip(np.sin(np.pi * (zs + chord / 2.0) / chord), 0.0, 1.0) ** 0.6
    outer = np.stack([R + 2.0 + bulge, zs], 1)
    inner = np.stack([np.full_like(zs, R), zs], 1)[::-1]
    prof = np.vstack([inner, outer])
    # The loop runs down the inner wall and up the outer one, so the lathe faces point out of the
    # solid everywhere (into the bore on the inside).
    ring = ap.lathe(np.vstack([prof, prof[:1]]), 64, slot=wall_slot, crease=40.0)
    parts = [ring]
    for z in (-chord / 2.0 + 3.0, chord / 2.0 - 3.0):
        lip = [[R + 1.0, z - 3.0], [R + t + 4.0, z - 3.0], [R + t + 4.0, z + 3.0], [R + 1.0, z + 3.0], [R + 1.0, z - 3.0]]
        parts.append(ap.lathe(lip, 64, slot=ring_slot))
    if struts and nacelle_r > 0:
        paths = []
        for k in range(struts):
            a = 2.0 * math.pi * (k + 0.5) / struts
            d = np.array([math.cos(a), math.sin(a), 0.0])
            paths.append(np.stack([d * nacelle_r * 0.9 + [0, 0, -chord * 0.3], d * (R + 1.0) + [0, 0, -chord * 0.3]]))
        parts.append(ap.sweep(np.stack([ap.resample(p, 3) for p in paths]), ap.rect_profile(6.0, max(10.0, chord * 0.25), 1.0),
                              up=np.array([0.0, 0.0, 1.0]), slot=strut_slot or ring_slot, flat=True))
    mesh = merge(parts)
    mesh.transform(ap.matrix(rotate=ap.z_to([1.0, 0.0, 0.0])))
    return mesh


def nacelle(diameter, body_slot, ring_slot, length=None):
    """A turbine nacelle along +X centred on the origin: rounded nose (+X), cooling-fin rings,
    a tapering tail."""
    r = max(14.0, 0.13 * diameter)
    L = length or max(70.0, 0.85 * diameter)
    prof = [[0.0, -L / 2.0], [r * 0.45, -L / 2.0 + 2.0], [r * 0.75, -L * 0.38], [r, -L * 0.2], [r, L * 0.25], [r * 0.92, L * 0.38],
            [r * 0.65, L * 0.47], [0.0, L / 2.0]]
    body = ap.lathe(ap.pm.catmull_rom(np.asarray(prof, float), 4), 28, slot=body_slot, crease=45.0)
    parts = [body]
    for k in range(5):
        z = -L * 0.15 + k * L * 0.08
        parts.append(ap.lathe([[r - 1.0, z - 1.5], [r + 3.5, z - 1.5], [r + 3.5, z + 1.5], [r - 1.0, z + 1.5]], 28, slot=ring_slot))
    for z in (-L * 0.2, L * 0.25):
        parts.append(ap.lathe([[r - 0.5, z - 4.0], [r + 1.8, z - 4.0], [r + 1.8, z + 4.0], [r - 0.5, z + 4.0]], 28, slot=ring_slot))
    mesh = merge(parts)
    mesh.transform(ap.matrix(rotate=ap.z_to([1.0, 0.0, 0.0])))
    return mesh, r, L


def outrigger(p_hull, p_end, depth, slot, rivet_slot=None, strut_from=None, rng=None):
    """A riveted iron I-beam from the hull to a nacelle, with an optional diagonal strut."""
    beam = ap.resample(np.stack([p_hull, p_end]), 6)
    d = ap.unit(p_end - p_hull)
    up = ap.unit(np.cross(d, np.cross([0.0, 0.0, 1.0], d))) if abs(d[2]) < 0.95 else np.array([1.0, 0.0, 0.0])
    prof = ap.i_beam_profile(depth, depth * 0.55, max(2.0, depth * 0.08), max(2.0, depth * 0.1))
    parts = [ap.sweep(beam[None], prof, up=up, slot=slot, flat=True)]
    if strut_from is not None:
        s = ap.resample(np.stack([strut_from, p_hull + (p_end - p_hull) * 0.82]), 4)
        parts.append(ap.tube(s, depth * 0.16, 8, slot=slot))
        # Turnbuckle in the middle.
        mid = s[1] * 0.5 + s[2] * 0.5
        tb = ap.lathe([[0, -14], [depth * 0.24, -12], [depth * 0.24, 12], [0, 14]], 8, slot=rivet_slot or slot)
        parts.append(tb.transform(ap.matrix(mid, ap.z_to(s[-1] - s[0]))))
    if rivet_slot:
        length = float(np.linalg.norm(p_end - p_hull))
        n = int(length / 14.0)
        side = np.cross(d, up)
        dome = ap.lathe([[0, 0], [1.3, 0], [1.0, 0.7], [0, 1.0]], 6, slot=rivet_slot)
        mats = []
        for k in range(1, n):
            c = p_hull + d * length * k / n
            for s_ in (-1.0, 1.0):
                for f_ in (-1.0, 1.0):
                    pos = c + up * s_ * (depth / 2.0) + side * f_ * depth * 0.18
                    mats.append(ap.matrix(pos, ap.z_to(up * s_)))
        if mats:
            parts.append(ap.instance(dome, np.stack(mats)))
    return merge(parts)


# ------------------------------------------------------------------------------------- cells

def aether_cell(diameter, height, glass_slot, brass_slot, pipe_slot):
    """A glass aether cell standing on z = 0, axis +Z: glass cylinder (the glow), brass end caps
    with bolts, a cage of six bars and two rings, a copper feed stub on top."""
    r = diameter / 2.0
    cap = max(8.0, 0.12 * height)
    g0, g1 = cap * 0.8, height - cap * 0.8
    glass = ap.lathe([[r * 0.86, g0], [r * 0.93, g0 + 4], [r * 0.93, g1 - 4], [r * 0.86, g1]], 24, slot=glass_slot, crease=60.0)
    parts = [glass]
    for z0, z1, flip in ((0.0, cap, False), (height - cap, height, True)):
        prof = [[0.0, 0.0], [r * 1.05, 0.0], [r * 1.08, cap * 0.25], [r * 1.0, cap * 0.55], [r * 0.9, cap], [0.0, cap]]
        part = ap.lathe(prof, 24, slot=brass_slot)
        if flip:
            part.transform(ap.matrix((0, 0, height), np.diag([1.0, -1.0, -1.0])))
        parts.append(part)
    # Bolts on the caps.
    bolt = ap.lathe([[0, 0], [1.6, 0], [1.6, 1.2], [1.0, 1.8], [0, 1.8]], 6, slot=brass_slot)
    mats = []
    for k in range(8):
        a = 2.0 * math.pi * k / 8.0
        d = np.array([math.cos(a), math.sin(a), 0.0])
        for z in (cap * 0.4, height - cap * 0.4):
            mats.append(ap.matrix(d * r * 1.06 + [0, 0, z], ap.z_to(d)))
    parts.append(ap.instance(bolt, np.stack(mats)))
    bars = []
    for k in range(6):
        a = 2.0 * math.pi * (k + 0.5) / 6.0
        d = np.array([math.cos(a), math.sin(a), 0.0]) * r * 1.0
        bars.append(np.stack([d + [0, 0, cap * 0.8], d + [0, 0, height - cap * 0.8]]))
    parts.append(ap.tubes(np.stack([ap.resample(b, 3) for b in bars]), max(1.2, r * 0.05), 6, slot=brass_slot))
    t = np.linspace(0.0, 2.0 * np.pi, 24, endpoint=False)
    for z in (height * 0.38, height * 0.62):
        ring = np.stack([np.cos(t) * r * 1.0, np.sin(t) * r * 1.0, np.full(24, z)], 1)
        parts.append(ap.sweep(ring[None], ap.circle_profile(max(1.2, r * 0.05), 6), slot=brass_slot, closed_path=True, caps=False))
    parts.append(ap.lathe([[0, height], [r * 0.25, height], [r * 0.25, height + cap], [r * 0.32, height + cap], [r * 0.32, height + cap * 1.4], [0, height + cap * 1.4]],
                          12, slot=pipe_slot))
    return merge(parts)


# ---------------------------------------------------------------------------------- lanterns

def lantern(height, glass_slot, metal_slot):
    """A ship's lantern hanging from z = 0 down (hook at the top): ring, cap cone, glass globe in
    a four-bar cage, base."""
    h = height
    r = 0.32 * h
    parts = [ap.lathe([[0.0, -h], [r * 0.7, -h], [r * 0.8, -h * 0.9], [r * 0.55, -h * 0.82], [0.0, -h * 0.82]], 16, slot=metal_slot)]
    parts.append(ap.lathe([[0.0, -h * 0.8], [r * 0.7, -h * 0.78], [r * 0.95, -h * 0.55], [r * 0.85, -h * 0.35], [r * 0.55, -h * 0.28], [0.0, -h * 0.27]],
                          16, slot=glass_slot))
    parts.append(ap.lathe([[0.0, -h * 0.3], [r * 0.95, -h * 0.3], [r * 0.4, -h * 0.12], [r * 0.25, -h * 0.08], [0.0, -h * 0.08]], 16, slot=metal_slot))
    bars = []
    for k in range(4):
        a = math.pi * k / 2.0
        d = np.array([math.cos(a), math.sin(a), 0.0])
        bars.append(np.stack([d * r * 0.72 + [0, 0, -h * 0.82], d * r * 1.0 + [0, 0, -h * 0.55], d * r * 0.95 + [0, 0, -h * 0.3]]))
    parts.append(ap.tubes(np.stack(bars), max(0.6, h * 0.015), 4, slot=metal_slot))
    t = np.linspace(0.0, 2.0 * np.pi, 12, endpoint=False)
    ring = np.stack([np.zeros(12), np.cos(t) * h * 0.06, np.sin(t) * h * 0.06 - h * 0.02], 1)
    parts.append(ap.sweep(ring[None], ap.circle_profile(max(0.6, h * 0.012), 5), slot=metal_slot, closed_path=True, caps=False))
    return merge(parts)


def lamp_post(height, glass_slot, metal_slot, base_slot=None):
    """A deck or harbour lamp standing on z = 0: turned post, bracket, lantern on top."""
    r = max(4.0, height * 0.025)
    post = ap.lathe([[0, 0], [r * 2.4, 0], [r * 2.4, r * 1.2], [r * 1.6, r * 2.0], [r * 1.2, r * 3.0], [r, height * 0.85], [r * 1.6, height * 0.87],
                     [r * 1.6, height * 0.9], [0, height * 0.9]], 12, slot=base_slot or metal_slot)
    lan = lantern(height * 0.22, glass_slot, metal_slot)
    lan.translate([0, 0, height * 1.0])
    return merge([post, lan])


# ------------------------------------------------------------------------------- deck kit

def ship_wheel(diameter, wood_slot, brass_slot):
    """A helm on a pedestal, standing on z = 0, wheel in the YZ plane (facing +X)."""
    R = diameter / 2.0
    hub_z = R + 30.0
    parts = [ap.boxes([[0, 0, hub_z * 0.5]], [[30.0, 22.0, hub_z]], None, wood_slot)]
    t = np.linspace(0.0, 2.0 * np.pi, 40, endpoint=False)
    rim = np.stack([np.full(40, 18.0), np.cos(t) * R * 0.82, hub_z + np.sin(t) * R * 0.82], 1)
    parts.append(ap.sweep(rim[None], ap.rect_profile(6.0, 7.0, 1.5), up=np.array([1.0, 0.0, 0.0]), slot=wood_slot, closed_path=True, caps=False))
    spokes = []
    for k in range(8):
        a = 2.0 * math.pi * k / 8.0
        d = np.array([0.0, math.cos(a), math.sin(a)])
        spokes.append(np.stack([[18.0, 0, hub_z] + d * 6.0, [18.0, 0, hub_z] + d * R]))
    parts.append(ap.tubes(np.stack([ap.resample(s, 4) for s in spokes]), 2.2, 6, slot=wood_slot))
    parts.append(ap.lathe([[0, -8], [9, -8], [10, 0], [9, 8], [0, 8]], 16, slot=brass_slot).transform(ap.matrix((18.0, 0, hub_z), ap.z_to([1, 0, 0]))))
    return merge(parts)


def capstan(diameter, wood_slot, iron_slot):
    r = diameter / 2.0
    h = diameter * 1.05
    drum = ap.lathe([[0, 0], [r * 1.15, 0], [r * 1.15, h * 0.1], [r * 0.8, h * 0.18], [r * 0.7, h * 0.6], [r * 0.95, h * 0.8], [r * 0.95, h],
                     [0, h]], 16, slot=wood_slot)
    parts = [drum]
    t = np.linspace(0.0, 2.0 * np.pi, 8, endpoint=False)
    bars = [np.stack([[math.cos(a) * r * 0.9, math.sin(a) * r * 0.9, h * 0.9], [math.cos(a) * r * 2.4, math.sin(a) * r * 2.4, h * 0.9]]) for a in t]
    parts.append(ap.tubes(np.stack([ap.resample(b, 3) for b in bars]), 3.0, 6, slot=wood_slot))
    parts.append(ap.lathe([[r * 0.68, h * 0.45], [r * 0.78, h * 0.45], [r * 0.78, h * 0.5], [r * 0.68, h * 0.5]], 16, slot=iron_slot))
    return merge(parts)


def crate(size, wood_slot, iron_slot, rng):
    sx, sy, sz = size
    parts = [ap.bevel_slabs([[0, 0, sz / 2.0]], [sx, sy, sz], None, 1.2, wood_slot, rng)]
    bands = []
    for f in (0.18, 0.82):
        bands.append([0, 0, sz * f])
    parts.append(ap.boxes(bands, [sx + 1.2, sy + 1.2, 5.0], None, iron_slot))
    parts.append(ap.boxes([[sx * 0.5 + 0.5, 0, sz / 2.0], [-sx * 0.5 - 0.5, 0, sz / 2.0]], [1.5, sy * 0.9, sz * 0.9], None, wood_slot))
    return merge(parts)


def barrel(height, radius, wood_slot, iron_slot):
    h, r = height, radius
    zs = np.linspace(0.0, h, 9)
    rr = r * (0.84 + 0.16 * np.sin(np.pi * zs / h))
    body = ap.lathe(np.vstack([[[0.0, 0.0]], np.stack([rr, zs], 1), [[0.0, h]]]), 16, slot=wood_slot)
    parts = [body]
    for f in (0.1, 0.3, 0.7, 0.9):
        z = f * h
        rz = r * (0.84 + 0.16 * math.sin(math.pi * f)) + 0.4
        parts.append(ap.lathe([[rz - 0.6, z - 2.2], [rz + 0.4, z - 2.2], [rz + 0.4, z + 2.2], [rz - 0.6, z + 2.2]], 16, slot=iron_slot))
    return merge(parts)


def hatch(length, width, wood_slot, iron_slot, rng):
    """A hatch on z = 0: a 30 cm coaming and a cross-barred grating."""
    co = 30.0
    t = 10.0
    parts = [ap.boxes([[0, width / 2.0, co / 2.0], [0, -width / 2.0, co / 2.0], [length / 2.0, 0, co / 2.0], [-length / 2.0, 0, co / 2.0]],
                      [[length + t, t, co], [length + t, t, co], [t, width - t, co], [t, width - t, co]], None, wood_slot)]
    nx = max(2, int(length / 14.0))
    ny = max(2, int(width / 14.0))
    bars = [[x, 0, co - 3.0] for x in np.linspace(-length / 2.0 + 7, length / 2.0 - 7, nx)]
    parts.append(ap.boxes(bars, [3.0, width - t, 4.0], None, wood_slot))
    bars = [[0, y, co - 1.5] for y in np.linspace(-width / 2.0 + 7, width / 2.0 - 7, ny)]
    parts.append(ap.boxes(bars, [length - t, 3.0, 3.0], None, wood_slot))
    parts.append(ap.boxes([[length / 2.0 + 1, 0, co * 0.6], [-length / 2.0 - 1, 0, co * 0.6]], [2.0, width * 0.6, 4.0], None, iron_slot))
    return merge(parts)


def breather_vent(height, cowl_slot, pipe_slot):
    r = max(10.0, height * 0.12)
    pipe = ap.lathe([[0, 0], [r * 1.6, 0], [r * 1.6, 3], [r, 6], [r, height * 0.75], [0, height * 0.75]], 14, slot=pipe_slot)
    cowl = ap.lathe([[0, height * 0.7], [r * 1.0, height * 0.7], [r * 1.9, height * 0.88], [r * 1.7, height], [r * 0.6, height * 1.04],
                     [0, height * 1.05]], 14, slot=cowl_slot)
    return merge([pipe, cowl])


def binnacle(slot, glass_slot):
    return merge([ap.lathe([[0, 0], [16, 0], [12, 10], [11, 95], [17, 100], [17, 112], [0, 112]], 14, slot=slot),
                  ap.lathe([[0, 112], [15, 112], [14, 124], [8, 130], [0, 131]], 14, slot=glass_slot)])


def cannon(length, iron_slot, wood_slot):
    """A gun on its carriage, barrel along +X, standing on z = 0."""
    r = length * 0.075
    barrel_p = [[0, -length * 0.2], [r * 0.9, -length * 0.2], [r * 1.3, -length * 0.15], [r * 1.25, length * 0.1], [r * 1.0, length * 0.55],
                [r * 0.85, length * 0.75], [r * 1.0, length * 0.77], [r * 1.0, length * 0.8], [r * 0.55, length * 0.8], [r * 0.5, length * 0.7],
                [0, length * 0.7]]
    b = ap.lathe(barrel_p, 16, slot=iron_slot)
    b.transform(ap.matrix((0, 0, r * 2.6), ap.z_to([1.0, 0.0, 0.0])))
    parts = [b]
    cw = r * 3.2
    parts.append(ap.boxes([[-length * 0.05, cw * 0.45, r * 1.5], [-length * 0.05, -cw * 0.45, r * 1.5]], [length * 0.4, r * 0.5, r * 2.6], None, wood_slot))
    wheel = ap.lathe([[0, -r * 0.3], [r * 0.95, -r * 0.3], [r * 0.95, r * 0.3], [0, r * 0.3]], 12, slot=wood_slot)
    mats = [ap.matrix((x, y, r * 0.95), ap.z_to([0, 1, 0])) for x in (-length * 0.2, length * 0.1) for y in (cw * 0.55, -cw * 0.55)]
    parts.append(ap.instance(wheel, np.stack(mats)))
    return merge(parts)


def swivel_gun(iron_slot, wood_slot):
    post = ap.lathe([[0, 0], [7, 0], [5, 4], [4, 95], [0, 95]], 10, slot=wood_slot)
    yoke = ap.boxes([[0, 8, 104], [0, -8, 104], [0, 0, 96]], [[5, 3, 18], [5, 3, 18], [6, 20, 4]], None, iron_slot)
    gun = ap.lathe([[0, -40], [6, -40], [7, -34], [5.5, 50], [6.5, 54], [3.2, 56], [0, 56]], 12, slot=iron_slot)
    gun.transform(ap.matrix((0, 0, 108), ap.z_to([1.0, 0.0, 0.05])))
    return merge([post, yoke, gun])


# ------------------------------------------------------------------------------ sail-wings

def fan_wing(hinge, axis_a, axis_b, ribs, fan_deg, lengths, billow, edge, sail_slot, spar_slot, rng, rib_radius=4.0,
             normal_sign=1.0, start_deg=0.0, rib_profile=None):
    """Ribs fanning from a hinge in the plane (axis_a, axis_b), a billowing two-sided membrane
    between consecutive ribs, and a straight, scalloped or tattered outer edge.

    axis_a: the first rib's direction; ribs sweep towards axis_b over fan_deg.
    lengths: one per rib (cm) or a scalar."""
    h = np.asarray(hinge, np.float64)
    a = ap.unit(axis_a)
    b = ap.unit(np.asarray(axis_b, np.float64) - np.dot(axis_b, a) * a)
    nrm = np.cross(a, b) * normal_sign
    n = max(2, int(ribs))
    angles = np.radians(start_deg + fan_deg * np.arange(n) / (n - 1))
    dirs = np.cos(angles)[:, None] * a[None] + np.sin(angles)[:, None] * b[None]
    lens = np.broadcast_to(np.asarray(lengths, np.float64), (n,))
    tips = h[None] + dirs * lens[:, None]
    from ..noise import Noise
    noise = Noise(int(rng.integers(1 << 30)))
    parts = []
    n_r, n_c = 12, 9
    rr = np.linspace(0.04, 1.0, n_r)
    vv = np.linspace(0.0, 1.0, n_c)
    panels = []
    for k in range(n - 1):
        d0, d1 = dirs[k] * lens[k], dirs[k + 1] * lens[k + 1]
        # Edge cut between the rib tips.
        if edge == "scalloped":
            reach = 1.0 - 0.14 * np.sin(np.pi * vv)
        elif edge == "tattered":
            raw = noise.fbm3(np.stack([vv * 4.0 + k * 1.7, np.full(n_c, 0.3), np.zeros(n_c)], 1), 1.0, 3)
            reach = 1.0 - (0.1 + 0.3 * np.clip(raw + 0.35, 0.0, 1.0)) * np.clip(np.sin(np.pi * vv), 0.0, 1.0) ** 0.4
        else:
            reach = 1.0 - 0.02 * np.sin(np.pi * vv)
        R = rr[:, None] * reach[None, :]
        P = h[None, None] + R[..., None] * ((1.0 - vv)[None, :, None] * d0[None, None] + vv[None, :, None] * d1[None, None])
        width = np.linalg.norm(d1 - d0) * rr[:, None]
        bulge = billow * width * 4.0 * vv[None, :] * (1.0 - vv[None, :]) * np.clip(np.sin(np.pi * np.clip(R, 0, 1)), 0.0, 1.0) ** 0.5
        P = P + nrm[None, None] * bulge[..., None]
        panels.append(P)
    if panels:
        sheet = ap.grids(np.stack(panels), sail_slot, values=rng.random(len(panels)))
        back = ap.grids(np.stack(panels) - nrm * 0.6, sail_slot)
        parts += [sheet, back.flip()]
    rib_paths = np.stack([ap.resample(np.stack([h, t]), 4) for t in tips])
    scale = np.broadcast_to(np.linspace(1.0, 0.45, 4), (n, 4))
    parts.append(ap.tubes(rib_paths, rib_radius, 6, slot=spar_slot, scale=scale))
    hub = ap.lathe([[0, -rib_radius * 2.5], [rib_radius * 2.4, -rib_radius * 2.5], [rib_radius * 2.4, rib_radius * 2.5], [0, rib_radius * 2.5]],
                   12, slot=spar_slot)
    parts.append(hub.transform(ap.matrix(h, ap.z_to(nrm))))
    return merge(parts), tips


def mast(base, height, rake_deg, radius, slot, direction=(1.0, 0.0, 0.0)):
    """A tapered mast from base, raked aft by rake_deg (towards -direction)."""
    d = ap.unit(direction)
    top = np.asarray(base, np.float64) + np.array([0.0, 0.0, height]) - d * height * math.tan(math.radians(rake_deg))
    path = ap.resample(np.stack([base, top]), 8)
    m = ap.tubes(path[None], radius, 10, slot=slot, scale=np.linspace(1.0, 0.55, 8)[None])
    return m, top


# --------------------------------------------------------------------------- cargo & boats

def cargo_net(diameter, rope_slot, crate_slot, iron_slot, rng, hook_height=None):
    """A slung cargo net full of crates and barrels hanging from a ring at z = 0: the goods
    settle into the bottom, the net is pear-shaped (gathered at the slings, round where it
    holds the load), meridians and parallels of 3 cm rope, four slings up to the hook ring."""
    R = diameter / 2.0
    H = diameter * 0.85
    hook = hook_height or diameter * 0.45
    top_z = -hook
    bottom_z = top_z - H

    def radius(z):
        """Net radius at height z: gathered at the top, full over the lower 60 %."""
        f = np.clip((top_z - z) / H, 0.0, 1.0)
        upper = 10.0 + (R - 10.0) * np.sin(0.5 * np.pi * np.clip(f / 0.5, 0.0, 1.0)) ** 1.6
        lower = R * np.sqrt(np.clip(1.0 - ((f - 0.5) / 0.5) ** 2, 0.0, 1.0))
        return np.where(f < 0.5, upper, lower)

    parts = []
    # Goods: a bottom layer and a top layer, sized to sit inside the net.
    layers = [(bottom_z + H * 0.1, 5, 0.38), (bottom_z + H * 0.36, 4, 0.3)]
    for zc, count, spread in layers:
        for i in range(count):
            a = 2.0 * math.pi * i / count + rng.uniform(-0.3, 0.3)
            rad = rng.uniform(0.0, R * spread) if i else 0.0
            s = rng.uniform(0.55, 0.7) * R * np.array([1.0, rng.uniform(0.75, 1.0), rng.uniform(0.55, 0.7)])
            c = np.array([math.cos(a) * rad, math.sin(a) * rad, zc + s[2] * 0.5])
            if (i + int(zc)) % 3 == 2:
                parts.append(barrel(s[2] * 1.5, s[0] * 0.36, crate_slot, iron_slot).transform(ap.matrix(c - [0, 0, s[2] * 0.5])))
            else:
                parts.append(ap.bevel_slabs([c], s, [ap.rot("z", rng.uniform(0, 90))], 1.5, crate_slot, rng))
    zs = top_z - H * (0.5 - 0.5 * np.cos(np.linspace(0.0, np.pi, 22)))
    rz = radius(zs)
    rz[-1] = 0.0
    n_mer = 16
    mer = []
    for j in range(n_mer):
        th = 2.0 * math.pi * j / n_mer
        wob = 1.0 + 0.05 * np.sin(zs * 0.05 + j * 1.3)
        bag = np.stack([np.cos(th) * rz * wob, np.sin(th) * rz * wob, zs], 1)
        mer.append(np.vstack([[[math.cos(th) * 10.0, math.sin(th) * 10.0, -4.0]], bag]))
    parts.append(ap.tubes(np.stack(mer), 1.6, 4, slot=rope_slot, caps=False))
    par = []
    t = np.linspace(0.0, 2.0 * np.pi, 33)
    for z in np.linspace(top_z - H * 0.2, bottom_z + H * 0.1, 6):
        r = float(radius(np.array([z]))[0])
        par.append(np.stack([np.cos(t) * r, np.sin(t) * r, np.full(33, z)], 1))
    parts.append(ap.tubes(np.stack(par), 1.4, 4, slot=rope_slot, caps=False))
    hook_ring = np.stack([np.cos(t[:-1]) * 15.0, np.zeros(32), np.sin(t[:-1]) * 15.0 + 8.0], 1)
    parts.append(ap.sweep(hook_ring[None], ap.circle_profile(3.0, 6), slot=iron_slot, closed_path=True, caps=False))
    return merge(parts)


def dinghy(length, slot_hull, slot_rail, slot_belly, rng):
    """A small boat for davits (bow +X), keel at z = 0."""
    from .airship_hull import HullModel
    hp = {"length": length, "beam": length * 0.32, "depth": length * 0.2, "section_family": "round", "sheer_aft": 0.05,
          "sheer_fore": 0.07, "rail": {"height": length * 0.2 * 0.35, "bulwark": length * 0.2 * 0.35},
          "stem": {"rake_deg": 25}, "stern": {"transom_rake_deg": 12, "counter_overhang": 0.0},
          "curves": {"half_breadth": [[0, 0.6], [0.3, 1.0], [0.7, 0.9], [1.0, 0.0]], "depth": [[0, 0.8], [0.5, 1.0], [1.0, 0.9]]}}
    m = HullModel(hp)
    ts = m.stations(30)
    g = m.surface(ts, 24)
    outer = ap.grid(g, slot_hull)
    inner = ap.grid(g - ap.unit(np.cross(np.gradient(g, axis=1), np.gradient(g, axis=0))) * 3.0, slot_hull, flip=True)
    star = merge([outer, inner])
    mesh = merge([star, star.copy().mirror("y")])
    rail = np.vstack([g[:, -1], (g[::-1, -1] * [1, -1, 1])])
    mesh = merge([mesh, ap.tube(rail, 2.5, 6, slot=slot_rail)])
    seats = [[x, 0, float(m.deck(0.5)) - 15.0] for x in (-length * 0.2, length * 0.1)]
    mesh = merge([mesh, ap.boxes(seats, [18.0, length * 0.28, 3.0], None, slot_rail)])
    mesh.translate([0, 0, -float(m.keel(0.5))])
    return mesh


def davit(height, reach, slot):
    """A curved iron davit arm rising from z = 0 and reaching out along +Y."""
    t = np.linspace(0.0, 1.0, 10)
    pts = np.stack([np.zeros(10), reach * smoothstep(0.3, 1.0, t) ** 1.2, height * np.sin(t * np.pi * 0.55) / math.sin(np.pi * 0.55)], 1)
    return ap.tube(pts, 5.0, 8, slot=slot), pts[-1]


# ------------------------------------------------------------------------------ figureheads

def _limb(a, b, chord, thick, up=(0.0, 0.0, 1.0)):
    """A flattened ellipsoid from a to b (an SDF), chord across, thick along `up`: a wing
    section or a tail feather."""
    a, b = np.asarray(a, np.float64), np.asarray(b, np.float64)
    r = ap.frame(b - a, up)                    # columns: along, across, up
    e = sdf.ellipsoid((float(np.linalg.norm(b - a)) / 2.0, chord / 2.0, thick / 2.0))
    return e.rotate(r).translate((a + b) / 2.0)


def figurehead(kind, size, slot, accent_slot=None, voxel=None):
    """An SDF bird carving, head towards +X, its back at the origin (where it meets the stem),
    meshed with surface nets. kind: kittiwake | gannet | albatross (skua uses the gull)."""
    s = size / 160.0
    E, C, U = sdf.ellipsoid, sdf.capsule, sdf.smooth_union

    def beak(base, direction, length, radius):
        d = ap.unit(direction)
        return sdf.capped_cone(length / 2.0, radius, radius * 0.18).rotate(ap.z_to(d)).translate(np.asarray(base) + d * length / 2.0)

    accent_x = 1e9
    if kind == "gannet":
        body = E((70 * s, 22 * s, 24 * s), (20 * s, 0, -10 * s))
        neck = C((70 * s, 0, -12 * s), (115 * s, 0, -26 * s), 13 * s)
        head = E((22 * s, 13 * s, 14 * s), (125 * s, 0, -28 * s))
        bk = beak((142 * s, 0, -32 * s), (0.95, 0, -0.32), 40 * s, 6 * s)
        wings = []
        for side in (-1.0, 1.0):
            wings.append(_limb((40 * s, side * 18 * s, 2 * s), (-40 * s, side * 30 * s, 6 * s), 34 * s, 8 * s, (0, -side * 0.3, 1)))
            wings.append(_limb((-30 * s, side * 30 * s, 6 * s), (-95 * s, side * 22 * s, 10 * s), 22 * s, 6 * s, (0, -side * 0.3, 1)))
        tail = _limb((-50 * s, 0, 2 * s), (-95 * s, 0, 6 * s), 18 * s, 5 * s)
        shape = U(body, neck, head, bk, *wings, tail, k=7 * s)
        accent_x = 98 * s
    elif kind == "albatross":
        body = E((60 * s, 26 * s, 26 * s), (0, 0, 0))
        neck = C((40 * s, 0, 4 * s), (82 * s, 0, 14 * s), 15 * s)
        head = E((22 * s, 15 * s, 16 * s), (92 * s, 0, 18 * s))
        bk = beak((108 * s, 0, 14 * s), (0.97, 0, -0.2), 36 * s, 7 * s)
        wings = []
        for side in (-1.0, 1.0):
            shoulder = np.array([10 * s, side * 20 * s, 10 * s])
            elbow = np.array([-25 * s, side * 120 * s, 18 * s])
            tip = np.array([-90 * s, side * 230 * s, 4 * s])
            wings.append(_limb(shoulder, elbow, 46 * s, 9 * s, (0, 0, 1)))
            wings.append(_limb(elbow - (elbow - shoulder) * 0.1, tip, 34 * s, 7 * s, (0, 0, 1)))
        tail = _limb((-45 * s, 0, 2 * s), (-90 * s, 0, 0), 30 * s, 6 * s)
        shape = U(body, neck, head, bk, *wings, tail, k=8 * s)
    else:   # kittiwake (and skua): a gull with half-raised wings swept back along the hull
        body = E((55 * s, 22 * s, 22 * s), (0, 0, 0))
        neck = C((35 * s, 0, 5 * s), (62 * s, 0, 16 * s), 13 * s)
        head = sdf.sphere(19 * s, (72 * s, 0, 20 * s))
        bk = beak((86 * s, 0, 17 * s), (0.95, 0, -0.25), 28 * s, 5.5 * s)
        wings = []
        for side in (-1.0, 1.0):
            shoulder = np.array([15 * s, side * 18 * s, 12 * s])
            wrist = np.array([-35 * s, side * 55 * s, 45 * s])
            tip = np.array([-115 * s, side * 48 * s, 62 * s])
            wings.append(_limb(shoulder, wrist, 36 * s, 8 * s, (0, -side * 0.6, 1)))
            wings.append(_limb(wrist - (wrist - shoulder) * 0.1, tip, 24 * s, 6 * s, (0, -side * 0.6, 1)))
        tail = _limb((-40 * s, 0, 4 * s), (-80 * s, 0, 8 * s), 26 * s, 5 * s)
        shape = U(body, neck, head, bk, *wings, tail, k=7 * s)
    v = voxel or max(1.2, size / 75.0)
    mesh = mesher.mesh_sdf(shape, v, slot=slot, project_steps=2)
    mesh.colors[:, 2] = 0.5
    if accent_slot and accent_x < 1e8:
        fc = mesh.positions[mesh.faces].mean(axis=1)
        head_faces = fc[:, 0] > accent_x
        mesh.slot_names = [slot, accent_slot]
        mesh.face_slots = head_faces.astype(np.int32)
    return mesh


def scroll_head(size, slot):
    """A gilt volute scroll pair (head of a stem), centred at the origin, spirals in the XZ plane
    on either side of the stem."""
    parts = []
    t = np.linspace(0.0, 3.6 * np.pi, 60)
    r = size * 0.5 * np.exp(-0.18 * t)
    for side in (-1.0, 1.0):
        pts = np.stack([r * np.cos(t), np.full(60, side * size * 0.12), r * np.sin(t)], 1)
        parts.append(ap.tube(pts, size * 0.06, 8, slot=slot, scale=np.linspace(1.0, 0.5, 60)))
    return merge(parts)
