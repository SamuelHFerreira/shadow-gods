"""The mannequin bodies gear is fitted to, and the attach frames on them.

Data: specs/gear/_bodies.json (checked in, so builds don't need Unreal). It is extracted from the
bodies exported by Unreal's glTF exporter (<art root>/Source/Design/Bodies/SKM_<Body>_Simple.glb,
skin and bind pose) and the builder probe (probe.json: the idle clip's first frame):

    python3 -m sgde.generators.gear_body [--bodies DIR]

Mannequin component space (CS): +Y is the character's front, +X its left, +Z up, centimetres.
Gear is modelled in Unreal's usual frame instead (X forward, Y right, Z up): BODY_TO_CS maps one
to the other. Each frame (FRAMES) is a bone, a landmark measured on the body's mesh in the bind
pose, and an orientation:
- "bind": body axes in the bind pose (head and torso pieces: they are rigid on their bone and
  the bind pose is upright);
- "idle": body axes as the bone sits in the idle clip (pauldrons, skirt panels, weapons: they
  look right in the pose the player sees most and follow the limb from there);
- "limb": Z along the bone toward its parent joint, X as close to the body's front as the limb
  allows in the idle pose (bracers, greaves).
Quinn's frames are scaled by her measured proportions against Manny's (head size, torso section,
limb thickness), so one mesh fits both bodies.
"""
import argparse
import functools
import json
import math
from pathlib import Path

import numpy as np

from .. import paths
from ..skinning import matrix_to_quat, quat_to_matrix

BODIES = ("Manny", "Quinn")
BODY_TO_CS = np.array([[0.0, -1.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0]])   # columns: body X, Y, Z in CS
DATA = paths.SPECS_DIR / "gear" / "_bodies.json"


@functools.lru_cache(maxsize=1)
def load():
    if not DATA.exists():
        raise FileNotFoundError(f"{DATA} missing: run `python3 -m sgde.generators.gear_body` once (needs the exported bodies)")
    data = json.loads(DATA.read_text(encoding="utf-8"))
    for body in data["bodies"].values():
        body["bind"] = {k: np.asarray(v, np.float64).reshape(4, 4) for k, v in body["bind"].items()}
        body["landmarks"] = {k: np.asarray(v, np.float64) for k, v in body["landmarks"].items()}
    data["idle"] = {k: np.asarray(v, np.float64) for k, v in data["idle"].items()}
    return data


# ---------------------------------------------------------------------------------- frames
# name: (bone, landmark, orientation, scale key)

FRAMES = {
    "head": ("head", "head", "bind", "head"),
    "collar": ("spine_05", "collar", "bind", "torso_upper"),
    "chest": ("spine_04", "chest", "bind", "torso_upper"),
    "back": ("spine_05", "back", "bind", "torso_upper"),
    "waist": ("pelvis", "waist", "bind", "waist"),
    "hips": ("pelvis", "hips", "bind", "hips"),
    "shoulder_r": ("upperarm_r", "shoulder_r", "idle", "shoulder"),
    "shoulder_l": ("upperarm_l", "shoulder_l", "idle", "shoulder"),
    "clavicle_r": ("clavicle_r", "shoulder_r", "bind", "shoulder"),
    "clavicle_l": ("clavicle_l", "shoulder_l", "bind", "shoulder"),
    "upperarm_r": ("upperarm_r", "upperarm_r", "limb", "upperarm"),
    "upperarm_l": ("upperarm_l", "upperarm_l", "limb", "upperarm"),
    "forearm_r": ("lowerarm_r", "forearm_r", "limb", "forearm"),
    "forearm_l": ("lowerarm_l", "forearm_l", "limb", "forearm"),
    "thigh_r": ("thigh_r", "thigh_r", "idle", "hips"),
    "thigh_l": ("thigh_l", "thigh_l", "idle", "hips"),
    "knee_r": ("calf_r", "knee_r", "limb", "shin"),
    "knee_l": ("calf_l", "knee_l", "limb", "shin"),
    "foot_r": ("foot_r", "foot_r", "idle", "foot"),
    "foot_l": ("foot_l", "foot_l", "idle", "foot"),
    "grip_r": ("hand_r", "palm_r", "weapon", "none"),
    "grip_l": ("hand_l", "palm_l", "weapon", "none"),
    "pole_r": ("hand_r", "palm_r", "pole", "none"),
    "pole_l": ("hand_l", "palm_l", "pole", "none"),
    "fist_r": ("hand_r", "palm_r", "fist", "none"),
    "fist_l": ("hand_l", "palm_l", "fist", "none"),
    "shield_l": ("lowerarm_l", "shield_l", "shield", "none"),
    "buckler_l": ("hand_l", "palm_l", "buckler", "none"),
}


