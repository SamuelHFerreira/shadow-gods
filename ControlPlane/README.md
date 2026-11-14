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
| POST | `/api/auth/logout` | admin session | clears it |
| GET | `/api/balance` | admin session OR server secret | `{ version, params }` |
| PUT | `/api/balance/:key` | admin session | upsert one param, bumps `version` |
| GET | `/api/npcs` | admin session | list authored + dynamic NPCs |
| POST | `/api/npcs` | admin session | create an authored NPC |
| PATCH | `/api/npcs/:id` | admin session | edit prompt/model/temperature/etc. |
| DELETE | `/api/npcs/:id` | admin session | delete an NPC + its conversation history |
| POST | `/api/npcs/register` | server secret | dedicated server registers a dynamically-spawned NPC |
| POST | `/api/npcs/:id/dialogue` | server secret | `{ playerId, playerLine, worldContextTags? }` → `{ line }`, with a 4-6s timeout and a graceful fallback line on any failure |

## Seeding the vertical-slice NPC

The vertical slice's `AShadowGodsNPCActor` placed in Emberfall Vale expects an authored NPC with
id `npc_eric_herald` to already exist (see `GDD/data-dictionary.md`). Create it once via the admin
UI's NPCs tab (or `POST /api/npcs` directly) with `id: "npc_eric_herald"`, a system prompt
introducing Eric's herald without revealing the curse outright, and `origin: "authored"`.

## Data

Single SQLite file at `DB_PATH` (default `./data/control-plane.sqlite3`, gitignored). No
migrations framework - the schema is created on first run. Not a production database; fine for
this phase (see project non-goals).
