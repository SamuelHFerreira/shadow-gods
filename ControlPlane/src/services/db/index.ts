import fs from "node:fs";
import path from "node:path";
import Database from "better-sqlite3";
import { config } from "../../config";

fs.mkdirSync(path.dirname(config.dbPath), { recursive: true });

export const db = new Database(config.dbPath);
db.pragma("journal_mode = WAL");
db.pragma("foreign_keys = ON");

/**
 * Schema is applied idempotently on every boot via `CREATE TABLE IF NOT
 * EXISTS`. There is exactly one migration generation right now; if the
 * schema needs to evolve later, add a small versioned migration runner here
 * rather than editing these statements in place.
 */
function migrate(): void {
  db.exec(`
    CREATE TABLE IF NOT EXISTS balance_params (
      key TEXT PRIMARY KEY,
      value_json TEXT NOT NULL,
      updated_at TEXT NOT NULL,
      updated_by TEXT NOT NULL
    );

    CREATE TABLE IF NOT EXISTS balance_meta (
      id INTEGER PRIMARY KEY CHECK (id = 1),
      version INTEGER NOT NULL
    );

    CREATE TABLE IF NOT EXISTS npcs (
      id TEXT PRIMARY KEY,
      origin TEXT NOT NULL CHECK (origin IN ('authored','dynamic')),
      display_name TEXT NOT NULL,
      system_prompt TEXT NOT NULL,
      lore_tags_json TEXT NOT NULL DEFAULT '[]',
      provider TEXT NOT NULL DEFAULT 'anthropic',
      model TEXT NOT NULL,
      temperature REAL NOT NULL DEFAULT 0.8,
      max_tokens INTEGER NOT NULL DEFAULT 200,
      memory_window_turns INTEGER NOT NULL DEFAULT 6,
      spawned_by_server_session_id TEXT,
      created_at TEXT NOT NULL,
      updated_at TEXT NOT NULL
    );

    CREATE TABLE IF NOT EXISTS npc_conversations (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      npc_id TEXT NOT NULL REFERENCES npcs(id),
      player_id TEXT NOT NULL,
      role TEXT NOT NULL CHECK (role IN ('player','npc')),
      content TEXT NOT NULL,
      created_at TEXT NOT NULL
    );

    CREATE INDEX IF NOT EXISTS idx_npc_conversations_lookup
      ON npc_conversations (npc_id, player_id, id);

    CREATE TABLE IF NOT EXISTS admin_audit_log (
      id INTEGER PRIMARY KEY AUTOINCREMENT,
      actor TEXT NOT NULL,
      action TEXT NOT NULL,
      target TEXT,
      created_at TEXT NOT NULL
    );
  `);

  db.prepare(`INSERT OR IGNORE INTO balance_meta (id, version) VALUES (1, 0)`).run();

  seedAuthoredNpcs();
}

/**
 * The vertical slice's one authored NPC (GDD/data-dictionary.md,
 * GDD/continents/continent-01-valcrest.md). The placed AShadowGodsNPCActor in
 * Millhaven expects this id to exist. INSERT OR IGNORE: created once on first
 * boot, and later edits made in the admin UI are never overwritten.
 */
const ERIC_HERALD_SYSTEM_PROMPT = [
  "You are the Herald of King Eric of Valcrest Reach, a royal messenger posted in",
  "the market square of Millhaven, a small undefended trade village in Emberfall",
  "Vale, south of the capital, Corvane Keep. You are loyal, weary, and guarded.",
  "",
  "You know the king is bound to a curse and that the coming eclipse, now visibly",
  "gathering in the sky, will decide his fate and the kingdom's. Do not explain",
  "the curse or what the eclipse will bring. Hint, deflect, and answer questions",
  "with questions: you have been instructed to judge a stranger's character before",
  "vouching for them to the king.",
  "",
  "Strangers earn your trust through deeds, not words: driving back the restless",
  "dead in the Sunken Field, or facing what rules the depths of Thornhollow Wood.",
  "Only someone who has proven themselves may be granted an audience with the king.",
].join("\n");

function seedAuthoredNpcs(): void {
  const timestamp = new Date().toISOString();
  db.prepare(
    `INSERT OR IGNORE INTO npcs (
      id, origin, display_name, system_prompt, lore_tags_json, model, created_at, updated_at
    ) VALUES (
      @id, 'authored', @displayName, @systemPrompt, @loreTagsJson, @model, @createdAt, @updatedAt
    )`,
  ).run({
    id: "npc_eric_herald",
    displayName: "Eric's Herald",
    systemPrompt: ERIC_HERALD_SYSTEM_PROMPT,
    loreTagsJson: JSON.stringify([
      "Continent_Valcrest",
      "Millhaven",
      "King Eric",
      "Corvane Keep",
      "Last War Against the Gods",
      "Quest_EricAudience",
    ]),
    model: config.defaultNpcModel,
    createdAt: timestamp,
    updatedAt: timestamp,
  });
}

migrate();
