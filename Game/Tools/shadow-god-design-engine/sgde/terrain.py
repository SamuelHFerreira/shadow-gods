"""Heightfields: noise, erosion, flow, masks and meshing.

A heightfield is a 2D float array h[row, col] in metres; row index runs along +X (north) and
column index along +Y (east), with a square cell of `cell` metres and the grid's (0, 0) sample
at world (x0, y0) metres. Meshes are emitted in centimetres (mesh.py conventions).

Erosion:
- stream_power: implicit fluvial incision (Braun & Willett 2013) with D8 routing. The per-node
  recurrence h_i = a_i + b_i * h_receiver is solved for all nodes at once by pointer jumping
  (log2 of the longest flow path in vectorised passes), as is the drainage area.
- thermal: talus-angle relaxation over 8 neighbours; it moves material, never creates or
  destroys it (exactly mass-conserving inside the grid).
- hydraulic: the virtual-pipe shallow-water model (Mei et al. 2007) with sediment carried
  along the water fluxes, so terrain + suspended sediment is conserved on a closed grid.
- fill_depressions: priority flood with an epsilon gradient (Barnes et al. 2014), so every
  node drains to a fixed (base level) node.
"""
import heapq
import math

import numpy as np
from scipy import ndimage

from .mesh import Mesh, smoothstep
from .noise import Noise

# 8 neighbours as (drow, dcol).
NEIGHBOURS = [(-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)]


def grid_coords(shape, cell, x0=0.0, y0=0.0):
    """World coordinates (metres) of every sample: X along rows, Y along columns."""
    rows, cols = shape
    x = x0 + np.arange(rows) * cell
    y = y0 + np.arange(cols) * cell
    return np.meshgrid(x, y, indexing="ij")


def _shift(a, dr, dc, fill):
    """out[r, c] = a[r + dr, c + dc], with `fill` where that falls outside the grid."""
    out = np.full_like(a, fill)
    rows, cols = a.shape
    out[max(0, -dr):rows - max(0, dr), max(0, -dc):cols - max(0, dc)] = \
        a[max(0, dr):rows - max(0, -dr), max(0, dc):cols - max(0, -dc)]
    return out


# ------------------------------------------------------------------------------------- noise

def fbm(x, y, seed, wavelength, octaves=6, gain=0.5, lacunarity=2.0):
    return Noise(seed).fbm2(x, y, 1.0 / wavelength, octaves, lacunarity, gain)


def ridged(x, y, seed, wavelength, octaves=6, gain=0.5, lacunarity=2.0, sharpness=2.0):
    return Noise(seed).ridged2(x, y, 1.0 / wavelength, octaves, lacunarity, gain, 1.0, sharpness)


def warp(x, y, seed, strength, wavelength, octaves=4):
    return Noise(seed).warp2(x, y, strength, 1.0 / wavelength, octaves)


# ------------------------------------------------------------------------------- flow routing

def receivers(h, cell, fixed=None, rng=None, exponent=2.0):
    """D8 receivers. Returns (rec, dist): flat index of each node's receiver (itself for fixed
    nodes and pits) and the distance to it in metres.
    With rng, the receiver is drawn among the downhill neighbours with probability proportional
    to slope^exponent (stochastic D8): channels stop following the grid's 8 directions, so
    repeated erosion carves irregular, natural valleys instead of straight canyons."""
    rows, cols = h.shape
    n = rows * cols
    idx = np.arange(n).reshape(rows, cols)
    dists = [cell * math.hypot(dr, dc) for dr, dc in NEIGHBOURS]
    slopes = []
    for (dr, dc), d in zip(NEIGHBOURS, dists):
        nb = _shift(h, dr, dc, np.inf)
        slopes.append(np.maximum((h - nb) / d, 0.0))
    slopes = np.stack(slopes)
    if rng is None:
        choice = np.argmax(slopes, axis=0)
        has = slopes.max(axis=0) > 0
    else:
        w = slopes ** exponent
        cum = np.cumsum(w, axis=0)
        total = cum[-1]
        has = total > 0
        u = rng.random((rows, cols)) * total
        choice = np.minimum((cum < u[None]).sum(axis=0), 7)
    offsets = np.array([dr * cols + dc for dr, dc in NEIGHBOURS])
    rec = np.where(has, idx + offsets[choice], idx)
    dist = np.where(has, np.asarray(dists)[choice], cell)
    if fixed is not None:
        rec = np.where(fixed, idx, rec)
    return rec.reshape(-1), dist.reshape(-1)


