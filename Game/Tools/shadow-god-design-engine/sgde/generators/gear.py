"""Character gear kit: kind "gear" (rigid pieces worn on the UE5 mannequin's bones).

Every piece is modelled in a *piece frame* (centimetres, Unreal axes: X forward, Y right, Z up)
whose origin sits on a body landmark - the middle of the skull, a shoulder, the palm - and is
sized for Manny (180 cm). Where it attaches is data: the spec names the frame (gear_body.FRAMES),
and the build turns it into a bone and a transform relative to that bone for every body (Manny,
Quinn), scaled to each body's measured proportions. The transforms travel in the manifest's
`extras.gear.attach`; `python3 -m sgde.generators.gear_table` writes them out as the game's C++
table, so attach data lives in one place.

A spec lists several pieces:

    {"kind": "gear", "name": "Gear_Headwear", "kit": "Gear", "params": {"pieces": [
        {"name": "Gear_Tricorn", "piece": "tricorn", "frame": "head", "params": {...},
         "roles": {"felt": "Cloth_Navy"}, "variants": [{"suffix": "Black", "roles": {"felt": "Cloth_SootCanvas"}}]},
        ...]}}

- piece     a builder registered with @piece (gear_headwear.py, gear_armor.py, ...).
- frame     where it sits (gear_body.FRAMES); "sides": ["r", "l"] attaches a mirrored copy on the
            left (the mesh is modelled for the right side; the left uses scale Y = -1).
- offset, rotate, scale   optional adjustments of the frame (cm, degrees about X/Y/Z, factor).
- roles     material roles -> blueprint families (each builder documents its roles); slot names
            in the mesh are the families.
- variants  colourways of the same geometry (asset name + suffix, roles overridden).

Vertex colours (as props.py): R ambient occlusion, G edge wear (convexity), B per-part variation,
A ground dirt (only near the feet, from the piece's height on Manny).
"""
import copy
import math

import numpy as np

from ..mesh import Mesh, merge, smoothstep
from ..noise import Noise
from . import Asset, deep_merge, generator

PIECES = {}


def piece(name, defaults=None, roles=None, description=""):
    """Register fn(params, roles, rng) -> Mesh as a gear piece builder."""
    def wrap(fn):
        if name in PIECES and PIECES[name]["fn"] is not fn:
            raise ValueError(f"gear piece '{name}' registered twice")
        PIECES[name] = {"fn": fn, "defaults": copy.deepcopy(defaults or {}), "roles": dict(roles or {}),
                        "description": description}
        return fn
    return wrap


class Roles(dict):
    """role -> family; an unknown role falls back to "Default" so a typo shows, not crashes."""

    def __missing__(self, key):
        return "Default"


def finish(mesh, seed, ao_radius=3.0, wear_scale=1.0, ground_z=None, dirt_height=28.0):
    """Shared vertex colours: R AO (never above a part's own AO floor), G edge wear, B as set per
    part, A dirt rising from ground_z (the floor under the piece in its own frame; None = none)."""
    if not mesh.n_faces:
        return mesh
    ao = mesh.ambient_occlusion(ao_radius, steps=4, strength=1.1)
    convex = mesh.convexity(smoothing=1)
    wear = smoothstep(0.04, 0.6, convex * wear_scale)
    mesh.colors[:, 0] = np.clip(np.minimum(mesh.colors[:, 0], ao), 0.0, 1.0)
    mesh.colors[:, 1] = np.clip(np.maximum(wear, mesh.colors[:, 1] * 0.0), 0.0, 1.0)
    if ground_z is not None:
        n = Noise(seed + 17).fbm3(mesh.positions, 1.0 / 20.0, 3)
        height = mesh.positions[:, 2] - ground_z
        dirt = 1.0 - smoothstep(0.0, dirt_height, height + 0.3 * dirt_height * n)
        mesh.colors[:, 3] = np.clip(dirt * 0.85, 0.0, 1.0)
    else:
        mesh.colors[:, 3] = 0.0
    return mesh


CHARACTER_TILE_CM = 40.0


def character_tiling(mesh, tile_cm=CHARACTER_TILE_CM):
    """Families tuned for buildings tile their texture over up to 4 m (canvas, envelopes), which
    turns a weave into burlap squares on a coat. Scale the UVs of those slots so no surface on a
    character repeats coarser than tile_cm."""
    from .. import palette
    for index, slot in enumerate(mesh.slot_names):
        tile = palette.family(slot).get("tile_cm") or 0.0
        if tile <= tile_cm:
            continue
        verts = np.unique(mesh.faces[mesh.face_slots == index].reshape(-1))
        mesh.uvs[verts] *= tile / tile_cm
    return mesh


