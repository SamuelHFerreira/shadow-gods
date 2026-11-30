"""Headwear for the gear kit (characters review section 7, H-): helmets, hats, hoods, caps.

All pieces use the head frame (gear_body.FRAMES["head"]): origin in the middle of the skull at
about eye level, X forward (the face), Y right, Z up. Manny's head in that frame (gear_body
measures it): crown at about z = +12, chin at -12, face at x = +9, back of the skull at x = -10,
half-width 8. Brims and crowns are sized from the review's catalogue.
"""
import math

import numpy as np

from .. import parametric as pm
from .. import sdf
from ..mesh import merge, rotation_matrix, smoothstep
from ..mesher import mesh_sdf
from ..noise import Noise
from .gear import grid_surface, part, piece, place, radial_surface, rivet, tube

# Manny's skull in the head frame (refined from the measured body in gear_body; these are the
# fallbacks the builders use for sizing).
HEAD = {"rx": 10.0, "ry": 8.3, "top": 12.0, "chin": -12.5, "face_x": 9.2, "back_x": -10.0, "cx": -0.4}


def head_sdf(grow=0.0):
    """A smooth stand-in for the mannequin's head: cranium, face and jaw (cm, head frame)."""
    cranium = sdf.ellipsoid((HEAD["rx"] + grow, HEAD["ry"] + grow, 11.5 + grow), (HEAD["cx"], 0.0, 1.0))
    face = sdf.ellipsoid((7.5 + grow, 6.6 + grow, 9.5 + grow), (2.2, 0.0, -4.5))
    jaw = sdf.ellipsoid((5.5 + grow, 5.8 + grow, 4.5 + grow), (3.5, 0.0, -9.0))
    neck = sdf.capsule((-1.5, 0.0, -8.0), (-2.5, 0.0, -24.0), 5.6 + grow)
    return sdf.union(cranium, face, jaw, neck, k=3.0)


def _mesh(shape, voxel, slot, bounds=None):
    return mesh_sdf(shape, voxel, bounds=bounds, slot=slot, project_steps=2)


def _slot_faces(mesh, mask_fn, slot):
    """Move the faces whose centroid satisfies mask_fn(centroids) -> bool into slot."""
    centroids = mesh.positions[mesh.faces].mean(axis=1)
    sel = mask_fn(centroids)
    if not sel.any():
        return mesh
    if slot not in mesh.slot_names:
        mesh.slot_names.append(slot)
    mesh.face_slots[sel] = mesh.slot_names.index(slot)
    return mesh


# ------------------------------------------------------------------------------- tricorn (H-11)

TRICORN = {
    "crown_rx": 10.6, "crown_ry": 9.3, "crown_height": 12.5,
    "brim_width": 12.0,           # unfolded brim from the crown band to the edge
    "corner_radius": 20.5,        # plan radius at the three corners (40-41 cm corner to corner)
    "side_flap": 7.5, "back_flap": 9.0, "lean_deg": 12.0, "corner_curl_deg": 24.0,
    "corner_dip": 1.6, "corner_sharpness": 2.6,
    "seat_z": 5.0, "tilt_deg": 5.0, "thickness": 0.5, "bead": 0.4, "braid": True, "cockade": True,
    "torn": False, "crushed": 0.0, "scale": 1.0,
}


@piece("tricorn", TRICORN, {"felt": "Cloth_Navy", "braid": "Metal_Gilt", "cockade": "Cloth_Crimson"},
       "H-11 tricorn: domed crown, brim folded into three flaps that lean out, corners curling, braid and cockade")