def drainage_area(rec, cell_area, weights=None):
    """Upstream area (m^2) of every node for a receiver forest, by pointer jumping:
    A = prod_j (I + M^(2^j)) w, where M moves a value one step downstream."""
    n = len(rec)
    x = np.full(n, float(cell_area)) if weights is None else np.asarray(weights, np.float64).reshape(-1) * cell_area
    anc = np.where(rec == np.arange(n), -1, rec)
    while True:
        valid = anc >= 0
        if not valid.any():
            break
        x = x + np.bincount(anc[valid], weights=x[valid], minlength=n)
        nxt = np.full(n, -1)
        nxt[valid] = anc[anc[valid]]
        anc = nxt
    return x


def flow_accumulation(h, cell, fixed=None, weights=None):
    """Drainage area in m^2 (D8), same shape as h."""
    rec, _ = receivers(h, cell, fixed)
    return drainage_area(rec, cell * cell, weights).reshape(h.shape)


def fill_depressions(h, fixed=None, epsilon=1e-4, jitter=0.0, seed=0):
    """Priority-flood+epsilon: raise every pit to its spill height plus a tiny gradient, so each
    node has a downhill path to the grid border or a fixed node. epsilon is in metres per step;
    jitter (0..1) randomises it, so filled flats drain along irregular paths."""
    rows, cols = h.shape
    n = rows * cols
    seeds = np.zeros((rows, cols), bool)
    seeds[0, :] = seeds[-1, :] = seeds[:, 0] = seeds[:, -1] = True
    if fixed is not None:
        seeds |= fixed
    hf = h.astype(np.float64).reshape(-1).tolist()
    closed = bytearray(seeds.reshape(-1).astype(np.uint8).tobytes())
    b = np.zeros((rows, cols), np.uint8)
    b[0, :] = b[-1, :] = b[:, 0] = b[:, -1] = 1
    border = bytes(b.reshape(-1).tobytes())
    heap = [(hf[i], i) for i in np.nonzero(seeds.reshape(-1))[0].tolist()]
    heapq.heapify(heap)
    offsets = [dr * cols + dc for dr, dc in NEIGHBOURS]
    pop, push = heapq.heappop, heapq.heappush
    eps = (epsilon * (1.0 - jitter + 2.0 * jitter * np.random.default_rng(seed).random(n))).tolist() if jitter else None
    while heap:
        z, i = pop(heap)
        if border[i]:
            r, c = divmod(i, cols)
            nbs = [(r + dr) * cols + (c + dc) for dr, dc in NEIGHBOURS if 0 <= r + dr < rows and 0 <= c + dc < cols]
        else:
            nbs = [i + o for o in offsets]
        for j in nbs:
            if closed[j]:
                continue
            closed[j] = 1
            zj = hf[j]
            step = eps[j] if eps else epsilon
            if zj <= z + step:
                zj = z + step
                hf[j] = zj
            push(heap, (zj, j))
    return np.asarray(hf, np.float64).reshape(rows, cols)


# ------------------------------------------------------------------------------------ erosion

def stream_power(h, cell, k_dt, iterations=20, m=0.5, fixed=None, uplift_dt=None, refill_every=0, rng=None):
    """Implicit stream-power incision dh = -K dt A^m S, n = 1 (unconditionally stable).

    k_dt       K x dt (scalar or array; units m^(1-2m) per step).
    uplift_dt  optional uplift per step (m, scalar or array), not applied to fixed nodes. With
               uplift, iterating to steady state builds relief whose valleys and ridges come
               entirely from erosion (no filled flats).
    fixed      bool mask of base-level nodes that never change.
    rng        stochastic D8 routing (see receivers).
    Returns the new heightfield."""
    h = np.asarray(h, np.float64).copy()
    shape = h.shape
    n = h.size
    nodes = np.arange(n)
    kk = np.broadcast_to(np.asarray(k_dt, np.float64), shape).reshape(-1)
    fixed_flat = np.zeros(n, bool) if fixed is None else fixed.reshape(-1)
    for it in range(iterations):
        if refill_every and it and it % refill_every == 0:
            h = fill_depressions(h, fixed)
        rec, dist = receivers(h, cell, fixed, rng)
        area = drainage_area(rec, cell * cell)
        flat = h.reshape(-1)
        if uplift_dt is not None:
            up = np.broadcast_to(np.asarray(uplift_dt, np.float64), shape).reshape(-1)
            base = np.where(fixed_flat, flat, flat + up)
        else:
            base = flat
        root = rec == nodes
        f = np.where(root, 0.0, kk * area ** m / dist)
        a = base / (1.0 + f)
        b = f / (1.0 + f)
        a[root] = base[root]
        anc = rec.copy()
        for _ in range(64):
            if not b.any():
                break
            a = a + b * a[anc]
            b = b * b[anc]
            anc = anc[anc]
        # Never raise a node above where it started (uplift aside).
        h = np.minimum(a, base).reshape(shape)
    return h