def frame_names():
    return sorted(FRAMES)


def _side_frame(frame, side):
    """The frame for a side: "shoulder" + "l" -> "shoulder_l"; "grip_r" + "l" -> "grip_l";
    no side keeps the frame as named."""
    if not side:
        return frame
    if frame.endswith("_r") or frame.endswith("_l"):
        frame = frame[:-2]
    name = f"{frame}_{side}"
    return name if name in FRAMES else frame


def frame_cs(body_name, frame, pose="auto"):
    """(4x4 frame in CS for the chosen pose, bone name, scale (3,)). pose "auto" uses the frame's
    orientation rule; positions always come from the bind-pose landmark carried by the bone."""
    data = load()
    body = data["bodies"][body_name]
    bone, landmark, orient, scale_key = FRAMES[frame]
    bind_bone = body["bind"][bone]
    p_bind = body["landmarks"][landmark][:3]
    local = np.linalg.inv(bind_bone) @ np.append(p_bind, 1.0)
    idle_bone = _idle_matrix(data, body, bone)
    if orient == "bind":
        rot_cs = BODY_TO_CS.copy()
        world_bone = bind_bone
    else:
        world_bone = idle_bone
        rot_cs = _idle_rotation(data, body, frame, bone, orient)
    origin = world_bone @ local
    m = np.eye(4)
    m[:3, :3] = rot_cs
    m[:3, 3] = origin[:3]
    scale = np.asarray(body["scales"].get(scale_key, [1.0, 1.0, 1.0]), np.float64) if scale_key != "none" else np.ones(3)
    return m, bone, world_bone, scale


def _idle_matrix(data, body, bone):
    """The bone's idle-pose CS matrix: idle rotation, translation rebuilt from this body's bind
    bone lengths down the chain (Quinn keeps her proportions)."""
    chain = []
    b = bone
    while b is not None:
        chain.append(b)
        b = body["parents"].get(b)
    m = np.eye(4)
    for name in reversed(chain):
        parent = body["parents"].get(name)
        r = quat_to_matrix(data["idle"][name][3:7])
        if parent is None:
            m = np.eye(4)
            m[:3, :3] = r
            m[:3, 3] = data["idle"][name][:3]
            continue
        local_t = np.linalg.inv(body["bind"][parent]) @ body["bind"][name][:, 3]
        p_parent = m.copy()
        m = np.eye(4)
        m[:3, :3] = r
        m[:3, 3] = (p_parent @ local_t)[:3]
    return m


def _idle_rotation(data, body, frame, bone, orient):
    """Frame axes (columns, CS) for the non-bind rules, in the idle pose."""
    fwd = BODY_TO_CS[:, 0]
    up = BODY_TO_CS[:, 2]
    side = 1.0 if frame.endswith("_r") else -1.0
    right = BODY_TO_CS[:, 1]
    if orient == "idle":
        return BODY_TO_CS.copy()
    idle = _idle_matrix(data, body, bone)
    if orient == "limb":
        # The bone's +X points from this joint to its child, so the limb runs down -X; Z points up it.
        z = -idle[:3, 0]
        x = fwd - np.dot(fwd, z) * z
        x /= np.linalg.norm(x)
        return np.stack([x, np.cross(z, x), z], 1)
    if orient == "weapon":
        # Blade down and forward 25 degrees, out from the leg 8 degrees; edges fore and aft.
        z = -up * math.cos(math.radians(25)) + fwd * math.sin(math.radians(25))
        z = z * math.cos(math.radians(8)) + right * side * math.sin(math.radians(8))
        z /= np.linalg.norm(z)
        x = fwd - np.dot(fwd, z) * z
        x /= np.linalg.norm(x)
        return np.stack([x, np.cross(z, x), z], 1)
    if orient == "pole":
        z = up * math.cos(math.radians(8)) + fwd * math.sin(math.radians(8))
        z /= np.linalg.norm(z)
        x = fwd - np.dot(fwd, z) * z
        x /= np.linalg.norm(x)
        return np.stack([x, np.cross(z, x), z], 1)
    if orient == "fist":
        # Along the fingers (claws): from the hand bone toward the middle knuckle in the idle pose.
        hand = idle
        mid = body["landmarks"]["knuckle_" + ("r" if side > 0 else "l")][:3]
        local = np.linalg.inv(body["bind"][bone]) @ np.append(mid, 1.0)
        z = (hand @ local)[:3] - hand[:3, 3]
        z /= np.linalg.norm(z)
        x = fwd - np.dot(fwd, z) * z
        x /= np.linalg.norm(x)
        return np.stack([x, np.cross(z, x), z], 1)
    if orient in ("shield", "buckler"):
        # Face outward from the left side, top up (the guard code swings it to the front).
        x = -right if side < 0 else right
        x = x * math.cos(math.radians(12)) + fwd * math.sin(math.radians(12))
        return np.stack([x, np.cross(up, x), up], 1)
    raise ValueError(orient)