def tricorn(p, roles, rng):
    W = p["brim_width"]
    segments = 96
    theta = 2.0 * math.pi * np.arange(segments + 1) / segments
    corner = np.abs(np.cos(1.5 * theta)) ** p["corner_sharpness"]          # 1 at the corners (0, 120, 240 deg)
    back = smoothstep(0.35, 1.0, -np.cos(theta))                           # the back flap stands taller
    flap = p["side_flap"] + (p["back_flap"] - p["side_flap"]) * back
    fold = W - flap * (1.0 - corner) - 2.5 * corner                        # where the brim turns up
    phi_side = math.radians(90.0 - p["lean_deg"])
    phi = phi_side + (math.radians(p["corner_curl_deg"]) - phi_side) * corner
    n_s = 22
    s = np.linspace(0.0, W, n_s)
    ss, ff = np.meshgrid(s, fold, indexing="ij")                           # (n_s, cols)
    ang = phi[None, :] * smoothstep(ff - 1.8, ff + 1.8, ss)
    ds = W / (n_s - 1)
    dr = np.cumsum(np.cos(ang) * ds, axis=0) - np.cos(ang[0]) * ds
    dz = np.cumsum(np.sin(ang) * ds, axis=0) - np.sin(ang[0]) * ds
    # Inner edge: the crown band (an ellipse).
    rx, ry = p["crown_rx"], p["crown_ry"]
    c, sn = np.cos(theta), np.sin(theta)
    r0 = 1.0 / np.sqrt((c / rx) ** 2 + (sn / ry) ** 2)
    r = r0[None, :] + dr
    z = dz - p["corner_dip"] * (corner ** 3)[None, :] * smoothstep(0.55 * W, W, ss)
    if p["torn"]:
        # One flap (front-left) slumps and frays.
        torn = np.exp(-((theta - math.radians(300.0)) ** 2) / 0.12)
        z = z - torn[None, :] * smoothstep(0.3 * W, W, ss) * 4.5
        r = r + torn[None, :] * smoothstep(0.3 * W, W, ss) * 1.5
    pts = np.stack([r * c[None, :], r * sn[None, :], z], axis=2)            # rows = s, cols = theta
    brim = grid_surface(pts, slot=roles["felt"], thickness=p["thickness"], crease_deg=75.0)
    # The grid faces (d theta) x (d s): with s outward and theta counter-clockwise seen from +Z
    # that is +Z on the flat brim, i.e. the upper face. Good.
    part(brim, rng)
    parts = [brim]
    edge = pts[-1]
    parts.append(part(tube(edge, p["bead"] + p["thickness"] * 0.5, roles["felt"], sides=6, samples=1, closed=True, smooth=False), rng))
    if p["braid"]:
        # A flat gilt braid lying just inside the edge on the upper face.
        inner = pts[-3] + grid_normal_rows(pts, -3) * (p["thickness"] * 0.5 + 0.12)
        braid = pm.loft(np.vstack([inner, inner[:1]]), pm.rounded_rect(1.2, 0.22, 0.1, 2), closed_path=False, caps=False,
                        slot=roles["braid"], crease_deg=60.0)
        parts.append(part(braid, rng))
    # Crown: a domed lathe on the elliptical band.
    h = p["crown_height"]
    prof = np.array([[1.0, -0.6], [1.0, 0.0], [1.02, h * 0.35], [0.98, h * 0.6], [0.88, h * 0.78], [0.68, h * 0.92],
                     [0.38, h * 0.99], [0.0, h]])
    prof = pm.catmull_rom(prof, 4)
    prof[0, 0], prof[-1, 0] = 1.0, 0.0

    def crown_r(tt, zz):
        base = 1.0 / np.sqrt((np.cos(tt) / rx) ** 2 + (np.sin(tt) / ry) ** 2)
        k = np.interp(zz, prof[:, 1], prof[:, 0])
        dent = 1.0 - p["crushed"] * 0.18 * np.exp(-((tt - math.pi) ** 2) / 0.5) * smoothstep(h * 0.5, h, zz)
        pinch = 1.0 - 0.06 * smoothstep(h * 0.55, h, zz) * np.cos(tt) ** 2      # a soft front-to-back crease
        return base * k * dent * pinch
    crown = radial_surface(prof[:, 1], crown_r, 64, roles["felt"], crease_deg=80.0, theta0=0.0)
    parts.append(part(crown, rng))
    if p["cockade"]:
        # On the left flap: a pleated rosette with a button.
        t_c = math.radians(-60.0)
        col = int(round((t_c % (2 * math.pi)) / (2 * math.pi) * segments))
        k = int(n_s * 0.72)
        centre = pts[k, col]
        normal = grid_normal_rows(pts, k)[col]
        rosette = pm.lathe([[0.0, 0.0], [3.0, 0.0], [3.0, 0.5], [1.2, 0.9], [0.0, 0.9]], 24, slot=roles["cockade"],
                           modulate=lambda tt, zz, rr: 1.0 + 0.07 * np.cos(tt * 12.0) * (rr > 1.5))
        parts.append(part(place(rosette, centre + normal * 0.2, normal, (0, 0, 1)), rng))
        button = pm.lathe([[0.0, 0.0], [0.9, 0.0], [0.85, 0.5], [0.0, 0.8]], 12, slot=roles["braid"])
        parts.append(part(place(button, centre + normal * 1.0, normal, (0, 0, 1)), rng))
    hat = merge(parts)
    hat.transform(np.diag([p["scale"]] * 3))
    hat.rotate("y", p["tilt_deg"])                     # front corner down
    hat.translate((0.5, 0.0, p["seat_z"]))
    return hat


def grid_normal_rows(pts, row):
    du = np.gradient(pts, axis=1)
    dv = np.gradient(pts, axis=0)
    n = np.cross(du[row], dv[row])
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)


# --------------------------------------------------------------------------- lathe hats

def _hat_crown(rx, ry, height, slot, profile=None, segments=56, flat_top=0.0):
    prof = np.asarray(profile if profile is not None else
                      [[1.0, -0.6], [1.0, 0.0], [1.0, height * 0.6], [0.97, height * 0.85], [0.85, height * 0.97], [0.0, height]],
                      np.float64)
    prof = pm.catmull_rom(prof, 4)
    prof[0, 0], prof[-1, 0] = prof[0, 0], 0.0

    def rfn(tt, zz):
        base = 1.0 / np.sqrt((np.cos(tt) / rx) ** 2 + (np.sin(tt) / ry) ** 2)
        return base * np.interp(zz, prof[:, 1], prof[:, 0])
    return radial_surface(prof[:, 1], rfn, segments, slot, crease_deg=80.0)


def _brim(inner_rx, inner_ry, outer_fn, z_fn, slot, thickness=0.5, segments=72, rows=12):
    """A brim ring: inner edge on the band ellipse, outer radius outer_fn(theta), height
    z_fn(theta, s) with s 0..1 from band to edge."""
    theta = 2.0 * math.pi * np.arange(segments + 1) / segments
    c, sn = np.cos(theta), np.sin(theta)
    r0 = 1.0 / np.sqrt((c / inner_rx) ** 2 + (sn / inner_ry) ** 2)
    s = np.linspace(0.0, 1.0, rows)
    ss, tt = np.meshgrid(s, theta, indexing="ij")
    r = r0[None, :] + (outer_fn(theta)[None, :] - r0[None, :]) * ss
    z = z_fn(tt, ss)
    pts = np.stack([r * c[None, :], r * sn[None, :], z], 2)
    return grid_surface(pts, slot=slot, thickness=thickness, crease_deg=75.0), pts


