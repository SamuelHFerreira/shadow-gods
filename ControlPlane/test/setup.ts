import fs from "node:fs";
import os from "node:os";
import path from "node:path";

/**
 * Throwaway configuration for the tests. Import it first, before any module that loads
 * src/config.ts. Secrets are fixed test values; the database, every design folder and a fake
 * engine live in a fresh temporary directory; no .env file is read (tests import src/server.ts,
 * not src/index.ts, so dotenv never runs).
 *
 * The fake engine is a shell script standing in for `python -m sgde`: it answers the commands
 * the Control Plane runs with canned JSON, and writes its environment to `last-env.txt` so the
 * tests can check that no secret reaches the child process.
 */
export const testDir = fs.mkdtempSync(path.join(os.tmpdir(), "cp-design-test-"));
export const ADMIN_TOKEN = "test-admin-token-0123456789";
export const SESSION_SECRET = "test-session-secret-0123456789abcdef01234";
export const engineDir = path.join(testDir, "engine");
export const artRoot = path.join(testDir, "art");

// The smallest valid PNG (1 x 1 px).
export const PNG_1X1 = Buffer.from(
  "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg==",
  "base64",
);

fs.mkdirSync(path.join(engineDir, "sgde"), { recursive: true });
fs.mkdirSync(path.join(engineDir, "blueprint"), { recursive: true });
fs.mkdirSync(path.join(engineDir, "specs", "props"), { recursive: true });
fs.mkdirSync(path.join(artRoot, "Source", "Design", "Meshes"), { recursive: true });
fs.writeFileSync(path.join(engineDir, "blueprint", "regions.json"), JSON.stringify({ regions: { galeport: { display_name: "Galeport" } } }));
fs.writeFileSync(
  path.join(engineDir, "specs", "props", "crate_existing.json"),
  JSON.stringify({ kind: "crate", name: "Crate_Existing", kit: "Props", seed: 1, params: {} }, null, 2),
);
fs.writeFileSync(path.join(testDir, "fixture.png"), PNG_1X1);

const fakePython = path.join(testDir, "fake-python");
fs.writeFileSync(
  fakePython,
  `#!/bin/sh
# Fake "python -m sgde" for the Control Plane tests.
env > "${testDir}/last-env.txt"
shift 2
cmd="$1"; shift
case "$cmd" in
  kinds)
    echo '[{"kind": "crate", "description": "test crate"}, {"kind": "airship", "description": "test ship"}, {"kind": "mountain_panorama", "description": "slow"}]' ;;
  refs)
    sub="$1"; shift; image=""; mask=""; out=""
    while [ $# -gt 0 ]; do
      case "$1" in
        --mask) mask="$2"; shift ;;
        --out) out="$2"; shift ;;
        --kind|--region|--max-side) shift ;;
        --*) ;;
        *) image="$1" ;;
      esac
      shift
    done
    if [ "$sub" = show ]; then
      [ -n "$mask" ] && cp "${testDir}/fixture.png" "$mask"
      echo "{\\"path\\": \\"$image\\", \\"tags\\": [], \\"analysis\\": {\\"size\\": [1, 1], \\"palette\\": [{\\"hex\\": \\"#112233\\", \\"lab\\": [0.2, 0, 0], \\"share\\": 1.0}]}}"
    else
      cp "${testDir}/fixture.png" "\${out%.json}.png"
      echo "{\\"spec_path\\": \\"$out\\", \\"preview_path\\": \\"\${out%.json}.png\\", \\"spec\\": {\\"kind\\": \\"airship\\", \\"name\\": \\"Airship_Up\\", \\"kit\\": \\"Galeport_Airships\\", \\"seed\\": 1, \\"params\\": {\\"_measured\\": {}}, \\"inspired_by\\": [\\"$(basename "$image")\\"], \\"notes\\": \\"draft\\"}}"
    fi ;;
  build)
    spec="$1"; shift; out=""; check=""
    while [ $# -gt 0 ]; do
      case "$1" in --out) out="$2"; shift ;; --check) check=1 ;; esac
      shift
    done
    if grep -q FAILCHECK "$spec"; then echo "error: $spec: unknown kind 'nope'" >&2; exit 1; fi
    if [ -n "$check" ]; then echo '{"specs": []}'; exit 0; fi
    name=$(sed -n 's/.*"name": *"\\([A-Za-z0-9_]*\\)".*/\\1/p' "$spec" | head -n 1)
    mkdir -p "$out/_previews/Props" "$out/Props"
    cp "${testDir}/fixture.png" "$out/_previews/Props/$name.png"
    printf 'glb' > "$out/Props/$name.glb"
    echo "{\\"assets\\": [{\\"name\\": \\"$name\\", \\"kit\\": \\"Props\\", \\"spec\\": \\"$name\\", \\"glb\\": \\"Props/$name.glb\\", \\"triangles\\": 12}]}" > "$out/manifest.json"
    echo "  note: $name: 2 directed edges repeated in $out/Props" >&2
    echo "{\\"assets\\": [{\\"name\\": \\"$name\\", \\"kit\\": \\"Props\\", \\"spec\\": \\"$name\\", \\"triangles\\": 12, \\"vertices\\": 8, \\"slots\\": [\\"Wood_Tarred\\"]}], \\"previews\\": [\\"$out/_previews/Props/$name.png\\", \\"/etc/passwd\\"], \\"manifest\\": \\"$out/manifest.json\\"}" ;;
  sleep)
    sleep 30 ;;
  fail)
    echo 'Traceback (most recent call last):' >&2
    echo '  File "/home/someone/engine/sgde/specs.py", line 42, in from_dict' >&2
    echo "ValueError: /home/someone/engine/specs/a.json: unknown fields ['colour']" >&2
    exit 1 ;;
  crash)
    echo 'Traceback (most recent call last):' >&2
    echo "ZeroDivisionError: division by zero" >&2
    exit 1 ;;
  *)
    echo "unknown fake command $cmd" >&2; exit 2 ;;
esac
`,
  { mode: 0o755 },
);

process.env.NODE_ENV = "test";
process.env.DB_PATH = path.join(testDir, "test.sqlite3");
process.env.GAME_SERVER_SHARED_SECRET = "test-server-secret-0123456789";
process.env.ADMIN_TOKEN = ADMIN_TOKEN;
process.env.SESSION_SECRET = SESSION_SECRET;
process.env.ANTHROPIC_API_KEY = "test-anthropic-key-must-not-leak";
process.env.SGDE_ENGINE_DIR = engineDir;
process.env.SGDE_PYTHON = fakePython;
process.env.SGDE_ART_ROOT = artRoot;
process.env.DESIGN_UPLOADS_DIR = path.join(testDir, "uploads");
process.env.DESIGN_SCRATCH_DIR = path.join(testDir, "jobs");
process.env.DESIGN_IMPORT_REQUESTS_DIR = path.join(testDir, "import-requests");
process.env.DESIGN_IMPORT_REQUESTS_ENABLED = process.env.CP_TEST_IMPORT_REQUESTS === "1" ? "true" : "false";

export function cleanup(): void {
  fs.rmSync(testDir, { recursive: true, force: true });
}
