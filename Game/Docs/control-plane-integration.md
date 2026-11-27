# Wiring the dedicated server to the Control Plane

The dedicated server (`ShadowGodsServer` target) talks to the Node.js Control Plane
(`/ControlPlane`, see its own README) over plain HTTP via two GameInstanceSubsystems in the
`ShadowGodsControlPlaneClient` module: `UShadowGodsBalanceSubsystem` (polls `/api/balance` every
45s) and `UShadowGodsControlPlaneNpcProvider` (implements `UShadowGodsNpcDialogueProvider` for
NPC dialogue + dynamic-NPC registration).

## Required environment variables (set before launching the dedicated server)

| Variable | Purpose | Example |
|---|---|---|
| `SHADOWGODS_CONTROL_PLANE_URL` | Base URL of the running Control Plane | `http://localhost:8787` (same machine) or `http://<control-plane-host>:8787` |
| `SHADOWGODS_SERVER_SHARED_SECRET` | Must exactly match the Control Plane's `GAME_SERVER_SHARED_SECRET` env var - **not** the admin panel's `ADMIN_TOKEN**, those are deliberately separate secrets (see `ControlPlane/README.md`) | any long random string |

Neither value is hardcoded anywhere in the C++ - see
`UShadowGodsControlPlaneNpcProvider::Initialize` / `UShadowGodsBalanceSubsystem::Initialize`,
which read them via `FPlatformMisc::GetEnvironmentVariable` and fall back to
`http://localhost:8787` (empty secret) only for same-machine local testing.

## Launching for a same-machine test, then a two-machine test

1. Start the Control Plane first (`cd ControlPlane && npm run dev` or `npm start`, see its
   README for `.env` setup) - note the port it listens on (default 8787) and its
   `GAME_SERVER_SHARED_SECRET`.
2. Launch the dedicated server with matching env vars, e.g. (Windows `cmd`):
   ```
   set SHADOWGODS_CONTROL_PLANE_URL=http://localhost:8787
   set SHADOWGODS_SERVER_SHARED_SECRET=<same value as ControlPlane's .env>
   ShadowGodsServer.exe Continent_01_P -server -log
   ```
   `ShadowGodsServer` only builds with a source-built engine. With the launcher-installed UE 5.8,
   run the dedicated server from the editor binary instead (uncooked, same code path):
   ```
   "<UE_5.8 install>\Engine\Binaries\Win64\UnrealEditor.exe" "<path>\Game\ShadowGods.uproject" Continent_01_P -server -log
   ```
   or in the editor, Play > Net Mode "Play As Client" (PIE starts a dedicated server for you).
3. Launch a client on the **same** machine first to sanity-check: `ShadowGods.exe 127.0.0.1`.
4. For a real two-machine test: run the server on this machine, note its LAN IP
   (`ipconfig`/`ip addr`), open the game's listen port (default 7777/UDP) on the firewall, then
   from the second machine run `ShadowGods.exe <server-lan-ip>`. If that second machine also needs
   to reach the Control Plane's web admin panel, point a browser at
   `http://<control-plane-host>:8787` (the admin panel is a normal web page, not something the
   game client needs).

## What "NPC via LLM" actually exercises end to end

`AShadowGodsNPCActor::OnInteract_Implementation` (fires when a player presses Interact - `E` by
default, see `Config/DefaultInput.ini` - while looking at an NPC actor) sends a fixed opening line
to `UShadowGodsNpcDialogueProvider::RequestDialogue`, which POSTs to the Control Plane's
`/api/npcs/:id/dialogue`, which calls the Anthropic API using that NPC's admin-panel-configured
system prompt, and returns the line back down the chain to
`AShadowGodsNPCActor::OnDialogueLineReceived` (currently just logged via `LogShadowGods` and a
Blueprint event stub - wire a speech-bubble widget to that event once one exists). This is real,
working wiring - what's NOT built this phase is a chat-input UI, so the "player line" sent is
always the fixed string `"Hello."` (see the code comment in `ShadowGodsNPCActor.cpp`).