def thermal(h, cell, talus_deg=34.0, iterations=40, rate=0.5, talus_map=None, mask=None):
    """Thermal erosion: where the drop to a neighbour exceeds the talus angle, half the excess
    (times rate) slides to the lower neighbours in proportion to their excess. Material moves,
    nothing is lost: sum(h) is conserved exactly inside the grid.
    talus_map: per-cell talus angle in degrees (overrides talus_deg). mask: 0..1 erodibility."""
    h = np.asarray(h, np.float64).copy()
    tan_t = np.tan(np.radians(talus_map if talus_map is not None else talus_deg))
    mask = None if mask is None else np.asarray(mask, np.float64)
    dists = [cell * math.hypot(dr, dc) for dr, dc in NEIGHBOURS]
    for _ in range(iterations):
        excess = []
        for (dr, dc), d in zip(NEIGHBOURS, dists):
            nb = _shift(h, dr, dc, np.inf)
            e = h - nb - tan_t * d
            excess.append(np.where(np.isfinite(e) & (e > 0), e, 0.0))
        excess = np.stack(excess)
        total = excess.sum(axis=0)
        biggest = excess.max(axis=0)
        move = rate * 0.5 * biggest
        if mask is not None:
            move *= mask
        share = np.where(total > 0, move / np.where(total > 0, total, 1.0), 0.0)
        out = excess * share[None]
        h -= out.sum(axis=0)
        for (dr, dc), o in zip(NEIGHBOURS, out):
            # The amount sent from (r, c) to (r + dr, c + dc).
            h += _shift(o, -dr, -dc, 0.0)
    return h


def diffuse(h, kappa=0.2, iterations=10, fixed=None):
    """Linear hillslope diffusion (rounds crests, fills hollows); mass-conserving with
    reflecting borders. kappa <= 0.25 per iteration for stability."""
    h = np.asarray(h, np.float64).copy()
    for _ in range(iterations):
        p = np.pad(h, 1, mode="edge")
        lap = p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:] - 4.0 * h
        if fixed is not None:
            lap = np.where(fixed, 0.0, lap)
        h += kappa * lap
    return h