KETTLE = {"crown_r": 11.0, "crown_height": 13.0, "brim_r": 21.0, "brim_slope_deg": 15.0, "seat_z": 4.0,
          "ribs": 4, "rust_band": False, "dent": 0.0}


@piece("kettle_hat", KETTLE, {"iron": "Metal_IronCast", "edge": "Metal_SteelBare", "liner": "Leather_Oiled"},
       "H-04 kettle hat: a riveted iron crown with a sloping, rolled brim (42 cm)")
def kettle_hat(p, roles, rng):
    R, H = p["crown_r"], p["crown_height"]
    prof = [[R, -0.5], [R, 0.0], [R * 0.99, H * 0.45], [R * 0.9, H * 0.75], [R * 0.62, H * 0.95], [R * 0.25, H * 1.02], [0.0, H * 1.03]]

    def rfn(tt, zz):
        prof_a = np.asarray(pm.catmull_rom(np.asarray(prof), 4))
        base = np.interp(zz, prof_a[:, 1], prof_a[:, 0])
        ridge = 1.0 + 0.035 * np.maximum(0.0, np.cos(tt * 2.0)) ** 8 * smoothstep(0.0, H * 0.8, zz)   # a raised comb fore and aft
        dent = 1.0 - p["dent"] * np.exp(-((tt - 2.2) ** 2) / 0.2) * np.exp(-((zz - H * 0.6) ** 2) / 8.0)
        return base * ridge * dent
    zs = pm.catmull_rom(np.asarray(prof), 4)[:, 1]
    crown = radial_surface(zs, rfn, 64, roles["iron"], crease_deg=70.0, close_top=True)
    parts = [part(crown, rng)]
    slope = math.tan(math.radians(p["brim_slope_deg"]))
    brim, pts = _brim(R - 0.2, R - 0.2, lambda t: np.full_like(t, p["brim_r"]),
                      lambda tt, ss: -ss * (p["brim_r"] - R) * slope - 0.2, roles["iron"], thickness=0.35, segments=64)
    parts.append(part(brim, rng))
    parts.append(part(tube(pts[-1], 0.55, roles["edge"], sides=6, samples=1, closed=True, smooth=False), rng))
    # Rivets around the crown's base and along the comb.
    for k in range(12):
        a = 2 * math.pi * k / 12
        pos = np.array([math.cos(a) * (R + 0.05), math.sin(a) * (R + 0.05), 1.2])
        parts.append(rivet(pos, (math.cos(a), math.sin(a), 0.0), 0.45, roles["edge"]))
    band = tube([[math.cos(a) * (R + 0.12), math.sin(a) * (R + 0.12), 1.2] for a in np.linspace(0, 2 * math.pi, 49)], 0.0, roles["iron"])
    hat = merge(parts)
    hat.translate((-0.4, 0.0, p["seat_z"]))
    return hat


TOPHAT = {"crown_rx": 10.4, "crown_ry": 9.2, "height": 18.0, "flare": 1.08, "brim_r": 15.0, "curl": 2.4, "seat_z": 6.0,
          "band_height": 3.2, "tilt_deg": -2.0}


@piece("top_hat", TOPHAT, {"felt": "Cloth_CharcoalWool", "band": "Cloth_Crimson", "buckle": "Metal_Gilt"},
       "H-18 top hat: a tall flaring crown, a brim curled up at the sides, a ribbon band and buckle")
def top_hat(p, roles, rng):
    H = p["height"]
    f = p["flare"]
    prof = [[1.0, -0.6], [1.0, 0.0], [0.97, H * 0.3], [0.99 * f, H * 0.8], [f, H * 0.97], [f * 0.96, H], [0.0, H + 0.4]]
    crown = _hat_crown(p["crown_rx"], p["crown_ry"], H, roles["felt"], profile=prof)
    rb = p["brim_r"]

    def outer(t):
        return rb * np.sqrt(1.0 / (1.0 + 0.18 * np.sin(t) ** 2))

    def z(tt, ss):
        side = np.sin(tt) ** 2
        return p["curl"] * side * ss ** 2.2 - 0.25 * np.cos(tt) * ss
    brim, pts = _brim(p["crown_rx"], p["crown_ry"], outer, z, roles["felt"], thickness=0.45)
    parts = [part(crown, rng), part(brim, rng)]
    parts.append(part(tube(pts[-1], 0.4, roles["felt"], sides=6, samples=1, closed=True, smooth=False), rng))
    band = _hat_crown(p["crown_rx"] + 0.25, p["crown_ry"] + 0.25, p["band_height"], roles["band"],
                      profile=[[1.0, 0.1], [1.0, p["band_height"] * 0.5], [1.0, p["band_height"]], [0.0, p["band_height"] + 0.01]])
    band.remove_degenerate(1e-6)
    keep = band.positions[band.faces].mean(axis=1)[:, 2] < p["band_height"] - 0.05
    parts.append(part(band.subset(keep), rng))
    buckle = pm.extrude(pm.rounded_rect(3.2, 2.6, 0.4, 2).points, 0.4, bevel=0.12, slot=roles["buckle"])
    hole = pm.extrude(pm.rounded_rect(2.0, 1.4, 0.3, 2).points, 0.5, bevel=0.0, slot=roles["band"])
    hole.translate((0, 0, 0.05))
    parts.append(part(place(buckle, (p["crown_rx"] + 0.4, 0.0, p["band_height"] * 0.5), (1, 0, 0), (0, 0, 1)), rng))
    parts.append(part(place(hole, (p["crown_rx"] + 0.42, 0.0, p["band_height"] * 0.5), (1, 0, 0), (0, 0, 1)), rng, ao=0.4))
    hat = merge(parts)
    hat.rotate("y", p["tilt_deg"])
    hat.translate((-0.3, 0.0, p["seat_z"]))
    return hat


