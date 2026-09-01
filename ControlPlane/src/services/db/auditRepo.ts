import { db } from "./index";
import { nowIso } from "../../util/ids";

const insertStmt = db.prepare(`
  INSERT INTO admin_audit_log (actor, action, target, created_at)
  VALUES (@actor, @action, @target, @createdAt)
`);

/**
 * Records an audit trail entry. Never pass secret values or full NPC
 * prompts here - `action` + `target` (an id/key) only, per policy.
 */
export function writeAuditLog(actor: string, action: string, target: string | null = null): void {
  insertStmt.run({ actor, action, target, createdAt: nowIso() });
}
