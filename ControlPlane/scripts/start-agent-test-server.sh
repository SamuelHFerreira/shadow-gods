#!/usr/bin/env bash
# Starts a throwaway Control Plane in the agent-bridge test mode (Game/Docs/agent-npc-test-mode.md).
#
#   scripts/start-agent-test-server.sh <work dir> [port, default 8797]
#
# Isolated from any real deployment: its own database, bridge directory and freshly generated
# secrets under <work dir>, a clean environment (env -i, so no API key or other secret is
# inherited), and the working directory set to <work dir> so dotenv never loads ControlPlane/.env.
# The game-server shared secret is written to <work dir>/server-secret (mode 600) for the game
# server under test to send.
set -euo pipefail

if [ $# -lt 1 ]; then
  echo "usage: $0 <work dir> [port]" >&2
  exit 2
fi

CONTROL_PLANE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK_DIR="$(realpath -m "$1")"
PORT="${2:-8797}"

mkdir -p "$WORK_DIR/bridge"
: > "$WORK_DIR/empty.env"
random_hex() { node -e "process.stdout.write(require('node:crypto').randomBytes($1).toString('hex'))"; }
if [ ! -s "$WORK_DIR/server-secret" ]; then
  (umask 077 && random_hex 24 > "$WORK_DIR/server-secret")
fi

cd "$WORK_DIR"
exec env -i PATH="$PATH" HOME="$HOME" \
  DOTENV_CONFIG_PATH="$WORK_DIR/empty.env" \
  NODE_ENV=development \
  PORT="$PORT" \
  DB_PATH="$WORK_DIR/control-plane-test.sqlite3" \
  GAME_SERVER_SHARED_SECRET="$(cat "$WORK_DIR/server-secret")" \
  ADMIN_TOKEN="$(random_hex 24)" \
  SESSION_SECRET="$(random_hex 32)" \
  NPC_LLM_PROVIDER=agent-bridge \
  NPC_AGENT_BRIDGE_DIR="$WORK_DIR/bridge" \
  NPC_AGENT_BRIDGE_TIMEOUT_MS="${NPC_AGENT_BRIDGE_TIMEOUT_MS:-120000}" \
  node "$CONTROL_PLANE_DIR/node_modules/tsx/dist/cli.mjs" --tsconfig "$CONTROL_PLANE_DIR/tsconfig.json" "$CONTROL_PLANE_DIR/src/index.ts"