def _adjust(m, offset, rotate):
    out = m.copy()
    if rotate:
        from ..mesh import rotation_matrix
        r = np.eye(3)
        for axis, deg in zip("xyz", rotate):
            if deg:
                r = rotation_matrix(axis, deg) @ r
        out[:3, :3] = out[:3, :3] @ r
    if offset:
        out[:3, 3] = out[:3, 3] + m[:3, :3] @ np.asarray(offset, np.float64)
    return out


def attach_for(frame, sides=("",), offset=None, rotate=None, scale=None, mirror_left=True):
    """{body: [{"side", "bone", "t", "q", "s"}]}: the piece frame relative to its bone (Unreal
    FTransform parts: translation cm, quaternion x y z w, scale), per body and side."""
    out = {}
    for body in BODIES:
        entries = []
        for side in sides or ("",):
            name = _side_frame(frame, side)
            if name not in FRAMES:
                raise KeyError(f"unknown gear frame '{name}' (known: {', '.join(frame_names())})")
            m, bone, world_bone, s = frame_cs(body, name)
            m = _adjust(m, offset, rotate)
            rel = np.linalg.inv(world_bone) @ m
            rot = rel[:3, :3]
            sc = s * (np.asarray(scale, np.float64) if scale is not None else 1.0)
            if side == "l" and mirror_left:
                sc = sc * np.array([1.0, -1.0, 1.0])
            entries.append({"side": side, "bone": bone, "t": [round(float(v), 4) for v in rel[:3, 3]],
                            "q": [round(float(v), 6) for v in matrix_to_quat(rot)], "s": [round(float(v), 4) for v in sc]})
        out[body] = entries
    return out


def ground_z(frame, offset=None, rotate=None, side=""):
    """Height of the floor below the piece's origin, in its own frame (Manny, idle), for the dirt
    mask; None when the piece sits above the knee."""
    name = _side_frame(frame, side or ("r" if f"{frame}_r" in FRAMES else ""))
    m, _, _, _ = frame_cs("Manny", name)
    m = _adjust(m, offset, rotate)
    if m[2, 3] > 75.0:
        return None
    # Floor point straight below, expressed in the frame.
    floor = np.array([m[0, 3], m[1, 3], 0.0, 1.0])
    local = np.linalg.inv(m) @ floor
    return float(local[2])


def to_body_frame(points_cs):
    """CS points -> body axes (X forward, Y right, Z up)."""
    return np.asarray(points_cs) @ BODY_TO_CS


# ------------------------------------------------------------------------------ extraction

def _section(p, z, band=1.2, mask=None):
    sel = np.abs(p[:, 2] - z) < band
    if mask is not None:
        sel &= mask
    s = p[sel]
    return s[:, 0].min(), s[:, 0].max(), s[:, 1].min(), s[:, 1].max()


def _limb_radius(body, bones, joint, child):
    """Median distance of a limb's vertices from its bone axis, over the middle of the limb."""
    w = body.influence(bones)
    p = body.mesh.positions[w > 0.6]
    a = body.bone_position(joint)
    b = body.bone_position(child)
    axis = (b - a) / np.linalg.norm(b - a)
    t = (p - a) @ axis
    L = np.linalg.norm(b - a)
    mid = (t > 0.3 * L) & (t < 0.7 * L)
    d = np.linalg.norm((p - a) - np.outer(t, axis), axis=1)
    return float(np.median(d[mid])), L


