"""arch_kit's grown pieces for Hush, Thistlewind's elven capital (GDD continent-04: "grown, not
built": spirals, lobes, rings, no right angles, walls thickening at the base like a reef, round
or oval windows set in lobes, thin twisted spires that branch at the top like fulgurite). No
generator kind here; they register into arch_kit.PIECES.

- coral_pod_house: an SDF sculpt (surface nets): a hollow pod with lobes, a flared reef foot,
  growth bands every 20-40 cm, a porous skin, an oval door and round windows with grown lips,
  storm-glass panes and a gauze curtain.
- coral_bridge: an arched coral bridge, lofted along its span and displaced (lobed parapets,
  growth bands, flared feet in the water). It is long (30-70 m), so a loft keeps it seamless
  where a voxel grid would be too coarse.
- lantern_spire: twisted storm-glass strands round a vein-light core on a coral footing,
  branching at the top into a fulgurite crown with a copper-tipped rod.

Coral faces are split between Coral_Bone and Coral_Rose patches (the GDD's rose breaks up the
bone white); colour B carries the same patch noise for the material's own variation.
"""
import math

import numpy as np

from .. import mesher, sdf
from .. import parametric as pm
from ..mesh import merge, smoothstep
from ..noise import Noise
from . import airship_parts as ap
from . import arch_bake as B
from .arch_kit import piece


def _rose_patches(mesh, seed, share=0.3, scale=180.0, bone="Coral_Bone", rose="Coral_Rose"):
    """Split faces between the bone and rose families by a patch noise (face centroids)."""
    n = Noise(seed + 61)
    c = mesh.positions[mesh.faces].mean(axis=1)
    v = n.fbm3(c, 1.0 / scale, 3)
    thresh = np.quantile(v, 1.0 - share) if len(v) else 0.0
    mesh.slot_names = [bone, rose]
    mesh.face_slots = (v > thresh).astype(np.int32)
    vb = n.fbm3(mesh.positions, 1.0 / scale, 3)
    mesh.colors[:, 2] = np.clip(0.5 + vb, 0.0, 1.0)
    return mesh


def _ellipse_cylinder_x(p, centre_yz, a, b):
    """Distance-like field of an elliptic cylinder along X (semi-axes a in Y, b in Z)."""
    y = (p[:, 1] - centre_yz[0]) / a
    z = (p[:, 2] - centre_yz[1]) / b
    return (np.sqrt(y * y + z * z) - 1.0) * min(a, b)


def _local(p, origin, yaw_deg):
    """Points in a frame at origin turned by yaw (local +X = the yaw direction)."""
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    q = p - np.asarray(origin, np.float64)
    return np.stack([q[:, 0] * c + q[:, 1] * s, -q[:, 0] * s + q[:, 1] * c, q[:, 2]], 1)


