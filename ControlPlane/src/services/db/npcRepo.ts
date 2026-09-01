import { db } from "./index";
import { nowIso } from "../../util/ids";
import type { NpcRow, NpcOrigin } from "./types";

const selectAllStmt = db.prepare<[], NpcRow>(`SELECT * FROM npcs ORDER BY created_at ASC`);
const selectByIdStmt = db.prepare<[string], NpcRow>(`SELECT * FROM npcs WHERE id = ?`);
const deleteConversationsStmt = db.prepare<[string]>(`DELETE FROM npc_conversations WHERE npc_id = ?`);
const deleteNpcStmt = db.prepare<[string]>(`DELETE FROM npcs WHERE id = ?`);

const insertStmt = db.prepare(`
  INSERT INTO npcs (
    id, origin, display_name, system_prompt, lore_tags_json, provider, model,
    temperature, max_tokens, memory_window_turns, spawned_by_server_session_id,
    created_at, updated_at
  ) VALUES (
    @id, @origin, @displayName, @systemPrompt, @loreTagsJson, @provider, @model,
    @temperature, @maxTokens, @memoryWindowTurns, @spawnedByServerSessionId,
    @createdAt, @updatedAt
  )
`);

export interface NewNpcInput {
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
}

export function listNpcs(): NpcRow[] {
  return selectAllStmt.all();
}

export function getNpcById(id: string): NpcRow | undefined {
  return selectByIdStmt.get(id);
}

export function insertNpc(input: NewNpcInput): NpcRow {
  const timestamp = nowIso();
  insertStmt.run({
    id: input.id,
    origin: input.origin,
    displayName: input.displayName,
    systemPrompt: input.systemPrompt,
    loreTagsJson: JSON.stringify(input.loreTags),
    provider: input.provider,
    model: input.model,
    temperature: input.temperature,
    maxTokens: input.maxTokens,
    memoryWindowTurns: input.memoryWindowTurns,
    spawnedByServerSessionId: input.spawnedByServerSessionId,
    createdAt: timestamp,
    updatedAt: timestamp,
  });
  // Non-null: we just inserted this row inside the same synchronous call.
  return getNpcById(input.id)!;
}

/** Column-level partial update. Keys must come from the fixed allowlist below. */
export interface NpcPatchInput {
  displayName?: string;
  systemPrompt?: string;
  loreTags?: string[];
  provider?: string;
  model?: string;
  temperature?: number;
  maxTokens?: number;
  memoryWindowTurns?: number;
}

const PATCH_COLUMN_MAP: Record<keyof NpcPatchInput, string> = {
  displayName: "display_name",
  systemPrompt: "system_prompt",
  loreTags: "lore_tags_json",
  provider: "provider",
  model: "model",
  temperature: "temperature",
  maxTokens: "max_tokens",
  memoryWindowTurns: "memory_window_turns",
};

export function patchNpc(id: string, patch: NpcPatchInput): NpcRow | undefined {
  const setClauses: string[] = [];
  const values: Record<string, unknown> = { id, updatedAt: nowIso() };

  for (const key of Object.keys(patch) as (keyof NpcPatchInput)[]) {
    const column = PATCH_COLUMN_MAP[key];
    const paramName = `p_${key}`;
    setClauses.push(`${column} = @${paramName}`);
    values[paramName] = key === "loreTags" ? JSON.stringify(patch.loreTags ?? []) : patch[key];
  }

  if (setClauses.length === 0) {
    return getNpcById(id);
  }

  setClauses.push("updated_at = @updatedAt");
  const sql = `UPDATE npcs SET ${setClauses.join(", ")} WHERE id = @id`;
  const result = db.prepare(sql).run(values);
  if (result.changes === 0) return undefined;
  return getNpcById(id);
}

export const deleteNpc = db.transaction((id: string): boolean => {
  const existing = getNpcById(id);
  if (!existing) return false;
  deleteConversationsStmt.run(id);
  deleteNpcStmt.run(id);
  return true;
});