def hydraulic(h, cell, iterations=200, rain=0.012, dt=0.25, capacity=0.6, erode=0.25, deposit=0.25,
              evaporate=0.02, gravity=9.81, pipe_area=1.0, closed=True, max_erosion_depth=None, return_state=False):
    """Pipe-model hydraulic erosion with flux-carried sediment.

    Water (depth, m) flows through virtual pipes to the 4 neighbours; sediment capacity grows
    with flow speed and slope; the bed erodes below capacity and deposits above it. Suspended
    sediment moves with the water in proportion to the outflow, so bed + suspended sediment is
    conserved exactly on a closed grid (closed=True; otherwise water and sediment leave at the
    border). Remaining suspended sediment is deposited at the end."""
    b = np.asarray(h, np.float64).copy()
    rows, cols = b.shape
    w = np.zeros_like(b)
    s = np.zeros_like(b)
    flux = np.zeros((4,) + b.shape)  # to -row, +row, -col, +col
    dirs = [(-1, 0), (1, 0), (0, -1), (0, 1)]
    area = cell * cell
    k_pipe = dt * pipe_area * gravity / cell
    start = b.copy()
    for _ in range(iterations):
        w += rain * dt
        surface = b + w
        for k, (dr, dc) in enumerate(dirs):
            nb = _shift(surface, dr, dc, np.nan)
            dh = surface - nb
            f = np.maximum(0.0, flux[k] + k_pipe * np.where(np.isnan(dh), 0.0 if closed else surface - b, dh))
            if closed:
                f = np.where(np.isnan(nb), 0.0, f)
            flux[k] = f
        out_total = flux.sum(axis=0) * dt
        scale = np.where(out_total > 0, np.minimum(1.0, w * area / np.maximum(out_total, 1e-12)), 0.0)
        flux *= scale[None]
        # Fraction of each cell's water (and sediment) leaving through each pipe this step.
        frac = flux * dt / np.maximum(w * area, 1e-12)[None]
        frac = np.minimum(frac, 1.0)
        water_out = flux * dt
        sed_out = frac * s[None]
        w_new = w * area - water_out.sum(axis=0)
        s_new = s - sed_out.sum(axis=0)
        for k, (dr, dc) in enumerate(dirs):
            # What (r, c) sends towards (r + dr, c + dc) arrives there.
            w_new += _shift(water_out[k], -dr, -dc, 0.0)
            s_new += _shift(sed_out[k], -dr, -dc, 0.0)
        # Velocity from the average flux through the cell.
        vx = (_shift(flux[1], -1, 0, 0.0) - flux[0] + flux[1] - _shift(flux[0], 1, 0, 0.0)) * 0.5
        vy = (_shift(flux[3], 0, -1, 0.0) - flux[2] + flux[3] - _shift(flux[2], 0, 1, 0.0)) * 0.5
        w_avg = np.maximum(0.5 * (w * area + w_new) / area, 1e-4)
        speed = np.hypot(vx, vy) / (cell * w_avg)
        w = np.maximum(w_new / area, 0.0)
        s = np.maximum(s_new, 0.0)
        gx, gy = np.gradient(b, cell)
        sin_slope = np.sqrt(gx * gx + gy * gy) / np.sqrt(1.0 + gx * gx + gy * gy)
        cap = capacity * np.maximum(sin_slope, 0.02) * speed * np.minimum(w, 1.0)
        take = np.where(cap > s, erode * (cap - s), -deposit * (s - cap))
        if max_erosion_depth is not None:
            take = np.minimum(take, np.maximum(b - (start - max_erosion_depth), 0.0))
        take = np.maximum(take, -s)
        b -= take
        s += take
        w *= (1.0 - evaporate * dt)
    if return_state:
        return b, w, s
    return b + s


# ------------------------------------------------------------------------------- measurements

def slope_deg(h, cell):
    gx, gy = np.gradient(h, cell)
    return np.degrees(np.arctan(np.hypot(gx, gy)))


def curvature(h, cell, sigma_cells=1.0):
    """Laplacian (1/m) of the smoothed heightfield: > 0 in hollows, < 0 on crests."""
    hs = ndimage.gaussian_filter(h, sigma_cells, mode="nearest") if sigma_cells else h
    return ndimage.laplace(hs, mode="nearest") / (cell * cell)


def horizon_ao(h, cell, directions=12, max_distance=None, steps=10):
    """Horizon-based ambient occlusion in [0, 1]: for each direction the highest horizon angle
    over exponentially spaced samples; AO = mean(1 - sin(horizon))."""
    rows, cols = h.shape
    max_distance = max_distance or cell * 64
    dists = cell * np.unique(np.round(np.geomspace(1.0, max_distance / cell, steps)).astype(int))
    occlusion = np.zeros_like(h)
    for d_i in range(directions):
        a = 2.0 * math.pi * d_i / directions
        best = np.zeros_like(h)
        for dist in dists:
            dr = int(round(math.cos(a) * dist / cell))
            dc = int(round(math.sin(a) * dist / cell))
            if dr == 0 and dc == 0:
                continue
            nb = _shift(h, dr, dc, -np.inf)
            tan_h = (nb - h) / (cell * math.hypot(dr, dc))
            best = np.maximum(best, tan_h)
        occlusion += 1.0 - np.sin(np.arctan(best))
    return occlusion / directions


def aspect_north(h, cell):
    """How much each cell faces north (+X) in [-1, 1], weighted by steepness (0 when flat)."""
    gx, gy = np.gradient(h, cell)
    g = np.hypot(gx, gy)
    facing = np.where(g > 1e-9, -gx / np.maximum(g, 1e-9), 0.0)
    return facing * np.clip(g / 0.3, 0.0, 1.0)