@piece("coral_pod_house")
def coral_pod_house(spec, p, st, slots):
    """A Hush pod-house (GDD: 5-7 m across, 4-6 m tall, an oval door 1.2 x 2.2 m, round windows
    0.6-0.9 m, one or two lobes on larger homes). The door faces +X. Fields: diameter_cm,
    height_cm, wall_cm, lobes [{"bearing_deg", "distance_cm", "diameter_cm", "height_cm"}],
    windows [{"bearing_deg", "z_cm", "diameter_cm"}], door {"width_cm", "height_cm"},
    band_cm (growth band spacing), voxel_cm."""
    dia = float(p.get("diameter_cm", 620.0))
    hgt = float(p.get("height_cm", 520.0))
    wall = float(p.get("wall_cm", 26.0))
    r = dia / 2.0
    lobes = p.get("lobes", [{"bearing_deg": 140.0, "distance_cm": r * 0.95, "diameter_cm": dia * 0.62, "height_cm": hgt * 0.72},
                            {"bearing_deg": 228.0, "distance_cm": r * 0.85, "diameter_cm": dia * 0.5, "height_cm": hgt * 0.6}])
    windows = p.get("windows", [{"bearing_deg": 48.0, "z_cm": 175.0, "diameter_cm": 80.0}, {"bearing_deg": -42.0, "z_cm": 160.0, "diameter_cm": 70.0},
                                {"bearing_deg": 140.0, "z_cm": 150.0, "diameter_cm": 62.0, "lobe": 0}, {"bearing_deg": 10.0, "z_cm": 360.0, "diameter_cm": 60.0},
                                {"bearing_deg": 228.0, "z_cm": 140.0, "diameter_cm": 60.0, "lobe": 1}])
    door = p.get("door", {"width_cm": 120.0, "height_cm": 220.0})
    band = float(p.get("band_cm", 28.0))
    noise = Noise(spec.seed + 3)
    warp = Noise(spec.seed + 5)

    pods = [((0.0, 0.0), r, hgt)]
    for lb in lobes:
        a = math.radians(lb["bearing_deg"])
        d = float(lb["distance_cm"])
        pods.append(((d * math.cos(a), d * math.sin(a)), float(lb["diameter_cm"]) / 2.0, float(lb["height_cm"])))
    shapes = []
    for (cx, cy), pr, ph in pods:
        # An egg: widest at 40% of its height, a rounded crown, a little lean.
        e = sdf.ellipsoid((pr, pr * 0.96, ph * 0.56), (cx, cy, ph * 0.44))
        shapes.append(e)
    outer = sdf.union(*shapes, k=90.0) if len(shapes) > 1 else shapes[0]
    foot = sdf.capped_cone(45.0, r * 1.12, r * 0.86, (0.0, 0.0, 5.0))
    outer = sdf.union(outer, foot, k=70.0)
    outer_fn = outer.fn

    def lumpy(q):
        # Lobed growth, bands every band_cm (warped), a porous skin.
        w = warp.fbm3(q, 1.0 / 220.0, 2) * 18.0
        bands = 1.6 * (np.abs(np.sin(np.pi * (q[:, 2] + w) / band)) - 0.64)
        lobe = 9.0 * noise.fbm3(q, 1.0 / 140.0, 3)
        pores = 0.7 * noise.fbm3(q, 1.0 / 9.0, 2)
        return lobe + bands + pores

    def shell(q):
        d = outer_fn(q) + lumpy(q)
        thick = wall * (1.0 + 1.4 * smoothstep(80.0, 0.0, q[:, 2]))      # thicker at the base, like a reef
        return np.maximum(d, -(d + thick))
    lo, hi = outer.bounds
    body = sdf.SDF(shell, (lo - 25.0, hi + 25.0))
    # Openings with grown lips.
    cuts = []
    lips = []
    dw, dh = float(door["width_cm"]), float(door["height_cm"])
    x_door = r * 0.98

    def door_cut(q):
        d = _ellipse_cylinder_x(q, (0.0, dh * 0.5 + 6.0), dw / 2.0, dh / 2.0)
        return np.maximum(d, -(q[:, 0] - x_door * 0.3))
    cuts.append(door_cut)

    def door_lip(q):
        d2 = np.abs(_ellipse_cylinder_x(q, (0.0, dh * 0.5 + 6.0), dw / 2.0 + 7.0, dh / 2.0 + 7.0))
        dx = q[:, 0] - x_door
        return np.sqrt(d2 * d2 + dx * dx * 0.5) - 9.0
    lips.append(door_lip)
    glass = []
    for wnd in windows:
        b = float(wnd["bearing_deg"])
        zc = float(wnd["z_cm"])
        wr = float(wnd["diameter_cm"]) / 2.0
        idx = int(wnd.get("lobe", -1)) + 1
        (cx, cy), pr, ph = pods[idx]
        # Find the pod's surface along the bearing at that height.
        rz = ph * 0.56
        zz = (zc - ph * 0.44) / rz
        rad = pr * math.sqrt(max(1.0 - zz * zz, 0.05))
        a = math.radians(b)
        origin = np.array([cx + math.cos(a) * rad * 0.5, cy + math.sin(a) * rad * 0.5, zc])

        def wcut(q, origin=origin, b=b, wr=wr):
            ql = _local(q, origin, b)
            return np.maximum(np.hypot(ql[:, 1], ql[:, 2]) - wr, -ql[:, 0])

        def wlip(q, origin=origin, b=b, wr=wr, rad=rad):
            ql = _local(q, origin, b)
            ring = np.hypot(ql[:, 1], ql[:, 2]) - (wr + 5.0)
            dx = ql[:, 0] - rad * 0.5
            return np.sqrt(ring * ring + dx * dx * 0.6) - 6.0
        cuts.append(wcut)
        lips.append(wlip)
        glass.append((origin, b, wr, rad))
    base_fn = body.fn

    def full(q):
        d = base_fn(q)
        for lip in lips:
            d = sdf._smin(d, lip(q), 8.0)
        for cut in cuts:
            d = np.maximum(d, -cut(q))
        return np.maximum(d, -q[:, 2] - 8.0)            # cut flat just below ground
    shape = sdf.SDF(full, (lo - 30.0, hi + 30.0))
    voxel = float(p.get("voxel_cm", 4.0))
    bounds = (np.array([lo[0] - 30.0, lo[1] - 30.0, -10.0]), hi + 30.0)
    mesh = mesher.mesh_sdf(shape, voxel, bounds, slot=slots["wall"], max_cells=420)
    pts, n = mesh.positions, mesh.normals
    ao = sdf.ambient_occlusion(shape, pts, n, 60.0, steps=4, strength=1.0)
    fine = sdf.ambient_occlusion(shape, pts, n, 8.0, steps=3, strength=0.9)
    convex = smoothstep(0.02, 0.25, sdf.convexity(shape, pts, voxel * 2.0) * 3.0)
    wet = 1.0 - smoothstep(0.0, 60.0, pts[:, 2] + 15.0 * noise.fbm3(pts, 1.0 / 60.0, 2))
    mesh.colors[:, 0] = np.clip(ao * (0.55 + 0.45 * fine), 0.0, 1.0)
    mesh.colors[:, 1] = convex
    mesh.colors[:, 3] = np.clip(np.maximum(wet, 0.7 * (1.0 - fine)), 0.0, 1.0)
    _rose_patches(mesh, spec.seed, float(p.get("rose_share", 0.28)), bone=slots["wall"], rose=slots["trim"])
    parts = [mesh]
    # Storm-glass panes in the windows, a gauze curtain in the door.
    for origin, b, wr, rad in glass:
        t = np.linspace(0, 2 * np.pi, 25)
        disc = np.stack([np.full(25, rad * 0.5 - 6.0), wr * 1.05 * np.cos(t), wr * 1.05 * np.sin(t)], 1)
        m = ap.polygon_cap(disc[:-1], [1.0, 0.0, 0.0], slot=slots["glass"])
        m = merge([m, m.copy().flip()])
        m.rotate("z", b).translate(origin)
        m.colors[:, 0] = 0.8
        parts.append(m)
    ts = np.linspace(0.0, 1.0, 9)
    zs_ = np.linspace(8.0, dh + 4.0, 12)
    sheet = np.array([[[x_door - 22.0 + 4.0 * math.sin(7.0 * t + 0.4 * z / 30.0), (t - 0.5) * (dw + 6.0) * math.sqrt(max(1.0 - ((z - dh / 2 - 6) / (dh / 2 + 4)) ** 2, 0.0)), z]
                       for t in ts] for z in zs_])
    curtain = ap.grid(sheet, slot=slots["door"])
    parts.append(merge([curtain, curtain.copy().flip()]))
    out = merge(parts)
    sockets = [B.socket("Door_0", (x_door, 0.0, 0.0), (0, 0, 0), "door"), B.socket("Top", (0.0, 0.0, hgt), (0, 0, 0), "attach")]
    for k, (origin, b, wr, rad) in enumerate(glass):
        sockets.append(B.socket(f"Light_{k}", (origin[0], origin[1], origin[2]), (0, b, 0), "light"))
    return out, sockets, {"collision": "complex", "batter": False, "baked": True, "extras": {"voxel_cm": voxel}}


