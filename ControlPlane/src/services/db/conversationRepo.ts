import { db } from "./index";
import { nowIso } from "../../util/ids";
import type { ConversationRole, ConversationRow } from "./types";

const insertStmt = db.prepare(`
  INSERT INTO npc_conversations (npc_id, player_id, role, content, created_at)
  VALUES (@npcId, @playerId, @role, @content, @createdAt)
`);

// Fetch the most recent `limit` rows (by id desc) then the caller reverses
// them to chronological order for building the LLM message history.
const selectRecentStmt = db.prepare<[string, string, number], ConversationRow>(`
  SELECT * FROM npc_conversations
  WHERE npc_id = ? AND player_id = ?
  ORDER BY id DESC
  LIMIT ?
`);

export function appendConversationTurn(npcId: string, playerId: string, role: ConversationRole, content: string): void {
  insertStmt.run({ npcId, playerId, role, content, createdAt: nowIso() });
}

/** Returns the last `turnCount` conversational turns (player+npc pairs) in chronological order. */
export function getRecentConversation(npcId: string, playerId: string, turnCount: number): ConversationRow[] {
  if (turnCount <= 0) return [];
  const rows = selectRecentStmt.all(npcId, playerId, turnCount * 2);
  return rows.reverse();
}
