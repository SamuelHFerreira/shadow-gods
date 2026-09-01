export type NpcOrigin = "authored" | "dynamic";
export type ConversationRole = "player" | "npc";

export interface NpcRow {
  id: string;
  origin: NpcOrigin;
  display_name: string;
  system_prompt: string;
  lore_tags_json: string;
  provider: string;
  model: string;
  temperature: number;
  max_tokens: number;
  memory_window_turns: number;
  spawned_by_server_session_id: string | null;
  created_at: string;
  updated_at: string;
}

export interface BalanceParamRow {
  key: string;
  value_json: string;
  updated_at: string;
  updated_by: string;
}

export interface ConversationRow {
  id: number;
  npc_id: string;
  player_id: string;
  role: ConversationRole;
  content: string;
  created_at: string;
}

/** Public (camelCase) shape returned by the API for an NPC. */
export interface NpcDto {
  id: string;
  origin: NpcOrigin;
  displayName: string;
  systemPrompt: string;
  loreTags: string[];
  provider: string;
  model: string;
  temperature: number;
  maxTokens: number;
  memoryWindowTurns: number;
  spawnedByServerSessionId: string | null;
  createdAt: string;
  updatedAt: string;
}

export function npcRowToDto(row: NpcRow): NpcDto {
  let loreTags: string[] = [];
  try {
    const parsed = JSON.parse(row.lore_tags_json);
    if (Array.isArray(parsed)) loreTags = parsed;
  } catch {
    loreTags = [];
  }
  return {
    id: row.id,
    origin: row.origin,
    displayName: row.display_name,
    systemPrompt: row.system_prompt,
    loreTags,
    provider: row.provider,
    model: row.model,
    temperature: row.temperature,
    maxTokens: row.max_tokens,
    memoryWindowTurns: row.memory_window_turns,
    spawnedByServerSessionId: row.spawned_by_server_session_id,
    createdAt: row.created_at,
    updatedAt: row.updated_at,
  };
}