WIDEHAT = {"crown_r": 9.8, "crown_height": 11.0, "brim_r": 24.0, "droop": 3.5, "seat_z": 5.0, "pinch": 0.12, "band": True,
           "tilt_deg": 4.0}


@piece("wide_hat", WIDEHAT, {"felt": "Cloth_CharcoalWool", "band": "Leather_Umber"},
       "H-20 wide felt or straw hat: a low pinched crown and a 48 cm brim drooping at the front and back")
def wide_hat(p, roles, rng):
    H = p["crown_height"]
    prof = [[1.0, -0.5], [1.0, 0.0], [0.98, H * 0.5], [0.9, H * 0.82], [0.7, H * 0.97], [0.0, H]]
    rx, ry = p["crown_r"] * 1.08, p["crown_r"] * 0.95

    def rfn(tt, zz):
        base = 1.0 / np.sqrt((np.cos(tt) / rx) ** 2 + (np.sin(tt) / ry) ** 2)
        prof_a = pm.catmull_rom(np.asarray(prof), 4)
        k = np.interp(zz, prof_a[:, 1], prof_a[:, 0])
        pinch = 1.0 - p["pinch"] * smoothstep(H * 0.4, H, zz) * np.exp(-((np.abs(np.sin(tt)) - 0.95) ** 2) / 0.02) * (np.cos(tt) > 0)
        return base * k * pinch
    zs = pm.catmull_rom(np.asarray(prof), 4)[:, 1]
    crown = radial_surface(zs, rfn, 64, roles["felt"], crease_deg=80.0, close_top=True)
    n = Noise(int(rng.integers(1 << 30)))

    def z(tt, ss):
        fore_aft = np.cos(tt) ** 2
        wobble = 0.6 * n.noise3(np.cos(tt) * 2.0, np.sin(tt) * 2.0, ss * 0.5) * ss
        return -p["droop"] * fore_aft * ss ** 1.8 + 0.8 * (1 - fore_aft) * ss ** 2 + wobble
    brim, pts = _brim(rx, ry, lambda t: np.full_like(t, p["brim_r"]), z, roles["felt"], thickness=0.5, segments=80)
    parts = [part(crown, rng), part(brim, rng), part(tube(pts[-1], 0.35, roles["felt"], sides=6, samples=1, closed=True, smooth=False), rng)]
    if p["band"]:
        band = _hat_crown(rx + 0.2, ry + 0.2, 2.6, roles["band"], profile=[[1.0, 0.1], [1.0, 1.3], [1.0, 2.6], [0.0, 2.61]])
        keep = band.positions[band.faces].mean(axis=1)[:, 2] < 2.55
        parts.append(part(band.subset(keep), rng))
    hat = merge(parts)
    hat.rotate("y", p["tilt_deg"])
    hat.translate((-0.4, 0.0, p["seat_z"]))
    return hat


CAVALIER = {"crown_r": 9.8, "crown_height": 12.0, "brim_r": 24.0, "pin_side": -1.0, "pin_height": 13.0, "seat_z": 5.0,
            "plume_length": 40.0, "plume_width": 7.0, "tilt_deg": 6.0}


@piece("cavalier_hat", CAVALIER, {"felt": "Cloth_SootCanvas", "band": "Cloth_Crimson", "plume": "Cloth_Linen", "pin": "Metal_Gilt"},
       "H-22 plumed cavalier hat: a 48 cm brim pinned up on one side and a 40 cm plume")
def cavalier_hat(p, roles, rng):
    H = p["crown_height"]
    rx, ry = p["crown_r"] * 1.07, p["crown_r"] * 0.96
    prof = [[1.0, -0.5], [1.0, 0.0], [0.99, H * 0.55], [0.9, H * 0.85], [0.6, H * 0.98], [0.0, H]]
    crown = _hat_crown(rx, ry, H, roles["felt"], profile=prof)
    side = p["pin_side"]

    def z(tt, ss):
        up = np.clip(np.sin(tt) * side, 0.0, 1.0) ** 2.5          # the pinned side rises
        fore = np.cos(tt) ** 2
        return up * smoothstep(0.1, 1.0, ss) * p["pin_height"] - fore * 1.8 * ss ** 2 * (1 - up)

    def outer(t):
        up = np.clip(np.sin(t) * side, 0.0, 1.0) ** 2.5
        return p["brim_r"] - up * 7.0
    brim, pts = _brim(rx, ry, outer, z, roles["felt"], thickness=0.5, segments=80)
    parts = [part(crown, rng), part(brim, rng), part(tube(pts[-1], 0.35, roles["felt"], sides=6, samples=1, closed=True, smooth=False), rng)]
    band = _hat_crown(rx + 0.2, ry + 0.2, 3.0, roles["band"], profile=[[1.0, 0.1], [1.0, 1.5], [1.0, 3.0], [0.0, 3.01]])
    keep = band.positions[band.faces].mean(axis=1)[:, 2] < 2.95
    parts.append(part(band.subset(keep), rng))
    # The plume: an ostrich feather sweeping from the pinned side back over the crown.
    base = np.array([0.0, side * (ry + 1.0), 3.0])
    path = [base, base + [-6.0, side * 2.0, 8.0], base + [-18.0, side * 0.5, 13.0], base + [-30.0, -side * 4.0, 10.0],
            base + [-38.0, -side * 7.0, 2.0]]
    parts.append(part(_plume(path, p["plume_length"], p["plume_width"], roles["plume"], rng), rng))
    pin = pm.lathe([[0.0, 0.0], [1.6, 0.0], [1.4, 0.6], [0.0, 1.0]], 16, slot=roles["pin"])
    parts.append(part(place(pin, base + [0.5, side * 0.6, 1.0], (0.2, side, 0.2), (0, 0, 1)), rng))
    hat = merge(parts)
    hat.rotate("y", p["tilt_deg"])
    hat.translate((-0.5, 0.0, p["seat_z"]))
    return hat