TORSO_Z = (80.0, 160.0, 2.0)      # body heights sampled by the torso profile (cm)
TORSO_THETA = 48                  # angle bins (theta 0 = front, pi/2 = right)


def _torso_profile(body):
    """The torso's outline without the arms, for pieces that hug it (cuirass, belt, straps):
    radius r[z, theta] around the axis (x = 0, y = centre_y[z]) in body axes (X forward, Y right).
    Bins without torso vertices take the neighbouring heights' values."""
    from scipy import ndimage
    p = body.mesh.positions
    arm = body.influence([f"{b}_{s}" for b in ("upperarm", "upperarm_twist_01", "upperarm_twist_02", "lowerarm", "hand")
                          for s in ("l", "r")])
    head = body.influence(["head"])
    fingers = body.influence([n for n in body.joint_names if any(f in n for f in ("thumb", "index", "middle", "ring", "pinky"))])
    keep = (arm < 0.25) & (head < 0.5) & (fingers < 0.1) & (np.abs(p[:, 0]) < 23.0)
    bx, by, bz = p[keep, 1], -p[keep, 0], p[keep, 2]
    z0, z1, dz = TORSO_Z
    zs = np.arange(z0, z1 + 1e-6, dz)
    centre = np.zeros(len(zs))
    radius = np.zeros((len(zs), TORSO_THETA))
    for i, z in enumerate(zs):
        band = np.abs(bz - z) < dz * 0.75
        sel = band
        if sel.sum() < 8:
            continue
        cx = 0.5 * (bx[sel].min() + bx[sel].max())
        centre[i] = cx
        th = np.arctan2(by[sel], bx[sel] - cx)
        r = np.hypot(by[sel], bx[sel] - cx)
        bins = ((th % (2 * math.pi)) / (2 * math.pi) * TORSO_THETA).astype(int) % TORSO_THETA
        for k in range(TORSO_THETA):
            m = bins == k
            if m.any():
                radius[i, k] = r[m].max()
    filled = radius > 0
    for i in range(len(zs)):
        if not filled[i].any():
            j = np.argmin(np.where(filled.any(axis=1), np.abs(np.arange(len(zs)) - i), 1e9))
            radius[i] = radius[j]
            centre[i] = centre[j]
        elif not filled[i].all():
            k = np.arange(TORSO_THETA)
            radius[i] = np.interp(k, k[filled[i]], radius[i, filled[i]], period=TORSO_THETA)
    radius = ndimage.gaussian_filter(radius, (0.8, 1.0), mode=("nearest", "wrap"))
    return {"z": [round(float(z), 2) for z in zs], "centre_x": [round(float(c), 3) for c in centre],
            "r": [[round(float(v), 3) for v in row] for row in radius]}


def torso_radius(theta, z_body, body_name="Manny"):
    """Interpolated torso radius at angles theta (0 = front, +pi/2 = right) and body heights
    z_body; returns (radius, centre_x) arrays (body axes, cm)."""
    data = load()["bodies"][body_name]["torso"]
    zs = np.asarray(data["z"])
    r = np.asarray(data["r"])
    cx = np.asarray(data["centre_x"])
    theta = np.asarray(theta, np.float64)
    z = np.clip(np.asarray(z_body, np.float64), zs[0], zs[-1])
    fi = (z - zs[0]) / (zs[1] - zs[0])
    i0 = np.clip(np.floor(fi).astype(int), 0, len(zs) - 2)
    tz = fi - i0
    ft = (theta % (2 * math.pi)) / (2 * math.pi) * r.shape[1] - 0.5
    k0 = np.floor(ft).astype(int)
    tt = ft - k0
    k0 %= r.shape[1]
    k1 = (k0 + 1) % r.shape[1]
    a = r[i0, k0] * (1 - tt) + r[i0, k1] * tt
    b = r[i0 + 1, k0] * (1 - tt) + r[i0 + 1, k1] * tt
    return a * (1 - tz) + b * tz, cx[i0] * (1 - tz) + cx[i0 + 1] * tz