def part(mesh, rng, ao=None, variation=None):
    """Give one part its own variation value (B) and, optionally, an AO ceiling (R): recesses and
    slits that must read dark whatever the light (the kit material darkens by cavity)."""
    mesh.colors[:, 2] = rng.random() if variation is None else variation
    mesh.colors[:, 0] = 1.0 if ao is None else ao
    return mesh


GEAR_DEFAULTS = {"pieces": []}


@generator("gear", GEAR_DEFAULTS, "character gear kit: rigid pieces on the mannequin's bones (see gear.py)")
def build_gear(spec, params):
    from . import gear_body
    _discover_pieces()
    assets = []
    for index, entry in enumerate(params["pieces"]):
        name = entry["name"]
        kind = entry["piece"]
        if kind not in PIECES:
            raise KeyError(f"{name}: unknown gear piece '{kind}' (known: {', '.join(sorted(PIECES))})")
        info = PIECES[kind]
        p = deep_merge(info["defaults"], entry.get("params", {}))
        frame = entry.get("frame", "head")
        sides = entry.get("sides", [""])
        variants = [{"suffix": "", "roles": {}}] + list(entry.get("variants", []))
        attach = gear_body.attach_for(frame, sides, entry.get("offset"), entry.get("rotate"), entry.get("scale"),
                                      entry.get("mirror_left", True))
        ground = gear_body.ground_z(frame, entry.get("offset"), entry.get("rotate"))
        for vindex, variant in enumerate(variants):
            roles = Roles(info["roles"])
            roles.update(entry.get("roles", {}))
            roles.update(variant.get("roles", {}))
            seed = (spec.seed * 7919 + index * 131 + vindex) & 0x7FFFFFFF
            pv = deep_merge(p, variant["params"]) if variant.get("params") else p
            mesh = info["fn"](pv, roles, np.random.default_rng(seed))
            mesh.remove_degenerate(1e-9)
            mesh.remove_unused()
            finish(mesh, seed, ao_radius=float(p.get("ao_radius", 3.0)), wear_scale=float(p.get("wear_scale", 1.0)),
                   ground_z=ground if p.get("dirt", True) else None)
            character_tiling(mesh)
            asset_name = name + variant["suffix"]
            extras = {"gear": {"piece": kind, "frame": frame, "catalogue": entry.get("catalogue", ""),
                               "attach": attach, "roles": dict(roles)}}
            assets.append(Asset(asset_name, mesh, nanite=False, collision="none", pivot="center",
                                kit=spec.kit, extras=extras))
    return assets


_PIECE_MODULES = ("gear_headwear", "gear_armor", "gear_waist", "gear_cloth", "gear_weapons", "head")
_DISCOVERED = []


def _discover_pieces():
    if _DISCOVERED:
        return
    import importlib
    for module in _PIECE_MODULES:
        try:
            importlib.import_module(f"{__package__}.{module}")
        except ModuleNotFoundError as error:
            if error.name != f"{__package__}.{module}":
                raise
    _DISCOVERED.append(True)


# ------------------------------------------------------------------------------- helpers

def radial_surface(z_values, radius_fn, segments=48, slot="Default", crease_deg=60.0, theta0=0.0, close_top=False):
    """A surface of revolution whose radius depends on the angle: rows at z_values (bottom to
    top), radius_fn(theta, z) -> r (arrays of shape (rows, cols)). theta = 0 is +X (forward),
    pi/2 is +Y (right). close_top caps the last row with a pole. UVs in cm."""
    from ..parametric import _grid_faces
    z = np.asarray(z_values, np.float64)
    cols = segments + 1
    theta = theta0 + 2.0 * math.pi * np.arange(cols) / segments
    tt, zz = np.meshgrid(theta, z, indexing="xy")
    r = np.asarray(radius_fn(tt, zz), np.float64) * np.ones_like(tt)
    pos = np.stack([r * np.cos(tt), r * np.sin(tt), zz], axis=2)
    if close_top:
        pole = np.zeros((1, cols, 3))
        pole[..., 2] = z[-1] + 1e-6
        pole[..., :2] = pos[-1, :, :2].mean(axis=0)
        pos = np.concatenate([pos, pole], axis=0)
    return grid_surface(pos, slot=slot, crease_deg=crease_deg)


