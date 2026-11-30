"""Generator registry: spec kind -> function returning named meshes.

Adding a kind (see README.md, "Adding a generator kind"):

    # sgde/generators/lantern.py
    from sgde.generators import Asset, generator

    @generator("lantern", defaults={"height_cm": 45.0}, description="hanging brass lantern")
    def build(spec, params):
        mesh = ...                      # an sgde.mesh.Mesh, slots named after material families
        return [Asset(spec.name, mesh, nanite=False, collision="simple", pivot="top")]

Every module in this package is imported on first use, so a new file is all it takes; nothing
else needs editing. params is the generator's defaults deep-merged with the spec's "params"
(keys starting with "_" are left out); spec.palette_roles carries the spec's role -> family map.
Assets may carry static-mesh sockets (Asset.sockets) that the Unreal step creates.
A generator may also register `preview=fn(spec, params, assets, out_dir) -> [png paths]` for
views the standard contact sheet can't give (the panorama renders from the player's eye).
"""
import copy
import importlib
import pkgutil
from dataclasses import dataclass, field

REGISTRY = {}
_DISCOVERED = False

COLLISION_TYPES = ("none", "simple", "convex", "complex")


@dataclass
class Asset:
    """One mesh a generator produces; it becomes /ShadowGodsArt/Meshes/<kit>/SM_<name>."""
    name: str
    mesh: object
    nanite: bool = True
    collision: str = "simple"          # none | simple (26-DOP) | convex (decomposition) | complex (per-poly)
    pivot: str = "base"                # where the origin sits: base (centre of the footprint), center, world (placed at 0,0,0)
    kit: str = None                    # overrides the spec's kit
    two_sided_distance_field: bool = False  # open surfaces (terrain sheets) need it
    full_precision_uvs: bool = False   # large UV ranges (world-space cm on terrain)
    preview: bool = True               # include in the standard contact-sheet previews
    extras: dict = field(default_factory=dict)  # free metadata copied into the manifest
    # Static-mesh sockets: [{"name": "Prop_L", "position_cm": [x, y, z], "rotation_deg": [pitch, yaw, roll],
    #                        "scale": [1, 1, 1] (optional), "tag": "" (optional)}], in the mesh's own space.
    sockets: list = field(default_factory=list)

    def __post_init__(self):
        if self.collision not in COLLISION_TYPES:
            raise ValueError(f"{self.name}: collision must be one of {COLLISION_TYPES}")
        for socket in self.sockets:
            if not socket.get("name") or len(socket.get("position_cm", ())) != 3:
                raise ValueError(f"{self.name}: a socket needs a name and position_cm [x, y, z]")


@dataclass
class Generator:
    kind: str
    fn: object
    defaults: dict
    description: str
    preview: object = None


def generator(kind, defaults=None, description="", preview=None):
    """Decorator registering fn(spec, params) -> [Asset] for a spec kind."""
    def wrap(fn):
        if kind in REGISTRY and REGISTRY[kind].fn is not fn:
            raise ValueError(f"generator kind '{kind}' registered twice ({REGISTRY[kind].fn.__module__} and {fn.__module__})")
        REGISTRY[kind] = Generator(kind, fn, copy.deepcopy(defaults or {}), description, preview)
        return fn
    return wrap


def discover():
    """Import every module of this package once (each registers its kinds)."""
    global _DISCOVERED
    if _DISCOVERED:
        return
    _DISCOVERED = True
    for info in pkgutil.iter_modules(__path__):
        if not info.name.startswith("_"):
            importlib.import_module(f"{__name__}.{info.name}")


def get(kind):
    discover()
    if kind not in REGISTRY:
        raise KeyError(f"unknown kind '{kind}' (known: {', '.join(sorted(REGISTRY))})")
    return REGISTRY[kind]


def kinds():
    discover()
    return dict(sorted(REGISTRY.items()))


def deep_merge(base, override):
    """A copy of base with override merged in (dicts recursively; everything else replaced)."""
    out = copy.deepcopy(base)
    for key, value in (override or {}).items():
        if isinstance(value, dict) and isinstance(out.get(key), dict):
            out[key] = deep_merge(out[key], value)
        else:
            out[key] = copy.deepcopy(value)
    return out
