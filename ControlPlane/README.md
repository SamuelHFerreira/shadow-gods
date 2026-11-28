# Shadow Gods Control Plane

Node.js/TypeScript backend for two things the UE5 dedicated server and the game owner both need
at runtime, without recompiling the game:

1. **Live game-balance parameters** - the dedicated server polls `GET /api/balance` every ~45s
   (see `Game/Source/ShadowGodsControlPlaneClient/.../ShadowGodsBalanceSubsystem.cpp`) and feeds
   values into GameplayEffect SetByCaller magnitudes.
2. **LLM-driven NPCs** - the game owner authors/edits an NPC's persona (system prompt, model,
   temperature) in the admin web UI; NPCs the server spawns dynamically at runtime register
   themselves here too, so they show up in the same NPCs tab automatically.

## Setup

```
cd ControlPlane
npm install
cp .env.example .env   # fill in GAME_SERVER_SHARED_SECRET, ADMIN_TOKEN, SESSION_SECRET, ANTHROPIC_API_KEY
npm run dev             # http://localhost:8787 by default
```

`cd web && npm install && npm run dev` for the admin UI in dev mode (proxied to the API), or
`npm run build` there and let the main server serve the built static files in production
(`npm run build && npm start` at the repo root of `ControlPlane/`).

Without a real `ANTHROPIC_API_KEY`, `/api/npcs/:id/dialogue` still responds successfully with a
generic fallback line rather than failing - useful for testing the full pipeline before you have
a key.

## Running with Docker

```
cd ControlPlane
cp .env.example .env   # fill in real secrets first - the container refuses to boot without them
mkdir -p data           # bind-mounted for the SQLite file; must be writable by uid/gid 1000
docker compose up -d --build
curl http://localhost:8787/api/health
```

Notes on the image (`Dockerfile`):
- Multi-stage build: the backend and the admin web UI (`web/`) are compiled in separate stages,
  then only their production output + production `node_modules` are copied into a slim
  `node:20-bookworm-slim` runtime image - `better-sqlite3`'s native addon is compiled in a
  full `node:20-bookworm` stage sharing the same glibc/Debian release as the runtime image, so
  the compiled binary stays valid without shipping the compiler toolchain.
- Runs as the image's built-in `node` user (uid/gid 1000, matching the default first user on
  most Linux dev machines) rather than root, so a bind-mounted `./data` directory owned by a
  typical dev account is writable out of the box - if your host user has a different uid/gid,
  either `chown` the `data/` directory to match, or add a `user:` override in
  `docker-compose.yml`.
- `docker-compose.yml` pins `PORT` and `DB_PATH` explicitly (overriding whatever `.env` says) so
  they always agree with the port mapping and the `./data` volume.
- `docker-compose.yml` also pins `NODE_ENV=production`, so the admin session cookie carries the
  `Secure` flag. Browsers treat `http://localhost` as a secure context, so logging in locally
  works. Logging in from another machine over plain `http://<lan-ip>:8787` does **not**: put a
  TLS reverse proxy (Caddy, nginx, Traefik) in front for LAN/remote access. The game server's
  `X-Server-Secret` header is also sent in cleartext without TLS.
- A `HEALTHCHECK` hits `/api/health` every 30s using Node's built-in `fetch` (no extra `curl`
  package needed in the slim image) - `docker compose ps` shows `healthy`/`unhealthy` accordingly.

`docker compose logs -f`, `docker compose restart`, `docker compose down` work as usual. The
SQLite file lives on the host at `ControlPlane/data/control-plane.sqlite3` and survives container
restarts/rebuilds since it's a bind mount, not stored inside the container.

## Two separate secrets - do not reuse one for the other

- `GAME_SERVER_SHARED_SECRET`: sent by the UE5 dedicated server as the `X-Server-Secret` header on
  every server-to-server call. Set the identical value in the dedicated server's environment as
  `SHADOWGODS_SERVER_SHARED_SECRET` (see `Game/Docs/control-plane-integration.md`).
- `ADMIN_TOKEN`: typed once into the admin web UI's login form (`POST /api/auth/login`), which
  then issues a short-lived signed session cookie (signed with the separate `SESSION_SECRET`) -
  the game server never sends this.

Both are single-shared-secret schemes (no per-user accounts/RBAC) - fine for solo-owner/LAN
testing, not for anything beyond that; see `GDD` non-goals in the wider project plan.

## API

| Method | Path | Auth | Purpose |
|---|---|---|---|
| GET | `/api/health` | none | liveness check |
| POST | `/api/auth/login` | `{ token }` body | issues the admin session cookie |
| POST | `/api/auth/logout` | admin session | clears the cookie (sessions are stateless: a copied cookie stays valid until its 4h expiry) |
| GET | `/api/balance` | admin session OR server secret | `{ version, params }` |
| PUT | `/api/balance/:key` | admin session | `{ value: number }` - upsert one numeric param, bumps `version` |
| GET | `/api/npcs` | admin session | list authored + dynamic NPCs |
| POST | `/api/npcs` | admin session | create an authored NPC |
| PATCH | `/api/npcs/:id` | admin session | edit prompt/model/temperature/etc. |
| DELETE | `/api/npcs/:id` | admin session | delete an NPC + its conversation history |
| POST | `/api/npcs/register` | server secret | dedicated server registers a dynamically-spawned NPC |
| POST | `/api/npcs/:id/dialogue` | server secret | `{ playerId, playerLine, worldContextTags? }` → `{ line }`, with a 5s timeout (no retries) and a graceful fallback line on any failure; rate-limited to 30/min per caller |

## Seeded vertical-slice NPCs

The vertical slice's NPCs placed in Emberfall Vale expect authored NPCs with ids
`npc_eric_herald` (Eric's Herald) and `npc_millhaven_trader` (Millhaven Trader); see
`GDD/data-dictionary.md`. They are seeded automatically on boot (`src/services/db/index.ts`,
`INSERT OR IGNORE`), so an existing database gains a newly added one on its next restart, and edits
you make in the admin UI's NPCs tab are kept across restarts. If you delete one, restarting the
service recreates the default.

## Agent-voiced NPC test mode

`NPC_LLM_PROVIDER=agent-bridge` (refused when `NODE_ENV=production`) replaces only the Anthropic
call. Each request's exact system prompt and messages go to a bridge directory, where a test
agent (for example one Claude Code subagent per NPC) writes the line. See
`scripts/start-agent-test-server.sh`, `scripts/npc-agent-bridge.mjs` and
`Game/Docs/agent-npc-test-mode.md`.
NPCs created through `POST /api/npcs` are always `origin: "authored"`; the field is not part of
the request body.

## Data

Single SQLite file at `DB_PATH` (default `./data/control-plane.sqlite3`, gitignored). No
migrations framework - the schema is created on first run. Not a production database; fine for
this phase (see project non-goals).