def grid_surface(points, slot="Default", crease_deg=70.0, two_sided=False, thickness=0.0):
    """A quad grid from points (rows, cols, 3); faces point along (d col) x (d row).
    thickness > 0 makes a closed solid shell (a back sheet offset along -normal, the border
    closed by a strip); two_sided adds a flipped copy instead. UVs: arc length in cm."""
    from ..parametric import _grid_faces
    p = np.asarray(points, np.float64)
    rows, cols = p.shape[:2]
    du = np.concatenate([np.zeros((rows, 1)), np.cumsum(np.linalg.norm(np.diff(p, axis=1), axis=2), axis=1)], axis=1)
    dv = np.concatenate([np.zeros((1, cols)), np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=2), axis=0)], axis=0)
    uv = np.stack([du, -dv], 2).reshape(-1, 2)
    faces = _grid_faces(rows, cols)
    front = Mesh(p.reshape(-1, 3), faces, uvs=uv, slot=slot)
    front.remove_degenerate(1e-10)
    front.compute_normals(crease_deg)
    if thickness <= 0:
        if two_sided:
            back = Mesh(p.reshape(-1, 3), faces[:, ::-1], uvs=uv, slot=slot)
            back.remove_degenerate(1e-10)
            return merge([front, back.compute_normals(crease_deg)])
        return front
    wrap = np.allclose(p[:, 0], p[:, -1], atol=1e-6)
    nrm = grid_normals(p, wrap)
    back_p = p - nrm * thickness
    back = Mesh(back_p.reshape(-1, 3), faces[:, ::-1], uvs=uv, slot=slot)
    back.remove_degenerate(1e-10)
    parts = [front, back.compute_normals(crease_deg)]
    idx = np.arange(rows * cols).reshape(rows, cols)
    loops = [idx[0, :], idx[-1, ::-1]] if wrap else [border_loop(rows, cols)]
    for loop in loops:
        a = p.reshape(-1, 3)[loop]
        b = back_p.reshape(-1, 3)[loop]
        rim = Mesh(np.concatenate([a, b]), _strip_faces(len(loop)), slot=slot)
        rim.uvs = np.concatenate([np.stack([np.arange(len(loop)), np.zeros(len(loop))], 1),
                                  np.stack([np.arange(len(loop)), np.full(len(loop), thickness)], 1)])
        rim.remove_degenerate(1e-10)
        parts.append(rim.compute_normals(50.0))
    return merge(parts)


def _strip_faces(n):
    """Faces joining two rows of n points (row 0: 0..n-1, row 1: n..2n-1), consecutive."""
    i = np.arange(n - 1)
    a, b, c, d = i, i + 1, i + n, i + n + 1
    return np.concatenate([np.stack([a, c, b], 1), np.stack([b, c, d], 1)])


def grid_normals(p, wrap=False):
    if wrap:
        q = p[:, :-1]
        du = np.roll(q, -1, axis=1) - np.roll(q, 1, axis=1)
        du = np.concatenate([du, du[:, :1]], axis=1)
    else:
        du = np.gradient(p, axis=1)
    dv = np.gradient(p, axis=0)
    n = np.cross(du, dv)
    return n / np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-12)


def border_loop(rows, cols):
    """Vertex indices around a grid's border, walked so a strip from the front sheet to the back
    sheet faces outward (same handedness as the front)."""
    idx = np.arange(rows * cols).reshape(rows, cols)
    loop = list(idx[0, :]) + list(idx[1:, -1]) + list(idx[-1, -2::-1]) + list(idx[-2:0:-1, 0]) + [idx[0, 0]]
    return np.array(loop)


def tube(points, radius, slot, sides=10, samples=4, radius_scale=None, closed=False, caps=True, smooth=True):
    from ..parametric import sweep_tube
    return sweep_tube(points, radius, sides=sides, smooth=smooth, samples=samples, radius_scale=radius_scale,
                      closed=closed, caps=caps, slot=slot)


def rivet(position, normal, radius, slot, height=None, sides=8):
    """A domed rivet head standing on a surface (its base sinks 0.2 cm in)."""
    from ..parametric import lathe
    h = height if height is not None else radius * 0.6
    prof = [[0.0, -0.2], [radius, -0.2], [radius * 0.95, h * 0.4], [radius * 0.65, h * 0.85], [0.0, h]]
    m = lathe(prof, sides, slot=slot, crease_deg=70.0)
    return place(m, position, normal)


def place(mesh, position, z_axis, x_hint=(1.0, 0.0, 0.0)):
    """Rotate mesh so its +Z points along z_axis (its +X as close to x_hint as possible), then
    move it to position."""
    return mesh.transform(frame_matrix(x_hint, z_axis, position))


def frame_matrix(x_axis, z_axis, origin=(0.0, 0.0, 0.0)):
    """4x4 with columns X, Y = Z x X, Z (Z exact, X orthogonalised) and the origin."""
    z = np.asarray(z_axis, np.float64)
    z = z / np.linalg.norm(z)
    x = np.asarray(x_axis, np.float64)
    x = x - np.dot(x, z) * z
    if np.linalg.norm(x) < 1e-6:
        x = np.array([0.0, 1.0, 0.0]) - z[1] * z
    x = x / np.linalg.norm(x)
    y = np.cross(z, x)
    m = np.eye(4)
    m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = x, y, z, origin
    return m
