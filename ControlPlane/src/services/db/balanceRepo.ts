import { db } from "./index";
import { nowIso } from "../../util/ids";
import type { BalanceParamRow } from "./types";

const selectAllStmt = db.prepare<[], BalanceParamRow>(`SELECT key, value_json, updated_at, updated_by FROM balance_params`);
const selectVersionStmt = db.prepare<[], { version: number }>(`SELECT version FROM balance_meta WHERE id = 1`);
const upsertParamStmt = db.prepare(`
  INSERT INTO balance_params (key, value_json, updated_at, updated_by)
  VALUES (@key, @valueJson, @updatedAt, @updatedBy)
  ON CONFLICT(key) DO UPDATE SET
    value_json = excluded.value_json,
    updated_at = excluded.updated_at,
    updated_by = excluded.updated_by
`);
const bumpVersionStmt = db.prepare(`UPDATE balance_meta SET version = version + 1 WHERE id = 1`);

export function getBalanceSnapshot(): { version: number; params: Record<string, unknown> } {
  const version = selectVersionStmt.get()?.version ?? 0;
  const rows = selectAllStmt.all();
  const params: Record<string, unknown> = {};
  for (const row of rows) {
    try {
      params[row.key] = JSON.parse(row.value_json);
    } catch {
      // Corrupt row (should not happen since we always write via JSON.stringify) - skip it
      // rather than fail the whole snapshot for every other key.
    }
  }
  return { version, params };
}

/** Upserts one balance param and bumps the global version, atomically. */
export const upsertBalanceParam = db.transaction((key: string, value: unknown, updatedBy: string) => {
  upsertParamStmt.run({ key, valueJson: JSON.stringify(value), updatedAt: nowIso(), updatedBy });
  bumpVersionStmt.run();
  const version = selectVersionStmt.get()?.version ?? 0;
  return { key, value, version };
});