def _plume(points, length, width, slot, rng, barbs=26):
    """A feather: a shaft with lumpy barb clusters on both sides, drooping at the tip."""
    path = pm.catmull_rom(np.asarray(points, np.float64), 6)
    seg = np.linalg.norm(np.diff(path, axis=0), axis=1)
    s = np.concatenate([[0], np.cumsum(seg)]) / max(seg.sum(), 1e-6)
    t, n, b = pm.path_frames(path, up=(0, 0, 1))
    w = width * np.sin(np.clip(s, 0, 1) * math.pi) ** 0.6 * (0.55 + 0.45 * s)
    rows = []
    for side in (-1.0, 1.0):
        ripple = 1.0 + 0.25 * np.sin(s * 40.0 + side) * (s > 0.1)
        edge = path + n * (side * w * ripple)[:, None] - b * (w * 0.35)[:, None]
        rows.append(edge)
    vane = np.stack([rows[0], path + b * 0.5, rows[1]], axis=0)
    mesh = grid_surface(vane, slot=slot, two_sided=True, crease_deg=85.0)
    shaft = tube(path, 0.25, slot, sides=5, samples=1, radius_scale=np.linspace(1.0, 0.3, len(path)), smooth=False)
    return merge([mesh, shaft])


# ------------------------------------------------------------------------------ caps

PEAKED = {"crown_rx": 10.9, "crown_ry": 9.6, "height": 7.5, "top_scale": 1.12, "visor": 6.0, "seat_z": 5.5, "badge": True,
          "feather": False, "tilt_deg": 3.0, "soft": 0.08}


@piece("peaked_cap", PEAKED, {"cloth": "Cloth_Navy", "visor": "Leather_Oiled", "badge": "Metal_Brass", "feather": "Cloth_Linen"},
       "H-19 peaked officer's cap: a soft top wider than the band, a leather visor, a badge")
def peaked_cap(p, roles, rng):
    H = p["height"]
    ts = p["top_scale"]
    prof = [[1.0, -0.6], [1.0, 0.0], [1.0, H * 0.35], [ts * 0.98, H * 0.75], [ts, H * 0.9], [ts * 0.92, H * 0.99], [0.0, H * 1.02]]
    n = Noise(int(rng.integers(1 << 30)))
    rx, ry = p["crown_rx"], p["crown_ry"]

    def rfn(tt, zz):
        base = 1.0 / np.sqrt((np.cos(tt) / rx) ** 2 + (np.sin(tt) / ry) ** 2)
        a = pm.catmull_rom(np.asarray(prof), 4)
        k = np.interp(zz, a[:, 1], a[:, 0])
        sag = 1.0 + p["soft"] * n.noise3(np.cos(tt) * 1.5, np.sin(tt) * 1.5, zz * 0.05) * smoothstep(H * 0.5, H, zz)
        return base * k * sag
    zs = pm.catmull_rom(np.asarray(prof), 4)[:, 1]
    cap = radial_surface(zs, rfn, 64, roles["cloth"], crease_deg=80.0, close_top=True)
    parts = [part(cap, rng)]
    # Visor: a curved half-moon dipping forward.
    a = np.linspace(-1.25, 1.25, 25)
    s = np.linspace(0.0, 1.0, 6)
    ss, aa = np.meshgrid(s, a, indexing="ij")
    r = 1.0 / np.sqrt((np.cos(aa) / rx) ** 2 + (np.sin(aa) / ry) ** 2) + ss * p["visor"] * np.cos(aa * 1.1) ** 0.7
    z = -ss * 2.2 - 0.2
    pts = np.stack([r * np.cos(aa), r * np.sin(aa), z], 2)
    parts.append(part(grid_surface(pts[:, ::-1], slot=roles["visor"], thickness=0.35), rng))
    # Band seam at the top of the visor.
    seam = [[math.cos(t) / math.sqrt((math.cos(t) / rx) ** 2 + (math.sin(t) / ry) ** 2) * 1.02,
             math.sin(t) / math.sqrt((math.cos(t) / rx) ** 2 + (math.sin(t) / ry) ** 2) * 1.02, H * 0.35] for t in np.linspace(0, 2 * math.pi, 65)]
    parts.append(part(tube(seam, 0.3, roles["cloth"], sides=5, samples=1, smooth=False), rng))
    if p["badge"]:
        badge = pm.extrude(pm.superellipse(1.6, 2.0, 2.0, 16).points, 0.4, bevel=0.15, slot=roles["badge"])
        parts.append(part(place(badge, (rx + 0.1, 0.0, H * 0.55), (1, 0, 0.15), (0, 0, 1)), rng))
    if p["feather"]:
        base = np.array([-1.0, ry + 0.3, H * 0.6])
        parts.append(part(_plume([base, base + [-4, 1.5, 6], base + [-12, 2.0, 12], base + [-20, 1.5, 15]], 22.0, 4.0, roles["feather"], rng), rng))
    hat = merge(parts)
    hat.rotate("y", p["tilt_deg"])
    hat.translate((-0.3, 0.0, p["seat_z"]))
    return hat