# -------------------------------------------------------------------------------------- masks

def landform_masks(h_asl, cell, area, seed=0, snow_line=2000.0, permanent_snow=2700.0, treeline=1800.0,
                   forest_floor=-1e9, rock_slope=(36.0, 48.0), snow_slope=(36.0, 48.0), forest_slope=(36.0, 46.0),
                   ao=None, x=None, y=None, slope_scale=1.0, forest_cover=0.0):
    """Vertex-colour masks for terrain in [0, 1]: (ao, snow, rock, forest).

    h_asl in metres above sea level; area = drainage area (m^2) from flow_accumulation.
    Snow: above the snow line (lower on north-facing and concave slopes, couloirs), full above
    the permanent line, only on slopes under ~45 degrees. Rock: steep slopes, sharp convex crests
    and the scree belt above the treeline. Forest: below the treeline on moderate slopes, denser
    in hollows and along drainage, broken into stands and clearings.
    slope_scale: coarse grids smooth slopes away; their slope tangents are multiplied by this.
    forest_cover: shifts the stand noise so more of the ground is wooded (0 = half and half)."""
    if x is None:
        x, y = grid_coords(h_asl.shape, cell)
    gx, gy = np.gradient(h_asl, cell)
    sl = np.degrees(np.arctan(np.hypot(gx, gy) * slope_scale))
    curv = curvature(h_asl, cell, 1.5)
    north = aspect_north(h_asl, cell)
    flow = np.log10(np.maximum(area, cell * cell))
    noise = Noise(seed)
    n1 = noise.fbm2(x, y, 1.0 / 900.0, 5)
    n2 = Noise(seed + 1).fbm2(x, y, 1.0 / max(700.0, 6.0 * cell), 4)
    if ao is None:
        ao = horizon_ao(h_asl, cell, 8, cell * 40, 7)
    concave = np.clip(curv * cell * 6.0, -1.0, 1.0)

    line = snow_line - 220.0 * np.clip(north, 0, 1) - 120.0 * np.clip(concave, 0, 1) + 140.0 * n1 + 90.0 * (1.0 - ao)
    dusting = smoothstep(line - 120.0, line + 160.0, h_asl)
    permanent = smoothstep(permanent_snow - 150.0, permanent_snow + 250.0, h_asl + 100.0 * n1)
    snow = np.maximum(dusting * (0.3 + 0.7 * np.clip(north + 0.35, 0, 1)), permanent)
    snow *= 1.0 - smoothstep(snow_slope[0], snow_slope[1], sl - 4.0 * concave)
    snow = np.clip(snow * (0.85 + 0.3 * n2), 0.0, 1.0)

    crest = np.clip(-concave, 0.0, 1.0)
    rock = smoothstep(rock_slope[0], rock_slope[1], sl + 6.0 * n2)
    scree = smoothstep(treeline, treeline + 450.0, h_asl + 120.0 * n1) * (0.35 + 0.4 * smoothstep(18.0, 32.0, sl))
    rock = np.clip(np.maximum(rock, scree) + 0.35 * crest * smoothstep(20.0, 30.0, sl), 0.0, 1.0)

    tree_top = treeline + 140.0 * n1 - 120.0 * np.clip(north, 0, 1)
    forest = 1.0 - smoothstep(tree_top - 160.0, tree_top + 40.0, h_asl)
    forest *= smoothstep(forest_floor - 30.0, forest_floor + 30.0, h_asl) if forest_floor > -1e8 else 1.0
    forest *= 1.0 - smoothstep(forest_slope[0], forest_slope[1], sl)
    # forest_cover (0..~0.4, scalar or per cell) closes the clearings: gentle country is wooded.
    stands = smoothstep(-0.15, 0.25, n2 + forest_cover + 0.25 * np.clip(concave, 0, 1) + 0.08 * (flow - 4.0))
    forest = np.clip(forest * stands, 0.0, 1.0)
    cavity = 1.0 - 0.35 * np.clip(concave, 0.0, 1.0)
    return np.clip(ao * cavity, 0.0, 1.0), snow, rock, forest


# ------------------------------------------------------------------------------------ meshing

