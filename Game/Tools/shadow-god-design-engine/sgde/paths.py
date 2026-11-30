"""Where things live: the repository, the reference images and the art root (outside the repo)."""
import os
from pathlib import Path

ENGINE_DIR = Path(__file__).resolve().parent.parent
REPO_ROOT = ENGINE_DIR.parent.parent.parent
GAME_DIR = REPO_ROOT / "Game"
BLUEPRINT_DIR = ENGINE_DIR / "blueprint"
SPECS_DIR = ENGINE_DIR / "specs"
# Third-party reference art, local only (gitignored). Analysed, never copied into assets.
SOURCES_DIR = REPO_ROOT / ".sources" / "images"


def art_root() -> Path:
    """The art root (SHADOWGODS_ART_ROOT, default J:\\ShadowGodsArt), as a path this OS can open."""
    configured = os.environ.get("SHADOWGODS_ART_ROOT", r"J:\ShadowGodsArt")
    if os.name != "nt" and len(configured) > 1 and configured[1] == ":":
        # A Windows drive path seen from WSL: J:\X -> /mnt/j/X.
        configured = "/mnt/" + configured[0].lower() + configured[2:].replace("\\", "/")
    return Path(configured)


def design_dir() -> Path:
    """Generated design data under the art root: Source/Design (meshes, previews, reference index)."""
    return art_root() / "Source" / "Design"
