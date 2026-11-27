import type { FastifyBaseLogger } from "fastify";
import Anthropic from "@anthropic-ai/sdk";
import { config } from "../../config";
import type { ConversationRow, NpcRow } from "../db/types";
import { buildMessages, buildSystemPrompt } from "./promptBuilder";

export const FALLBACK_LINE = "(the NPC seems distracted and doesn't respond clearly)";

export interface NpcDialogueResult {
  line: string;
  usedFallback: boolean;
}

let cachedClient: Anthropic | null | undefined;

/** Lazily constructs the Anthropic client. Returns `null` when no API key is configured. */
function getClient(): Anthropic | null {
  if (cachedClient !== undefined) return cachedClient;
  cachedClient = config.anthropicApiKey ? new Anthropic({ apiKey: config.anthropicApiKey }) : null;
  return cachedClient;
}

/**
 * Generates one line of NPC dialogue. Never throws and never hangs past
 * `config.npcDialogueTimeoutMs`: any missing API key, timeout, or API error
 * is logged server-side and resolved to a generic in-character-neutral
 * fallback line, so the calling UE5 dedicated server always gets a prompt
 * 200-shaped response instead of blocking gameplay.
 */
export async function generateNpcLine(
  npc: NpcRow,
  history: ConversationRow[],
  playerLine: string,
  worldContextTags: string[] | undefined,
  log: FastifyBaseLogger,
): Promise<NpcDialogueResult> {
  const client = getClient();
  if (!client) {
    log.warn({ npcId: npc.id }, "ANTHROPIC_API_KEY not configured; returning fallback NPC dialogue line");
    return { line: FALLBACK_LINE, usedFallback: true };
  }

  try {
    const response = await client.messages.create(
      {
        model: npc.model,
        max_tokens: npc.max_tokens,
        temperature: npc.temperature,
        system: buildSystemPrompt(npc),
        messages: buildMessages(history, playerLine, worldContextTags),
      },
      // maxRetries: 0 - the SDK retries twice by default, which would push the
      // worst case past the UE5 server's own 6s request timeout.
      { timeout: config.npcDialogueTimeoutMs, maxRetries: 0 },
    );

    const textBlock = response.content.find((block): block is Anthropic.TextBlock => block.type === "text");
    const line = textBlock?.text.trim();
    if (!line) {
      log.warn({ npcId: npc.id, stopReason: response.stop_reason }, "Anthropic response contained no usable text block");
      return { line: FALLBACK_LINE, usedFallback: true };
    }
    return { line, usedFallback: false };
  } catch (err) {
    logAnthropicError(npc.id, err, log);
    return { line: FALLBACK_LINE, usedFallback: true };
  }
}

function logAnthropicError(npcId: string, err: unknown, log: FastifyBaseLogger): void {
  if (err instanceof Anthropic.APIUserAbortError) {
    log.warn({ npcId }, "Anthropic dialogue request timed out");
  } else if (err instanceof Anthropic.AuthenticationError) {
    log.error({ npcId }, "Anthropic authentication failed - check ANTHROPIC_API_KEY");
  } else if (err instanceof Anthropic.RateLimitError) {
    log.error({ npcId }, "Anthropic rate limit hit");
  } else if (err instanceof Anthropic.APIConnectionError) {
    log.error({ npcId }, "Anthropic connection error");
  } else if (err instanceof Anthropic.APIError) {
    log.error({ npcId, status: err.status }, "Anthropic API error");
  } else {
    log.error({ npcId, err: err instanceof Error ? err.message : String(err) }, "Unexpected error calling Anthropic");
  }
}
