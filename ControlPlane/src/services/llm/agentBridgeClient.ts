import { randomUUID } from "node:crypto";
import fs from "node:fs/promises";
import path from "node:path";
import type { FastifyBaseLogger } from "fastify";
import { config } from "../../config";
import type { ConversationRow, NpcRow } from "../db/types";
import { FALLBACK_LINE, type NpcDialogueResult } from "./anthropicClient";
import { buildMessages, buildSystemPrompt } from "./promptBuilder";

/**
 * Test-mode stand-in for the Anthropic call (NPC_LLM_PROVIDER=agent-bridge).
 *
 * Each dialogue request is written to `<bridge>/requests/<requestId>.json`
 * with exactly the system prompt and messages the Anthropic API would have
 * received. An external agent - in practice one Claude Code subagent per NPC,
 * driven by `scripts/npc-agent-bridge.mjs` - claims it and writes
 * `<bridge>/responses/<requestId>.json`. Everything around the model call
 * (auth, NPC lookup, conversation memory, prompt building, the game server's
 * HTTP round-trip) stays the production code path.
 *
 * File names only ever contain the server-generated UUID; the NPC id lives
 * inside the JSON, so a request can't write outside the bridge directory.
 */

const POLL_INTERVAL_MS = 250;
const MAX_LINE_LENGTH = 1000;

async function writeJsonAtomic(filePath: string, value: unknown): Promise<void> {
  const tempPath = `${filePath}.tmp`;
  await fs.writeFile(tempPath, JSON.stringify(value, null, 2), "utf8");
  await fs.rename(tempPath, filePath);
}

/** The agent's line, "" when the response file is unusable, or undefined when it isn't there yet. */
async function readResponseLine(responsePath: string, log: FastifyBaseLogger): Promise<string | undefined> {
  let raw: string;
  try {
    raw = await fs.readFile(responsePath, "utf8");
  } catch (err) {
    if ((err as NodeJS.ErrnoException).code === "ENOENT") return undefined;
    throw err;
  }
  try {
    const parsed: unknown = JSON.parse(raw);
    const line = typeof parsed === "object" && parsed !== null ? (parsed as { line?: unknown }).line : undefined;
    if (typeof line === "string" && line.trim().length > 0 && line.trim().length <= MAX_LINE_LENGTH) {
      return line.trim();
    }
  } catch {
    // Fall through: malformed JSON is treated like an empty reply.
  }
  log.warn({ responsePath }, "agent bridge: unusable response file");
  return "";
}

export async function generateNpcLineViaAgentBridge(
  npc: NpcRow,
  history: ConversationRow[],
  playerLine: string,
  worldContextTags: string[] | undefined,
  log: FastifyBaseLogger,
): Promise<NpcDialogueResult> {
  const root = config.npcAgentBridgeDir;
  const requestId = randomUUID();
  const responsePath = path.join(root, "responses", `${requestId}.json`);
  const startedAt = Date.now();

  try {
    await Promise.all(["requests", "responses", "claims", "expired"].map((dir) => fs.mkdir(path.join(root, dir), { recursive: true })));
    await writeJsonAtomic(path.join(root, "requests", `${requestId}.json`), {
      requestId,
      npcId: npc.id,
      displayName: npc.display_name,
      model: npc.model,
      maxTokens: npc.max_tokens,
      temperature: npc.temperature,
      system: buildSystemPrompt(npc),
      messages: buildMessages(history, playerLine, worldContextTags),
      createdAt: new Date(startedAt).toISOString(),
      timeoutMs: config.npcAgentBridgeTimeoutMs,
    });
  } catch (err) {
    log.error({ npcId: npc.id, err: err instanceof Error ? err.message : String(err) }, "agent bridge: could not write the request");
    return { line: FALLBACK_LINE, usedFallback: true };
  }

  while (Date.now() - startedAt < config.npcAgentBridgeTimeoutMs) {
    try {
      const line = await readResponseLine(responsePath, log);
      if (line !== undefined) {
        log.info({ npcId: npc.id, requestId, latencyMs: Date.now() - startedAt }, "agent bridge: reply received");
        return line ? { line, usedFallback: false } : { line: FALLBACK_LINE, usedFallback: true };
      }
    } catch (err) {
      log.error({ npcId: npc.id, requestId, err: err instanceof Error ? err.message : String(err) }, "agent bridge: could not read the response");
      return { line: FALLBACK_LINE, usedFallback: true };
    }
    await new Promise((resolve) => setTimeout(resolve, POLL_INTERVAL_MS));
  }

  log.warn({ npcId: npc.id, requestId, timeoutMs: config.npcAgentBridgeTimeoutMs }, "agent bridge: no reply before the timeout");
  // Marks the request so a late reply is reported as discarded rather than silently lost.
  await writeJsonAtomic(path.join(root, "expired", `${requestId}.json`), { expiredAt: new Date().toISOString() }).catch(() => undefined);
  return { line: FALLBACK_LINE, usedFallback: true };
}
