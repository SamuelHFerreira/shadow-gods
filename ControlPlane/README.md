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
| POST | `/api/npcs/:id/dialogue` | server secret | `{ playerId, playerLine, worldContextTags? }` (at most 20 tags of up to 120 characters, else a 400) → `{ line }`, with a 5s timeout (no retries) and a graceful fallback line on any failure; rate-limited to 30/min per caller |
| | `/api/design/...` | admin session | the Design Engine tab, listed in [Design Engine tab](#design-engine-tab) |

## Seeded authored NPCs

The NPCs placed in the world expect authored NPCs with fixed ids, such as `npc_eric_herald`
(Eric's Herald), `npc_millhaven_trader` (Millhaven Trader) and Galeport's speaking NPCs; see
`GDD/data-dictionary.md`. They are seeded automatically on boot (`src/services/db/index.ts`,
`INSERT OR IGNORE`), so an existing database gains a newly added one on its next restart, and edits
you make in the admin UI's NPCs tab are kept across restarts. If you delete one, restarting the
service recreates the default.

The personas live in one module per region under `src/services/db/personas/`: `valcrest.ts`,
`galeport.ts`, and `ashveil.ts`, `tidemarch.ts`, `thistlewind.ts` and `sunwound.ts` for the four
kingdoms (empty until their data packages fill them). Each module exports
`personas: readonly AuthoredNpcSeed[]`; `personas/index.ts` concatenates them in that order and
refuses an id defined twice. To add an NPC, edit only your region's module, following
`galeport.ts` (a shared setting block, then one prompt per NPC). A new region module also needs a
line in `PERSONA_REGIONS` (`personas/index.ts`).

`test/authored-npcs.test.ts` checks the seeded rows against
`test/fixtures/authored-npcs.snapshot.json`, taken before the personas moved out of `index.ts`:
moving a persona must leave its row byte-identical, and a new persona is added to the snapshot in
the same commit.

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

## Design Engine tab

The admin UI's **Design Engine** tab tries out the asset toolkit
[shadow-god-design-engine](../Game/Tools/shadow-god-design-engine/README.md) (SGDE) by hand:

1. **Reference image**: upload a PNG, JPEG, WebP or GIF (drag and drop or file picker).
2. **What the engine measures** (`sgde refs show`): palette swatches with their shares (the whole
   image and inside the silhouette), the value key as a lightness histogram, saturation and
   temperature, and the subject mask with its measured ratios and confidence.
3. **Draft a spec** (`sgde refs propose`): pick a kind (`airship`, `npc`, `prop`, `env_piece`), a
   blueprint region and a name. The result shows the measured proportions with their confidence
   and source (measured, clamped or region default), and the palette mapped onto blueprint
   material families.
4. **Spec editor and preview build**: edit the draft JSON, then build it with `sgde build` into a
   scratch folder and see its previews, triangle counts and sizes. Only `airship` drafts build as
   they are; the other draft kinds have no generator yet, so change `kind` (to `lathe_prop`,
   `crate`, `barrel` or `rock`) and adapt `params` first.
5. **Add to the game**:
   - **Save spec to engine** writes `specs/<kit in lower case>/<name in snake case>.json` in the
     engine folder. The engine validates it first (`sgde build --check`). An existing file is only
     replaced after you confirm, and a name another spec already uses is refused (Unreal ignores
     case, so this check does too).
   - **Build into design output** builds the saved spec into `<art root>/Source/Design/Meshes`
     (manifest, `.glb`, previews), which the next art import picks up. If the build would replace
     assets that another spec built, you are asked first. For example, an airship whose name
     does not start with `Airship_` is named after its class and would replace that class's ship.
   - **Request import into game** queues an import request (off by default, see below).

The **Library** lists every spec under `specs/` and every asset in the design output's
`manifest.json` (airships, harbour props, rocks, props, the panorama), with previews. Click one
for its assets and spec, and **Load into editor** to rebuild or vary it.

Uploaded references are analysed for palette, proportions and silhouette only, and never copied
into game assets. Images that show the reference (the upload and the proposal overlay) are for
local review only.

### Running it

The tab needs Python 3.12 with numpy, scipy and Pillow (SGDE's own requirements) and the engine
folder; `npm run dev` on the host finds the engine next to `ControlPlane/`. The Docker image
contains neither, so in Docker the tab reports that the engine is unavailable unless you mount
the engine and the art root and add Python to the image.

Long work runs as jobs: a request returns `202 { job }` and the UI polls
`GET /api/design/jobs/:id`. An analysis takes about 2 s, a prop build seconds, and an airship
build 3-4 minutes. `mountain_panorama` (15-40 minutes) is refused: build it on the command line.

| Variable | Default | Purpose |
|---|---|---|
| `SGDE_ENGINE_DIR` | `../Game/Tools/shadow-god-design-engine` (next to `ControlPlane/`) | engine folder; Python runs with it as its working directory |
| `SGDE_PYTHON` | `python3` | the Python that runs `-m sgde` |
| `SGDE_ART_ROOT` | `SHADOWGODS_ART_ROOT`, else `J:\ShadowGodsArt` (`/mnt/j/ShadowGodsArt` from WSL) | art root: the design output is `<art root>/Source/Design/Meshes`; passed to SGDE as `SHADOWGODS_ART_ROOT` |
| `DESIGN_UPLOADS_DIR` | `./data/design/uploads` | uploaded references (gitignored) |
| `DESIGN_SCRATCH_DIR` | `./data/design/jobs` | one scratch folder per job (gitignored) |
| `DESIGN_MAX_CONCURRENT_JOBS` | `2` | engine jobs running at once |
| `DESIGN_MAX_QUEUED_JOBS` | `6` | jobs waiting; more get `429` |
| `DESIGN_BUILD_TIMEOUT_SECONDS` | `900` | build time limit (analysis and drafts: 120 s) |
| `DESIGN_JOB_TTL_MINUTES` | `60` | finished jobs and their folders are removed after this |
| `DESIGN_UPLOAD_TTL_HOURS` | `168` | uploads are removed after this |
| `DESIGN_MAX_UPLOADS` | `200` | at most this many uploads are kept (oldest go first) |
| `DESIGN_IMPORT_REQUESTS_ENABLED` | `false` | enables **Request import into game** |
| `DESIGN_IMPORT_REQUESTS_DIR` | `<art root>/Source/Design/import-requests` | where import requests are written |

### Importing into the game

The Unreal import needs Unreal on Windows and takes minutes, so the server never runs it. With
`DESIGN_IMPORT_REQUESTS_ENABLED=true`, **Request import into game** writes
`<requests dir>/pending/<time>_<id>.json`. On Windows, run:

```
Game\Tools\art\process_import_requests.bat [art root]
```

It moves the pending requests to `running\`, runs `build_art.bat` once with
`SHADOWGODS_ART_STEPS=meshes` (which imports every manifest asset whose `.glb` changed), then
moves them to `done\` or `failed\`. It never reads a request's content. `SGDE_IMPORT_DRY_RUN=1`
moves the files without starting Unreal. Run one copy at a time.

### API

All routes need the admin session (checked before the body is read) and are rate-limited per IP.

| Method | Path | Purpose |
|---|---|---|
| GET | `/api/design/meta` | engine availability, generator kinds, regions, limits, import-request status |
| POST | `/api/design/uploads` | `{ fileName?, dataBase64 }` (at most 15 MB, 8000 x 8000 px) → `{ upload }` |
| GET | `/api/design/uploads` | recent uploads |
| GET | `/api/design/uploads/:id/image` | the uploaded image |
| POST | `/api/design/uploads/:id/analyse` | job: `refs show` → analysis and mask image |
| POST | `/api/design/uploads/:id/propose` | `{ kind, region?, name? }` → job: `refs propose` → draft spec, measured fields, palette roles, overlay image |
| POST | `/api/design/builds` | `{ spec }` → job: preview build in a scratch folder → assets (triangles, size, slots), previews, notes |
| GET | `/api/design/jobs/:id` | job status and result |
| GET | `/api/design/jobs/:id/files/:name` | an image a job produced |
| GET | `/api/design/library` | specs and design-output assets with previews |
| GET | `/api/design/library/spec?path=<folder>/<file>.json` | one spec |
| GET | `/api/design/library/previews/:kit/:file` | a design-output preview |
| POST | `/api/design/specs` | `{ spec, overwrite? }` → job: save into `specs/<kit>/`; `409` (`exists`, `name_taken`, `other_spec`) |
| POST | `/api/design/specs/build` | `{ path, confirmReplace? }` → job: build a saved spec into the design output; fails with code `conflict` before replacing other specs' assets |
| GET | `/api/design/import-requests` | import requests and their status |
| POST | `/api/design/import-requests` | `{ assets?, note? }` → queue an import request (`403` while disabled) |

Each action (upload, analyse, propose, preview build, spec save or overwrite, output build,
import request) is written to `admin_audit_log` (actor, action, target id or path, time) and to
the server log, without image contents or the client's file name.

### Security notes

- **Auth:** every `/api/design` route requires the admin session, checked in `onRequest`, so an
  unauthenticated client cannot make the server read a 20 MB body.
- **Uploads:** base64 JSON with a per-route body limit (no multipart dependency); strict base64;
  at most 15 MB decoded. The format comes from the magic bytes (PNG, JPEG, WebP, GIF only; SVG,
  HTML and everything else are refused whatever their name or MIME type), and the pixel size
  from the header (at most 8000 x 8000). The engine checks the size again from the header
  before decoding (`--max-side`), and Pillow's decompression-bomb guard stays on. Files are
  stored as `<server id>.<ext>` (mode 600). The client's file name is display text only: it is
  sanitised, never used in a path and never logged. Identical uploads share one file; uploads
  expire and their number is capped.
- **Traversal:** ids, names, kits and spec paths are allowlisted by pattern, and every path is
  resolved and checked to stay inside its base folder, after resolving symlinks for existing
  files. Job images are served from a per-job table; a client path never reaches the file
  system. Specs are only written as `specs/<kit>/<name>.json`.
- **Command injection:** Python is started with `spawn` and an argument array (no shell) from the
  engine folder. Every argument is a server-built path or an allowlisted value. The child's
  environment is an allowlist, so no Control Plane secret reaches it.
- **Denial of service:** 2 running and 6 queued jobs at most (`429` beyond), timeouts that kill
  the process group, an 8 MB cap on engine output, per-route rate limits, panorama builds
  refused, preview meshes deleted after the build, and TTL cleanup of jobs and uploads.
  Generator parameters such as `target_triangles` are not bounded beyond the timeout.
- **XSS:** React renders engine output and file names as text (no `dangerouslySetInnerHTML`, no
  inline event handlers). Colours are checked to be `#rrggbb` before they reach a style. Image
  sources are only server-built `/api/design/` paths. Images are served with a fixed
  `Content-Type`, `X-Content-Type-Options: nosniff` and
  `Content-Security-Policy: default-src 'none'; sandbox`.
- **Path disclosure:** responses carry no server paths. Engine failures become one line (the
  message of a known input error, with paths reduced to file names, or a generic message). The
  traceback goes to the server log only.
- **Overwrites:** a spec file is never replaced without `overwrite: true` (the UI asks), never
  when it holds another spec, and a build that would replace other specs' assets in the shared
  output needs `confirmReplace`.
- **Import:** off by default. The server only writes a request file; the Windows helper never
  reads its content.
