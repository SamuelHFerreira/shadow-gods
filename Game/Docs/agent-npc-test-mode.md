# Agent-voiced NPC test mode

LLM-voiced NPC dialogue normally needs the Control Plane's shared secret and an Anthropic API key.
This test mode exercises the same pipeline without either: an isolated Control Plane runs with
`NPC_LLM_PROVIDER=agent-bridge`, and each NPC's lines are written by an agent. In practice that
agent is one Claude Code subagent per NPC, and the session that launched the test reviews the
whole conversation.

Only the model call is replaced. Everything around it is the production code path:

```text
player presses E -> server AShadowGodsNPCActor -> HTTP POST /api/npcs/:id/dialogue (X-Server-Secret)
  -> Control Plane: auth, NPC lookup, conversation memory, prompt builder
  -> [agent bridge: requests/<id>.json  ->  NPC agent  ->  responses/<id>.json]   (instead of the Anthropic API)
  -> conversation stored -> HTTP 200 { line } -> multicast -> client HUD message feed
```

The request file holds exactly the `system` prompt and `messages` the Anthropic API would have
received, so the agent answers under the same rules the production model gets: the fixed
preamble, the NPC's persona and lore, the conversation history and the scene-context tags.

## Safety

- The Control Plane refuses to start in this mode when `NODE_ENV=production`. The Docker
  container always runs with `NODE_ENV=production`, so a deployed Control Plane can never
  hand real players' dialogue to the bridge.
- `ControlPlane/scripts/start-agent-test-server.sh` starts a separate instance for the test:
  - its own SQLite database, bridge directory and freshly generated secrets, all under the
    work directory you give it;
  - a clean environment (`env -i`), with the working directory set so that `dotenv` never loads
    `ControlPlane/.env`.

  It never sees the real shared secret or API key, and leaves the real database alone.
- Bridge file names contain only server-generated UUIDs. The NPC id lives inside the JSON.

## Running it

1. **Start the test Control Plane** (WSL or any machine with Node 18+):

   ```bash
   ControlPlane/scripts/start-agent-test-server.sh <work dir> 8797
   ```

   `NPC_AGENT_BRIDGE_TIMEOUT_MS` (default 120000) is how long a request waits for its agent
   before the player gets the fallback line.

2. **Start one agent per NPC.** Each one loops on:

   ```bash
   node ControlPlane/scripts/npc-agent-bridge.mjs wait  --dir <work dir>/bridge --npc npc_eric_herald
   node ControlPlane/scripts/npc-agent-bridge.mjs reply --dir <work dir>/bridge --id <request id> [--note '<QA note>'] <<'LINE'
   <the NPC's line>
   LINE
   ```

   `wait` blocks until a request for that NPC arrives, claims it and prints the system prompt
   and the conversation. It exits with 3 when nothing arrived before its timeout (wait again)
   and 4 when the session has ended. `--note` records a QA observation next to the line; players
   never see it.

   With Claude Code, ask it to start one subagent per NPC with those two commands. The seeded NPCs
   are `npc_eric_herald` (Eric's Herald) and `npc_millhaven_trader` (Millhaven Trader). The
   Shrine has no voice.

3. **Run a dedicated server against the test Control Plane, plus an autoplay client** that waits
   for replies (see the multiplayer smoke test in `playing-and-testing.md`):

   ```text
   set SHADOWGODS_CONTROL_PLANE_URL=http://localhost:8797
   set SHADOWGODS_SERVER_SHARED_SECRET=<contents of <work dir>/server-secret>
   set SHADOWGODS_NPC_DIALOGUE_TIMEOUT_SECONDS=150
   UnrealEditor-Cmd.exe <path>\ShadowGods.uproject /Game/Maps/Continent_01/Continent_01_P -server -difficulty=easy -log
   UnrealEditor-Cmd.exe <path>\ShadowGods.uproject 127.0.0.1 -game -nullrhi -autoplay=average -AutoPlayDialogueWait=150 -AutoPlayReport=npcclient
   ```

   `SHADOWGODS_NPC_DIALOGUE_TIMEOUT_SECONDS` raises the server's HTTP timeout (6 s by default)
   above the bridge's, because an agent is slower than the API. With
   `-AutoPlayDialogueWait=<seconds>`, the bot stays with an NPC that is composing a reply, the way
   a player reads dialogue. It also waits for the final hand-in's reply before finishing. Every
   dialogue line the client's HUD showed lands in the report's `dialogue` array and in its event
   log ("Heard ...").

4. **Review and end the session:**

   ```bash
   node ControlPlane/scripts/npc-agent-bridge.mjs transcript --dir <work dir>/bridge --check
   node ControlPlane/scripts/npc-agent-bridge.mjs end --dir <work dir>/bridge
   ```

   `transcript` lists every request with its scene context, the line, the latency and the
   outcome (answered, late or timed out). `--check` flags lines that break the preamble's rules:
   more than two sentences, asterisked actions, or words that may break the fourth wall. `end`
   makes the waiting agents stop and write their reports.

## What it checks, and what it doesn't

It checks:
- The server's HTTP call, the shared-secret check and the 401 without it.
- The NPC lookup and the per-player conversation memory.
- That the prompt the model gets is coherent: the persona, the lore and the scene tags make
  sense together.
- Timeouts and fallbacks, including a reply that arrives too late.
- One request in flight per NPC (`AShadowGodsNPCActor::IsAwaitingDialogue`, replicated).
- Replication of the line to the client, and what a player reads in the feed.

It doesn't check the Anthropic API call itself (the SDK request, its latency, or the API key) or
how a different model would phrase the lines. Run the normal Control Plane with a real key for
that.
