"""Preview colours and review folders for the four kingdoms' kits (no generator kind lives here).

The kingdoms' material families live in the blueprint fragments (blueprint/families.d/
<continent>.json), so sgde.palette already knows their albedo. Two things the standard contact
sheet does not do are added here:
- glow families preview at their emission colour (toned down to a displayable value), since the
  preview renderer has no emission and a glow's base colour is its dull, unlit surface;
- review copies go to <art root>/Source/Design/previews/kingdoms/<continent>/.

    from sgde.generators import kingdom_palette as kp
    colors = kp.slot_colors(mesh.slot_names)          # {slot: linear RGB} for pv.render(slot_colors=...)
    sheet = kp.contact_sheet(mesh, "Title")           # pv.contact_sheet with those colours
"""
import numpy as np

from .. import palette, paths


def _glow(rgb):
    c = np.asarray(rgb, np.float64)
    peak = float(c.max()) if c.size else 0.0
    return tuple(float(v) for v in (c / peak * 0.9 if peak > 0 else c))


def slot_color(name):
    """Linear RGB albedo for one slot: the blueprint's base colour, a glow's emission colour, or grey."""
    fam = palette.family(name)
    if not fam["known"]:
        return palette.NEUTRAL_GREY
    if fam.get("emissive") and name.startswith("Glow_"):
        return _glow(fam["emissive"])
    return tuple(fam["base_color"])


def slot_colors(slot_names):
    return {name: slot_color(name) for name in slot_names}


def contact_sheet(mesh, title, size=512, ss=2, views=None, lighting=None):
    """sgde.preview.contact_sheet with the kingdoms' slot colours (any number of views, two per row)."""
    from PIL import Image, ImageDraw
    from .. import preview as pv
    lo, hi = mesh.bounds()
    views = views or [("Front (+X)", 0.0, 8.0), ("Right (+Y)", 90.0, 8.0), ("Back (-X)", 180.0, 8.0), ("3/4 above", 35.0, 38.0)]
    colors = slot_colors(mesh.slot_names)
    tiles = []
    for label, yaw, pitch in views:
        cam = pv.frame_bounds(lo, hi, yaw, pitch)
        img = Image.fromarray(pv.render(mesh, cam, size, size, ss, lighting=lighting, slot_colors=colors))
        ImageDraw.Draw(img).text((10, 8), label, fill=(225, 225, 225), font=pv._font(max(12, size // 28)))
        tiles.append(img)
    header = max(28, size // 14)
    rows = (len(tiles) + 1) // 2
    sheet = Image.new("RGB", (size * 2, size * rows + header), (20, 21, 24))
    for i, tile in enumerate(tiles):
        sheet.paste(tile, ((i % 2) * size, header + (i // 2) * size))
    stats = mesh.stats()
    dims = np.asarray(stats["bounds_max_cm"]) - np.asarray(stats["bounds_min_cm"])
    text = (f"{title}   {stats['triangles']:,} tris   {dims[0]:.0f} x {dims[1]:.0f} x {dims[2]:.0f} cm   "
            f"slots: {', '.join(mesh.slot_names)}")
    ImageDraw.Draw(sheet).text((10, 6), text, fill=(235, 235, 235), font=pv._font(max(12, header // 2)))
    return sheet


def kingdom_preview_dir(continent=None):
    """<art root>/Source/Design/previews/kingdoms[/<continent>]: where the kingdoms' review sheets go."""
    base = paths.design_dir() / "previews" / "kingdoms"
    return base / continent if continent else base
