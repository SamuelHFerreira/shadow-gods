import { cleanup } from "./setup";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { after, describe, test } from "node:test";
import { config } from "../src/config";
import { db } from "../src/services/db";
import { AUTHORED_NPCS, PERSONA_REGIONS, assembleAuthoredNpcs, type AuthoredNpcSeed } from "../src/services/db/personas";

/** The persona columns of an `npcs` row, as seeded. */
interface PersonaRow {
  id: string;
  display_name: string;
  system_prompt: string;
  lore_tags_json: string;
}

/**
 * The seeded rows captured from the inline seed in src/services/db/index.ts before the personas
 * moved to personas/<region>.ts. Moving or re-ordering a persona must leave them byte-identical;
 * a new persona is appended here on purpose, in the same commit that adds it.
 */
const SNAPSHOT: PersonaRow[] = JSON.parse(
  fs.readFileSync(path.join(__dirname, "fixtures", "authored-npcs.snapshot.json"), "utf8"),
);

const toRow = (npc: AuthoredNpcSeed): PersonaRow => ({
  id: npc.id,
  display_name: npc.displayName,
  system_prompt: npc.systemPrompt,
  lore_tags_json: JSON.stringify(npc.loreTags),
});

after(() => cleanup());

describe("authored NPC personas", () => {
  test("the assembled seed list equals the snapshot", () => {
    assert.deepEqual(AUTHORED_NPCS.map(toRow), SNAPSHOT);
  });

  test("a fresh database is seeded with exactly the snapshot's rows", () => {
    const rows = db
      .prepare("SELECT id, display_name, system_prompt, lore_tags_json, origin, model FROM npcs ORDER BY rowid")
      .all() as Array<PersonaRow & { origin: string; model: string }>;
    assert.deepEqual(
      rows.map(({ id, display_name, system_prompt, lore_tags_json }) => ({ id, display_name, system_prompt, lore_tags_json })),
      SNAPSHOT,
    );
    for (const row of rows) {
      assert.equal(row.origin, "authored");
      assert.equal(row.model, config.defaultNpcModel);
    }
  });

  test("every module in personas/ is registered once", () => {
    const folder = path.join(__dirname, "..", "src", "services", "db", "personas");
    const modules = fs
      .readdirSync(folder)
      .filter((file) => file.endsWith(".ts") && file !== "index.ts" && file !== "types.ts")
      .map((file) => file.slice(0, -3))
      .sort();
    const registered = PERSONA_REGIONS.map(([region]) => region);
    assert.deepEqual([...registered].sort(), modules);
    assert.equal(new Set(registered).size, registered.length);
  });

  test("ids, prompts and lore tags are well formed", () => {
    for (const npc of AUTHORED_NPCS) {
      assert.match(npc.id, /^npc_[a-z0-9_]+$/, npc.id);
      assert.ok(npc.displayName.trim().length > 0, npc.id);
      assert.ok(npc.systemPrompt.trim().length > 0, npc.id);
      assert.ok(npc.loreTags.length > 0 && npc.loreTags.every((tag) => tag.trim().length > 0), npc.id);
    }
  });

  test("a persona id defined in two regions is refused", () => {
    const npc: AuthoredNpcSeed = { id: "npc_twice", displayName: "Twice", systemPrompt: "x", loreTags: ["t"] };
    assert.throws(
      () => assembleAuthoredNpcs([["ashveil", [npc]], ["tidemarch", [npc]]]),
      /npc_twice is defined in both personas\/ashveil\.ts and personas\/tidemarch\.ts/,
    );
    assert.deepEqual(assembleAuthoredNpcs([["ashveil", [npc]], ["tidemarch", []]]), [npc]);
  });
});
