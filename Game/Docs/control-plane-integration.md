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

A dedicated server never loads the client-only `ShadowGodsUI` module, so it can't name the game's
HUD class and `AShadowGodsGameMode` keeps the stock `AHUD`. That goes for a `ShadowGodsServer` build
and for the editor binary started with `-server` as in step 2 (the engine skips `ClientOnly` modules
when `IsRunningDedicatedServer()` is true, and an editor build reports that for `-server`). The
server still tells each client which HUD to use, so the client swaps in its own:
`AShadowGodsPlayerController::ClientSetHUD_Implementation` uses `ShadowGodsUI`'s HUD whenever the
server names the stock one (the client log says `HUD: the server named 'HUD'; using
'ShadowGodsHUD'.`; test: `ShadowGods.UI.HudWhenTheServerNamesTheStockOne`). Only single-process PIE,
a listen server and a standalone game load the module on the server's side and name the HUD
themselves.

## What "NPC via LLM" actually exercises end to end

Pressing Interact (`E`) near an NPC calls `AShadowGodsNPCActor::OnInteract_Implementation` on the
server, which:

1. Advances any `TalkToNpc` quest objective for that NPC's `QuestNpcID` and sends the authored
   quest lines (`DT_Quests.csv` `CompletionText`) to the player's HUD. **Quest progress never
   depends on the Control Plane**: offline, standalone and client-only sessions play the whole
   story with the authored lines.
2. If the NPC has a `NpcControlPlaneId` and a dialogue provider exists (dedicated servers, or the
   editor - `UShadowGodsControlPlaneNpcProvider::ShouldCreateSubsystem`), POSTs to
   `/api/npcs/:id/dialogue` with the player's completed quest tags and the world-state tags as
   `worldContextTags`, so the LLM-voiced line can react to the player's progress. The reply is
   multicast and shown in the message feed of every player within earshot (and passed to the
   `OnDialogueLineReceived` Blueprint event).

   The Control Plane takes at most 20 tags of up to 120 characters each; a request over either
   limit is a 400, which the player only sees as the NPC's fallback line. A player soon holds
   more than 20 tags (the game registers 239 quest tags and 40 world events, 199 and 36 of them in
   the four kingdoms), so the NPC lists what the player has done most relevant first: the newest
   completed quest and the newest world event, then the next newest of each, and so on back
   (`AShadowGodsNPCActor::GetWorldContextTags`, which uses
   `ShadowGodsNpcDialogue::BuildWorldContextTags`). The request body
   (`ShadowGodsNpcDialogue::MakeDialogueRequestBody`, which a provider builds its request with)
   sends the first 20 the Control Plane accepts - `FitWorldContextTags` also drops empty and
   over-long tags - and logs when it cuts. The limits are `MaxWorldContextTags` and
   `MaxWorldContextTagLength` in `ShadowGodsNpcDialogueProvider.h` and the schema in
   `ControlPlane/src/schemas/dialogue.ts`; `ControlPlane/test/dialogue.test.ts` fails if the two
   disagree.

There is still no chat-input UI, so the "player line" sent is always `"Hello."`. Without the
shared secret (or with the Control Plane down) the provider answers with a fallback line and the
game carries on. Each NPC has at most one request in flight
(`AShadowGodsNPCActor::IsAwaitingDialogue`, replicated). Interacting again while it's composing a
line doesn't queue another. The request times out after 6 s, or after
`SHADOWGODS_NPC_DIALOGUE_TIMEOUT_SECONDS` when that's set.

To test this pipeline without the shared secret or an API key, with agents voicing the NPCs, see
`agent-npc-test-mode.md`.