CIRCLET = {"rx": 10.0, "ry": 8.6, "z": 4.0, "band": 1.5, "gem": True, "points": 0}


@piece("circlet", CIRCLET, {"metal": "Metal_Gilt", "gem": "Glow_Rune"},
       "H-21 circlet: a gilt band with a gem at the brow")
def circlet(p, roles, rng):
    t = np.linspace(0.0, 2 * math.pi, 73)
    rx, ry = p["rx"], p["ry"]
    dip = 0.8 * np.cos(t) ** 8                      # dips toward the brow
    path = np.stack([rx * np.cos(t), ry * np.sin(t), p["z"] - dip], 1)
    band = pm.loft(path, pm.rounded_rect(0.35, p["band"], 0.12, 2), closed_path=False, caps=False, slot=roles["metal"],
                   up=(0, 0, 1))
    # Loft's profile u axis runs along the frame normal; orient so the band is upright: rebuild by
    # sweeping a tall thin rectangle (v = up).
    parts = [part(band, rng)]
    if p["gem"]:
        setting = pm.lathe([[0.0, 0.0], [1.3, 0.0], [1.2, 0.5], [0.0, 0.6]], 12, slot=roles["metal"])
        parts.append(part(place(setting, (rx + 0.1, 0.0, p["z"] - 0.6), (1, 0, 0), (0, 0, 1)), rng))
        gem = pm.lathe([[0.0, 0.0], [0.8, 0.1], [0.55, 0.7], [0.0, 0.9]], 8, slot=roles["gem"], crease_deg=20.0)
        parts.append(part(place(gem, (rx + 0.6, 0.0, p["z"] - 0.6), (1, 0, 0), (0, 0, 1)), rng))
    return merge(parts)


# ------------------------------------------------------------------------- SDF helmets

BASCINET = {"voxel": 0.75, "apex": [-4.5, 0.0, 18.0], "visor": True, "aventail": True, "crest": 0.0}


@piece("bascinet", BASCINET, {"plate": "Metal_SteelBlackened", "edge": "Metal_SteelBare", "mail": "Metal_SteelBare",
                              "slit": "Metal_IronCast", "crest": "Cloth_Crimson"},
       "H-02 visored bascinet: a pointed gothic skull, a pig-faced visor with eye slits and breaths, mail aventail")
def bascinet(p, roles, rng):
    head = head_sdf(0.0)
    skull = sdf.union(sdf.ellipsoid((12.2, 10.4, 14.0), (-1.2, 0.0, 2.6)),
                      sdf.capsule((-1.5, 0.0, 6.0), tuple(p["apex"]), 2.0), k=7.0)
    skull = sdf.union(skull, sdf.ellipsoid((10.5, 10.2, 9.0), (-3.0, 0.0, -6.0)), k=4.0)
    # Hem: down to the jaw at the sides, the nape at the back; the front is open for the visor.
    cut = sdf.plane((0, 0, -1), 12.5)                                           # z > -12.5
    face_open = sdf.box((8.0, 7.2, 9.5), (11.0, 0.0, -3.5))
    shell = sdf.subtract(sdf.intersect(skull, cut), face_open, k=1.5)
    shell = sdf.subtract(shell, head_sdf(0.6), k=0.0)                          # hollow: room for the head
    parts = []
    m = _mesh(shell, p["voxel"], roles["plate"])
    # Bright edges where the plate is thin (the hem and the face opening).
    m = _slot_faces(m, lambda c: c[:, 2] < -11.9, roles["edge"])
    parts.append(part(m, rng))
    if p["visor"]:
        snout = sdf.union(sdf.ellipsoid((10.0, 9.0, 11.0), (6.0, 0.0, -2.8)),
                          sdf.capsule((9.0, 0.0, -2.5), (21.0, 0.0, -5.0), 2.2), k=7.0)
        visor = sdf.intersect(snout, sdf.plane((-1, 0, 0), -6.2))                   # x > 6.2
        visor = sdf.subtract(visor, head_sdf(1.0))
        slit_l = sdf.box((6.0, 3.2, 0.55), (11.0, 3.6, 1.4)).rotate(rotation_matrix("x", -10.0))
        slit_r = sdf.box((6.0, 3.2, 0.55), (11.0, -3.6, 1.4)).rotate(rotation_matrix("x", 10.0))
        visor = sdf.subtract(visor, sdf.union(slit_l, slit_r), k=0.3)
        for k in range(5):
            for side in (-1, 1):
                hole = sdf.capsule((10.0, side * (1.2 + k * 1.1), -6.0 - k * 0.3), (18.0, side * (1.2 + k * 1.1), -6.0 - k * 0.3), 0.35)
                visor = sdf.subtract(visor, hole)
        vm = _mesh(visor, p["voxel"] * 0.8, roles["plate"])
        parts.append(part(vm, rng))
        # Dark behind the slits so they read as openings at any light.
        for side in (-1, 1):
            plug = pm.bevel_box((0.4, 6.0, 1.3), 0.15, 1, slot=roles["slit"], center=(8.6, side * 3.6, 1.4))
            parts.append(part(plug, rng, ao=0.05))
        for side in (-1, 1):
            parts.append(rivet((2.0, side * 10.6, 0.2), (0, side, 0), 1.0, roles["edge"]))
    if p["aventail"]:
        # A mail curtain from the hem to the shoulders (rings live in the material's normal map).
        def rfn(tt, zz):
            k = smoothstep(-12.5, -22.0, zz)
            rx = 11.8 + 5.5 * k
            ry = 10.6 + 6.0 * k
            front = np.cos(tt) > 0.55
            return 1.0 / np.sqrt((np.cos(tt) / rx) ** 2 + (np.sin(tt) / ry) ** 2) - front * 0.0
        zs = np.linspace(-23.0, -11.8, 8)[::-1][::-1]
        mail = radial_surface(zs, rfn, 48, roles["mail"], crease_deg=80.0, theta0=math.radians(40.0))
        cols = np.arange(49)
        # Keep the back and sides only (the visor covers the throat).
        keep_face = np.abs(np.arctan2(mail.positions[mail.faces].mean(1)[:, 1], mail.positions[mail.faces].mean(1)[:, 0])) > 0.55
        mail = mail.subset(keep_face)
        mail.translate((-1.5, 0.0, 0.0))
        parts.append(part(mail, rng))
    return merge(parts)