def landmark_body(name, body_name="Manny"):
    """A landmark in body axes (X forward, Y right, Z up)."""
    p = load()["bodies"][body_name]["landmarks"][name]
    return np.array([p[1], -p[0], p[2]])


def extract(bodies_dir):
    from ..skinning import SkinnedBody
    bodies_dir = Path(bodies_dir)
    probe = json.loads((bodies_dir / "probe.json").read_text())
    idle = {k: v["t"] + v["q"] for k, v in probe["pose_Unarmed/MM_Idle"].items()}
    out = {"source": "SKM_Manny_Simple / SKM_Quinn_Simple exported by UE 5.8 GLTFExporter; idle = MM_Idle frame 0",
           "idle": idle, "bodies": {}}
    measures = {}
    for name in BODIES:
        body = SkinnedBody(bodies_dir / f"SKM_{name}_Simple.glb")
        p = body.mesh.positions
        bind = {n: body.bind[i] for i, n in enumerate(body.joint_names)}
        parents = {n: (body.joint_names[pi] if pi >= 0 else None) for n, pi in zip(body.joint_names, body.parents)}
        lm = {}
        head = p[body.influence(["head"]) > 0.6]
        lo, hi = head.min(0), head.max(0)
        lm["head"] = np.array([0.0, (lo[1] + hi[1]) / 2.0, (lo[2] + hi[2]) / 2.0])
        neck = bind["neck_01"][:3, 3]
        torso = np.abs(p[:, 0]) < 24.0
        x0, x1, y0, y1 = _section(p, neck[2] - 4.0, mask=np.abs(p[:, 0]) < 10)
        lm["collar"] = np.array([0.0, (y0 + y1) / 2.0, neck[2] - 4.0])
        s4 = bind["spine_04"][:3, 3]
        x0, x1, y0, y1 = _section(p, s4[2], mask=np.abs(p[:, 0]) < 16)
        lm["chest"] = np.array([0.0, (y0 + y1) / 2.0, s4[2]])
        chest_section = (x1 - x0, y1 - y0)
        s5 = bind["spine_05"][:3, 3]
        x0, x1, y0, y1 = _section(p, s5[2] - 2.0, mask=np.abs(p[:, 0]) < 12)
        lm["back"] = np.array([0.0, y0, s5[2] - 2.0])
        pel = bind["pelvis"][:3, 3]
        wz = pel[2] + 5.0
        x0, x1, y0, y1 = _section(p, wz, mask=torso)
        lm["waist"] = np.array([0.0, (y0 + y1) / 2.0, wz])
        waist_section = (x1 - x0, y1 - y0)
        lm["hips"] = pel.copy()
        x0, x1, y0, y1 = _section(p, pel[2] - 6.0, mask=torso)
        hips_section = (x1 - x0, y1 - y0)
        for side, sign in (("r", -1.0), ("l", 1.0)):
            ua = bind[f"upperarm_{side}"][:3, 3]
            arm = p[body.influence([f"upperarm_{side}", f"upperarm_twist_01_{side}", f"clavicle_{side}"]) > 0.4]
            top = arm[np.abs(arm[:, 0] - ua[0]) < 3.0][:, 2].max() if len(arm) else ua[2] + 6
            lm[f"shoulder_{side}"] = np.array([ua[0], ua[1], top])
            lm[f"upperarm_{side}"] = ua.copy()
            lm[f"forearm_{side}"] = bind[f"lowerarm_{side}"][:3, 3].copy()
            lm[f"thigh_{side}"] = bind[f"thigh_{side}"][:3, 3].copy()
            lm[f"knee_{side}"] = bind[f"calf_{side}"][:3, 3].copy()
            lm[f"foot_{side}"] = bind[f"foot_{side}"][:3, 3].copy()
            wrist = bind[f"hand_{side}"][:3, 3]
            middle = bind[f"middle_01_{side}"][:3, 3]
            index = bind[f"index_01_{side}"][:3, 3]
            pinky = bind[f"pinky_01_{side}"][:3, 3]
            finger = (middle - wrist) / np.linalg.norm(middle - wrist)
            knuckle = (index - pinky) / np.linalg.norm(index - pinky)
            back = np.cross(knuckle, finger)
            back = back / np.linalg.norm(back) * (1.0 if side == "r" else -1.0)
            lm[f"palm_{side}"] = wrist + (middle - wrist) * 0.78 - back * 2.6
            lm[f"knuckle_{side}"] = middle.copy()
            lm[f"back_{side}"] = back
            fa = bind[f"lowerarm_{side}"][:3, 3]
            # Shield: outside the forearm, a hand's breadth above the wrist.
            lm[f"shield_{side}"] = fa + (wrist - fa) * 0.55 + np.array([sign * 6.0, 0.0, 0.0])
        fr, fl = _limb_radius(body, ["lowerarm_r", "lowerarm_twist_01_r", "lowerarm_twist_02_r"], "lowerarm_r", "hand_r")
        ur, ul = _limb_radius(body, ["upperarm_r", "upperarm_twist_01_r", "upperarm_twist_02_r"], "upperarm_r", "lowerarm_r")
        sr, sl = _limb_radius(body, ["calf_r", "calf_twist_01_r", "calf_twist_02_r"], "calf_r", "foot_r")
        tr, tl = _limb_radius(body, ["thigh_r", "thigh_twist_01_r", "thigh_twist_02_r"], "thigh_r", "calf_r")
        measures[name] = {"head": hi - lo, "chest": chest_section, "waist": waist_section, "hips": hips_section,
                          "forearm": (fr, fl), "upperarm": (ur, ul), "shin": (sr, sl), "thigh": (tr, tl),
                          "shoulder": (abs(lm["shoulder_r"][0] - lm["shoulder_l"][0]),),
                          "foot": (np.linalg.norm(bind["ball_r"][:3, 3] - bind["foot_r"][:3, 3]),)}
        out["bodies"][name] = {"bind": {k: [round(float(v), 5) for v in m.reshape(-1)] for k, m in bind.items()},
                               "parents": parents,
                               "landmarks": {k: [round(float(v), 4) for v in vec] for k, vec in lm.items()},
                               "measures": {k: [round(float(v), 4) for v in np.ravel(val)] for k, val in measures[name].items()},
                               "torso": _torso_profile(body)}
    # Scales: Quinn against Manny, in frame axes (X forward, Y right, Z up).
    m, q = measures["Manny"], measures["Quinn"]
    for name in BODIES:
        if name == "Manny":
            scales = {}
        else:
            hd = q["head"] / m["head"]                      # CS axes: x lateral, y forward, z up
            scales = {
                "head": [hd[1], hd[0], hd[2]],
                "torso_upper": [q["chest"][1] / m["chest"][1], q["chest"][0] / m["chest"][0], 1.0],
                "waist": [q["waist"][1] / m["waist"][1], q["waist"][0] / m["waist"][0], 1.0],
                "hips": [q["hips"][1] / m["hips"][1], q["hips"][0] / m["hips"][0], 1.0],
                "shoulder": [q["upperarm"][0] / m["upperarm"][0]] * 2 + [1.0],
                "upperarm": [q["upperarm"][0] / m["upperarm"][0]] * 2 + [q["upperarm"][1] / m["upperarm"][1]],
                "forearm": [q["forearm"][0] / m["forearm"][0]] * 2 + [q["forearm"][1] / m["forearm"][1]],
                "shin": [q["shin"][0] / m["shin"][0]] * 2 + [q["shin"][1] / m["shin"][1]],
                "foot": [q["foot"][0] / m["foot"][0]] * 3,
            }
        # A loose fit beats a tight one: gear is never shrunk below 85% nor grown past 115%.
        if "head" in scales:
            h = scales["head"]
            scales["head"] = [h[0], h[1], (h[0] + h[1]) / 2.0]
        scales = {k: np.clip(v, 0.85, 1.15) for k, v in scales.items()}
        out["bodies"][name]["scales"] = {k: [round(float(v), 4) for v in s] for k, s in scales.items()}
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description="extract gear bodies (_bodies.json) from the exported mannequins")
    parser.add_argument("--bodies", default=str(paths.design_dir() / "Bodies"))
    parser.add_argument("--out", default=str(DATA))
    args = parser.parse_args(argv)
    data = extract(args.bodies)
    Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.out).write_text(json.dumps(data, indent=0, separators=(",", ":")), encoding="utf-8")
    for name in BODIES:
        print(name, json.dumps(data["bodies"][name]["measures"]))
        print(name, "scales", json.dumps(data["bodies"][name]["scales"]))
    print(f"wrote {args.out}")


if __name__ == "__main__":
    main()