def heightfield_mesh(h, cell, x0=0.0, y0=0.0, skirt=0.0, slot="Landform", colors=None):
    """A grid mesh of a heightfield (metres in, centimetres out) with optional skirts of `skirt`
    metres hanging below every border edge. colors: optional (rows, cols, 4) vertex colours."""
    rows, cols = h.shape
    x, y = grid_coords(h.shape, cell, x0, y0)
    pos = np.stack([x, y, h], -1).reshape(-1, 3) * 100.0
    i, k = np.meshgrid(np.arange(rows - 1), np.arange(cols - 1), indexing="ij")
    a = (i * cols + k).reshape(-1)
    b = a + 1
    c = a + cols
    d = c + 1
    # Rows run along +X, columns along +Y: (d col) x (d row) = Y x X = -Z, so wind the other way.
    faces = np.concatenate([np.stack([a, c, b], 1), np.stack([b, c, d], 1)])
    col = None if colors is None else colors.reshape(-1, 4)
    mesh = Mesh(pos, faces, colors=col, uvs=np.stack([pos[:, 0], -pos[:, 1]], 1), slot=slot)
    mesh.compute_normals(180.0)
    if skirt > 0:
        mesh = add_skirt(mesh, grid_border_loop(rows, cols), skirt * 100.0)
    return mesh


def grid_border_loop(rows, cols):
    """Border vertex indices of a row-major grid, counter-clockwise seen from +Z with rows along
    +X and columns along +Y."""
    side_a = [r * cols for r in range(rows)]                        # column 0, X increasing
    side_b = [(rows - 1) * cols + c for c in range(1, cols)]        # last row, Y increasing
    side_c = [r * cols + cols - 1 for r in range(rows - 2, -1, -1)] # last column, X decreasing
    side_d = [c for c in range(cols - 2, 0, -1)]                    # row 0, Y decreasing
    return np.array(side_a + side_b + side_c + side_d)


def add_skirt(mesh, loop, depth_cm):
    """Hang a vertical skirt of depth_cm below a closed border loop of vertex indices. Skirt
    vertices copy the border's normal, UV and colour (so a glimpse of it shades like the
    terrain); faces point outward if the loop runs counter-clockwise seen from above."""
    loop = np.asarray(loop)
    top = mesh.positions[loop]
    bottom = top.copy()
    bottom[:, 2] -= depth_cm
    base = mesh.n_vertices
    count = len(loop)
    new_pos = np.concatenate([top, bottom])
    # Skirt normals: the terrain's, leaned outward just enough never to oppose the skirt face.
    tangent = np.roll(top, -1, axis=0) - np.roll(top, 1, axis=0)
    outward = np.stack([tangent[:, 1], -tangent[:, 0], np.zeros(count)], 1)  # right of a CCW loop
    outward /= np.maximum(np.linalg.norm(outward, axis=1, keepdims=True), 1e-12)
    n = mesh.normals[loop].copy()
    lean = np.maximum(0.0, 0.05 - np.einsum("ij,ij->i", n, outward))
    n = n + outward * lean[:, None]
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    new_n = np.concatenate([n, n])
    new_uv = np.concatenate([mesh.uvs[loop]] * 2)
    new_c = np.concatenate([mesh.colors[loop]] * 2)
    i = np.arange(count)
    j = (i + 1) % count
    t0, t1 = base + i, base + j
    b0, b1 = base + count + i, base + count + j
    # Loop direction (d along) x down = outward for a CCW loop: (t0, b0, t1) and (t1, b0, b1).
    faces = np.concatenate([np.stack([t0, b0, t1], 1), np.stack([t1, b0, b1], 1)])
    out = Mesh(np.concatenate([mesh.positions, new_pos]), np.concatenate([mesh.faces, faces]),
               np.concatenate([mesh.normals, new_n]), np.concatenate([mesh.uvs, new_uv]),
               np.concatenate([mesh.colors, new_c]),
               np.concatenate([mesh.face_slots, np.zeros(len(faces), np.int32)]), mesh.slot_names)
    return out


def sample(field, x, y, cell, x0, y0, order=1):
    """Sample a grid field at world coordinates (metres); order 1 bilinear, 3 cubic spline."""
    coords = np.stack([(np.asarray(x) - x0) / cell, (np.asarray(y) - y0) / cell])
    return ndimage.map_coordinates(field, coords.reshape(2, -1), order=order, mode="nearest", prefilter=order > 1).reshape(np.shape(x))