GREATHELM = {"voxel": 0.75, "cross": True, "crest": True}


@piece("great_helm", GREATHELM, {"plate": "Metal_SteelBlackened", "edge": "Metal_SteelBare", "trim": "Metal_Brass",
                                 "slit": "Metal_IronCast", "crest": "Cloth_Crimson"},
       "H-01 great helm: a barrel with eye slits, breaths, a brass cross and a short crest fin")
def great_helm(p, roles, rng):
    barrel = sdf.round_box((12.5, 11.0, 15.5), 4.5, (0.4, 0.0, 0.5))
    barrel = sdf.intersect(barrel, sdf.ellipsoid((14.0, 12.2, 22.0), (0.0, 0.0, -1.0)), k=2.0)
    top = sdf.ellipsoid((12.4, 10.8, 7.0), (0.0, 0.0, 13.0))
    shell = sdf.union(barrel, top, k=3.0)
    ridge = sdf.box((14.5, 0.6, 15.0), (2.0, 0.0, 0.0))
    shell = sdf.union(shell, sdf.intersect(ridge, sdf.ellipsoid((13.6, 12.0, 21.0), (0.4, 0, 0))), k=1.0)
    shell = sdf.subtract(sdf.intersect(shell, sdf.plane((0, 0, -1), 14.0)), head_sdf(0.8))
    slit = sdf.box((6.0, 9.5, 0.6), (12.0, 0.0, 2.2))
    shell = sdf.subtract(shell, sdf.subtract(slit, sdf.box((6.0, 0.9, 1.0), (12.0, 0.0, 2.2))), k=0.2)
    for row in range(3):
        for k in range(4):
            for side in (-1, 1):
                hole = sdf.capsule((8.0, side * (2.2 + k * 1.5), -5.0 - row * 1.7), (16.0, side * (2.2 + k * 1.5), -5.0 - row * 1.7), 0.3)
                shell = sdf.subtract(shell, hole)
    m = _mesh(shell, p["voxel"], roles["plate"])
    m = _slot_faces(m, lambda c: c[:, 2] < -13.3, roles["edge"])
    parts = [part(m, rng)]
    parts.append(part(pm.bevel_box((0.4, 19.0, 1.4), 0.15, 1, slot=roles["slit"], center=(9.0, 0.0, 2.2)), rng, ao=0.05))
    if p["cross"]:
        v = pm.bevel_box((0.6, 2.0, 16.0), 0.25, 2, slot=roles["trim"], center=(0, 0, 0))
        h = pm.bevel_box((0.6, 14.0, 1.8), 0.25, 2, slot=roles["trim"], center=(0, 0, 4.0))
        cross = merge([v, h])
        cross.translate((13.6, 0.0, -2.0))
        parts.append(part(cross, rng))
    if p["crest"]:
        fin = pm.extrude([[-12, 0], [8, 0], [6, 3.5], [-4, 6.5], [-14, 4.0]], 1.2, bevel=0.4, slot=roles["crest"])
        fin.rotate("x", 90.0)
        fin.translate((0.0, 0.6, 18.4))
        parts.append(part(fin, rng))
    return merge(parts)


HORNED = {"voxel": 0.8, "horn_length": 45.0, "horn_base": 3.6, "crown_points": 7}


@piece("horned_helm", HORNED, {"plate": "Metal_Rust", "edge": "Metal_IronCast", "horn": "Bone_Aged", "crown": "Metal_Gilt",
                               "slit": "Metal_IronCast", "eyes": "Glow_Ember"},
       "H-03 horned crowned great helm: a heavy barrel helm, ridged horns sweeping forward, a gilt crown band, ember eyes")