@piece("coral_bridge")
def coral_bridge(spec, p, st, slots):
    """An arched coral bridge between Hush's rings (GDD: 6 m wide, spans of 30-70 m, 4 m clearance so
    canoes pass under). Spans along Y; Z = 0 is high water; the decks at both ends meet the ring
    causeways at deck_end_cm. Fields: span_cm, width_cm, clearance_cm, deck_end_cm,
    parapet_cm (lobed, 70), landing_cm (each end), thickness_cm (at the crown)."""
    span = float(p.get("span_cm", 4000.0))
    width = float(p.get("width_cm", 600.0))
    clear = float(p.get("clearance_cm", 400.0))
    deck_end = float(p.get("deck_end_cm", 150.0))
    par = float(p.get("parapet_cm", 70.0))
    land = float(p.get("landing_cm", 300.0))
    crown_t = float(p.get("thickness_cm", 95.0))
    noise = Noise(spec.seed + 7)
    half = span / 2.0 + land
    n_st = int(2 * half / 7.0)
    ys = np.linspace(-half, half, n_st)
    # The arch springs from grown abutments: open water under the middle 80% of the span.
    s_open = np.abs(ys) / (0.8 * span / 2.0)
    soffit = clear * np.clip(1.0 - s_open ** 2.0, 0.0, 1.0) ** 0.75
    soffit = np.where(s_open >= 1.0, -120.0, soffit)
    crown = clear + crown_t
    deck = crown - (crown - deck_end) * np.clip(np.abs(ys) / half, 0, 1) ** 2.4
    deck = np.maximum(deck, soffit + crown_t * 0.8)
    # Lobed parapet heights and a flare of the section towards the feet.
    lobe = par * (0.82 + 0.3 * (0.5 + 0.5 * np.cos(2 * np.pi * ys / 160.0)) ** 2 + 0.08 * noise.fbm2(ys / 90.0, 0.3 * np.ones_like(ys), 1.0, 2))
    flare = 1.0 + 0.45 * smoothstep(0.7, 1.15, np.abs(ys) / (span / 2.0))
    # Grown ribs down the spandrels, one every rib_cm, like the segments of a reef growing out.
    rib = float(p.get("rib_cm", 320.0))
    ribs = 22.0 * (0.5 + 0.5 * np.cos(2 * np.pi * ys / rib)) ** 3
    pt = 32.0
    rows = []
    k_round = 7
    for i, y in enumerate(ys):
        w2 = width / 2.0 * flare[i]
        wr = w2 + ribs[i]
        zb, zt, zp = soffit[i], deck[i], deck[i] + lobe[i]
        pts = []
        # Soffit, convex across the width.
        for t in np.linspace(-1.0, 1.0, 13):
            pts.append([t * w2 * 0.98, zb - 28.0 * (1.0 - t * t)])
        # Outer side up to the parapet, rounded top, inner face down to the deck, deck across.
        side = [[w2 + (wr - w2) * math.sin(math.pi * f) ** 0.7, zb + (zt - zb) * f] for f in np.linspace(0.08, 1.0, 8)]
        top = [[w2 - pt * (0.5 - 0.5 * math.cos(math.pi * f)), zp + pt * 0.35 * math.sin(math.pi * f)] for f in np.linspace(0.0, 1.0, k_round)]
        inner = [[w2 - pt, zt + (zp - zt) * f] for f in np.linspace(0.85, 0.05, 4)]
        deck_pts = [[t * (w2 - pt - 6.0), zt + 3.0 * (1.0 - t * t)] for t in np.linspace(1.0, -1.0, 9)]
        right = side + top + inner
        left = [[-x, z] for x, z in right[::-1]]
        pts += right + deck_pts + left
        rows.append(np.array(pts))
    prof_n = len(rows[0])
    grid = np.zeros((n_st, prof_n, 3))
    for i, y in enumerate(ys):
        grid[i, :, 0] = rows[i][:, 0]
        grid[i, :, 1] = y
        grid[i, :, 2] = rows[i][:, 1]
    body = ap.grid(grid, slot=slots["wall"], wrap=True)
    # Displace along the normals: growth bands along the span, lobes, pores.
    body.compute_normals(70.0)
    q = body.positions
    w = noise.fbm3(q, 1.0 / 260.0, 2) * 20.0
    bands = 1.8 * (np.abs(np.sin(np.pi * (q[:, 2] + w) / 26.0)) - 0.64)
    disp = 13.0 * noise.fbm3(q, 1.0 / 170.0, 3) + bands + 0.8 * noise.fbm3(q, 1.0 / 10.0, 2)
    walk = body.normals[:, 2] > 0.8
    disp = np.where(walk & (q[:, 2] > deck_end - 5.0) & (np.abs(q[:, 0]) < width / 2 - pt - 4.0), disp * 0.2, disp)
    body.positions = q + body.normals * disp[:, None]
    body.compute_normals(70.0)
    # Close the ends below the landings (caps).
    for end in (0, n_st - 1):
        ring = grid[end] + 0.0
        cap = ap.polygon_cap(ring, [0.0, -1.0 if end == 0 else 1.0, 0.0], slot=slots["wall"])
        body = merge([body, cap])
    if body.volume() < 0:
        body.flip()
    ao = body.ambient_occlusion(120.0, steps=4, strength=1.0) * (0.6 + 0.4 * body.ambient_occlusion(14.0, steps=3, strength=0.9))
    convex = body.convexity(smoothing=1)
    body.colors[:, 0] = ao
    body.colors[:, 1] = smoothstep(0.02, 0.3, convex * 4.0)
    body.colors[:, 3] = 1.0 - smoothstep(-20.0, 70.0, body.positions[:, 2] + 20.0 * noise.fbm3(body.positions, 1.0 / 80.0, 2))
    _rose_patches(body, spec.seed, 0.25, scale=260.0, bone=slots["wall"], rose=slots["trim"])
    sockets = [B.socket("End_W", (0.0, -half, deck_end), (0, 0, 0), "snap"), B.socket("End_E", (0.0, half, deck_end), (0, 0, 0), "snap"),
               B.socket("Crown", (0.0, 0.0, crown), (0, 0, 0), "level"), B.socket("Water", (0.0, 0.0, 0.0), (0, 0, 0), "level")]
    return body, sockets, {"collision": "complex", "batter": False, "baked": True, "extras": {"clearance_cm": clear, "span_cm": span}}


