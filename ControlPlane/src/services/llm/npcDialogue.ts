import type { FastifyBaseLogger } from "fastify";
import { config } from "../../config";
import type { ConversationRow, NpcRow } from "../db/types";
import { generateNpcLine as generateNpcLineViaAnthropic, type NpcDialogueResult } from "./anthropicClient";
import { generateNpcLineViaAgentBridge } from "./agentBridgeClient";

/** Generates one NPC line with the configured provider (the agent bridge exists for testing only). */
export function generateNpcLine(
  npc: NpcRow,
  history: ConversationRow[],
  playerLine: string,
  worldContextTags: string[] | undefined,
  log: FastifyBaseLogger,
): Promise<NpcDialogueResult> {
  return config.npcLlmProvider === "agent-bridge"
    ? generateNpcLineViaAgentBridge(npc, history, playerLine, worldContextTags, log)
    : generateNpcLineViaAnthropic(npc, history, playerLine, worldContextTags, log);
}