def horned_helm(p, roles, rng):
    body = sdf.round_box((13.5, 12.0, 16.5), 5.0, (0.6, 0.0, 0.0))
    body = sdf.intersect(body, sdf.ellipsoid((15.2, 13.4, 23.0), (0.0, 0.0, -1.0)), k=2.0)
    body = sdf.union(body, sdf.ellipsoid((13.2, 11.8, 7.5), (0.0, 0.0, 13.5)), k=3.0)
    brow = sdf.capsule((13.0, -9.0, 4.5), (13.0, 9.0, 4.5), 1.8)
    body = sdf.union(body, brow, k=1.5)
    body = sdf.subtract(sdf.intersect(body, sdf.plane((0, 0, -1), 15.0)), head_sdf(1.0))
    slit = sdf.box((6.0, 9.0, 0.9), (13.0, 0.0, 1.8))
    body = sdf.subtract(body, slit, k=0.3)
    m = _mesh(body, p["voxel"], roles["plate"])
    m = _slot_faces(m, lambda c: c[:, 2] < -14.2, roles["edge"])
    parts = [part(m, rng)]
    parts.append(part(pm.bevel_box((0.4, 17.0, 1.6), 0.15, 1, slot=roles["slit"], center=(10.5, 0.0, 1.8)), rng, ao=0.05))
    for side in (-1, 1):
        parts.append(part(pm.lathe([[0, 0], [0.9, 0], [0.7, 0.4], [0, 0.5]], 10, slot=roles["eyes"]).rotate("y", 90).translate((10.8, side * 3.6, 1.8)), rng))
    # Crown band with points.
    t = np.linspace(0, 2 * math.pi, 97)
    rx, ry, zc = 13.4, 11.9, 9.0
    band = np.stack([rx * np.cos(t), ry * np.sin(t), np.full_like(t, zc)], 1)
    ring = pm.loft(band, pm.rounded_rect(1.0, 4.0, 0.3, 2), slot=roles["crown"], caps=False)
    parts.append(part(ring, rng))
    for k in range(p["crown_points"]):
        a = math.radians(-90 + 180 * k / max(p["crown_points"] - 1, 1))
        a = a if abs(a) < 2.0 else a
        x, y = (rx + 0.2) * math.cos(a * 0.9), (ry + 0.2) * math.sin(a * 0.9)
        spike = pm.lathe([[0, 0], [1.4, 0], [0.9, 2.5], [0.0, 5.0 + 2.0 * (k == p["crown_points"] // 2)]], 6, slot=roles["crown"], crease_deg=30)
        parts.append(part(place(spike, (x, y, zc + 1.5), (0.15 * math.cos(a), 0.15 * math.sin(a), 1.0), (math.cos(a), math.sin(a), 0)), rng))
    # Horns: lofted with growth rings, sweeping out, back, then forward like hooks.
    for side in (-1, 1):
        L = p["horn_length"]
        ctrl = np.array([[1.0, 11.0, 9.0], [-3.0, 22.0, 15.0], [-2.0, 31.0, 27.0], [6.0, 33.0, 38.0], [15.0, 28.0, 44.0]]) * [1, side, 1]
        path = pm.catmull_rom(ctrl * (L / 45.0) + [0, 0, 0], 10)
        seg = np.linalg.norm(np.diff(path, axis=0), axis=1)
        s = np.concatenate([[0], np.cumsum(seg)])
        u = s / s[-1]
        radius = p["horn_base"] * (1.0 - u) ** 0.75 + 0.15
        rings = 1.0 + 0.09 * np.maximum(0, np.sin(s / 2.5 * 2 * math.pi)) ** 3 * (1 - u)
        prof = pm.superellipse(1.0, 0.82, 2.0, 14)
        horn = pm.loft(path, prof, scale=np.stack([radius * rings, radius * rings], 1), slot=roles["horn"], crease_deg=60.0)
        parts.append(part(horn, rng))
    return merge(parts)


NASAL = {"r": 11.0, "height": 13.0, "nasal": 9.0, "bands": True, "voxel": 0.5}


@piece("nasal_helm", NASAL, {"iron": "Metal_Rust", "band": "Metal_IronCast"},
       "H-08 nasal (spangen) helm: a conical cap of riveted segments, a brow band and a nasal bar")
def nasal_helm(p, roles, rng):
    R, H = p["r"], p["height"]
    prof = pm.catmull_rom(np.array([[R, -0.4], [R, 0.0], [R * 0.97, H * 0.35], [R * 0.82, H * 0.7], [R * 0.45, H * 0.93], [0.0, H * 1.05]]), 4)
    prof[-1, 0] = 0.0

    def rfn(tt, zz):
        base = np.interp(zz, prof[:, 1], prof[:, 0])
        frame = 1.0 + 0.04 * np.maximum(0, np.cos(tt * 2)) ** 20 * smoothstep(0.0, H, zz)
        return base * np.sqrt(1.0 / ((np.cos(tt) / 1.08) ** 2 + (np.sin(tt) / 0.94) ** 2)) * frame
    cap = radial_surface(prof[:, 1], rfn, 64, roles["iron"], crease_deg=60.0)
    parts = [part(cap, rng)]
    t = np.linspace(0, 2 * math.pi, 65)
    k = np.sqrt(1.0 / ((np.cos(t) / 1.08) ** 2 + (np.sin(t) / 0.94) ** 2))
    band = np.stack([(R + 0.25) * k * np.cos(t), (R + 0.25) * k * np.sin(t), np.full_like(t, 1.0)], 1)
    parts.append(part(pm.loft(band, pm.rounded_rect(0.5, 2.6, 0.2, 2), slot=roles["band"], caps=False), rng))
    nasal = pm.bevel_box((0.6, 2.4, p["nasal"]), 0.25, 2, slot=roles["band"], center=(0, 0, 0))
    nasal.positions[:, 1] *= 1.0 - 0.3 * (nasal.positions[:, 2] < -2)
    parts.append(part(place(nasal, (R * 1.08 + 0.4, 0.0, 1.0 - p["nasal"] / 2.0), (1, 0, 0), (1, 0, 0.0)), rng) if False else
                 part(nasal.translate((R * 1.08 + 0.35, 0.0, 1.5 - p["nasal"] / 2.0)), rng))
    for a in np.linspace(0, 2 * math.pi, 14, endpoint=False):
        kk = math.sqrt(1.0 / ((math.cos(a) / 1.08) ** 2 + (math.sin(a) / 0.94) ** 2))
        parts.append(rivet(((R + 0.5) * kk * math.cos(a), (R + 0.5) * kk * math.sin(a), 1.0), (math.cos(a), math.sin(a), 0), 0.4, roles["band"]))
    helm = merge(parts)
    helm.translate((-0.3, 0.0, 4.5))
    return helm