@piece("lantern_spire")
def lantern_spire(spec, p, st, slots):
    """A Hush street lantern-spire (GDD: 0.4 m thick, 6 m tall, twisted storm-glass with a
    vein-light core; it acts as a lightning rod). Fields: height_cm, thickness_cm, strands,
    turns, crown_cm, branches."""
    h = float(p.get("height_cm", 600.0))
    thick = float(p.get("thickness_cm", 40.0))
    strands = int(p.get("strands", 3))
    turns = float(p.get("turns", 1.6))
    crown = float(p.get("crown_cm", 70.0))
    branches = int(p.get("branches", 3))
    rng = np.random.default_rng(spec.seed)
    glass, core, copper, bronze = slots.get("spire_glass", "Glass_Storm"), slots["glow"], slots.get("rod", "Metal_Copper"), slots["metal"]
    parts = []
    foot_h = 45.0
    # Coral footing: a lumpy turned base.
    t = np.linspace(0.0, 1.0, 14)
    prof = np.stack([thick * (0.95 - 0.45 * t ** 0.8) * (1.0 + 0.06 * np.sin(9 * t)), foot_h * t], 1)
    foot = pm.lathe(np.vstack([[[0.0, 0.0]], prof, [[0.0, foot_h]]]), 40, slot=slots["wall"], crease_deg=60.0)
    nz = Noise(spec.seed + 2)
    foot.positions += foot.normals * (3.0 * nz.fbm3(foot.positions, 1.0 / 14.0, 3))[:, None]
    foot.compute_normals(70.0)
    parts.append(foot)
    # The core rod of vein-light.
    top = h - crown
    parts.append(ap.tube(np.array([[0.0, 0.0, foot_h - 5.0], [0.0, 0.0, top + 10.0]]), thick * 0.14, 12, slot=core))
    # Twisted strands.
    zs = np.linspace(foot_h - 8.0, top, 60)
    rr = thick * 0.3 * (1.0 + 0.15 * np.sin(np.pi * (zs - foot_h) / (top - foot_h)))
    tips = []
    for k in range(strands):
        a0 = 2 * np.pi * k / strands
        a = a0 + 2 * np.pi * turns * (zs - zs[0]) / (top - zs[0])
        path = np.stack([rr * np.cos(a), rr * np.sin(a), zs], 1)
        scale = np.linspace(1.15, 0.85, len(zs))
        parts.append(ap.tube(path, thick * 0.16, 9, slot=glass, scale=scale))
        tips.append((path[-1], a[-1]))
    # Fulgurite crown: each strand branches out and up, tips of copper.
    for k, (p0, a) in enumerate(tips):
        for j in range(branches):
            spread = a + (j - (branches - 1) / 2.0) * 0.55 + rng.normal(0, 0.1)
            out = np.array([math.cos(spread), math.sin(spread), 0.0])
            length = crown * rng.uniform(0.7, 1.0)
            pts = np.array([p0, p0 + out * length * 0.2 + [0, 0, length * 0.35], p0 + out * length * 0.45 + [0, 0, length * 0.75],
                            p0 + out * length * 0.55 + [0, 0, length]])
            parts.append(ap.tube(pts, thick * 0.07, 6, slot=glass, smooth=4, scale=np.linspace(1.0, 0.35, 13)))
            tip = pts[-1]
            parts.append(ap.tube(np.stack([tip - [0, 0, 2.0], tip + out * 2.0 + [0, 0, 12.0]]), thick * 0.03, 5, slot=copper))
    parts.append(ap.tube(np.array([[0.0, 0.0, top], [0.0, 0.0, h + 25.0]]), thick * 0.05, 8, slot=copper, scale=np.array([1.0, 0.4])))
    # Two white-bronze bands binding the strands.
    for z in (foot_h + 20.0, top - 25.0):
        ring_r = float(np.interp(z, zs, rr)) + thick * 0.16
        ring = pm.lathe([[ring_r - 1.0, z - 4.0], [ring_r + 1.5, z - 4.0], [ring_r + 1.5, z + 4.0],
                                                                         [ring_r - 1.0, z + 4.0]], 24, slot=bronze, crease_deg=50.0)
        parts.append(ring)
    m = merge(parts)
    sockets = [B.socket("Light_0", (0.0, 0.0, h * 0.55), (0, 0, 0), "light"), B.socket("Rod", (0.0, 0.0, h + 25.0), (0, 0, 0), "attach")]
    return m, sockets, {"collision": "simple", "batter": False, "ao_small": 3.0, "ao_large": 25.0}
