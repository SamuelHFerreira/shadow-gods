import { cleanup } from "./setup";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { after, before, describe, test } from "node:test";
import type { FastifyInstance } from "fastify";
import { buildServer } from "../src/server";
import { dialogueBodySchema } from "../src/schemas/dialogue";

/**
 * The limits a dialogue request's world-context tags have to stay inside. The game server builds its
 * request to fit them (ShadowGodsNpcDialogue in Game/Source/ShadowGods/Public/Net/ShadowGodsNpcDialogueProvider.h);
 * a request over them is a 400, which the player only ever sees as the NPC's canned line. Change a
 * number here only together with that header: the last test fails until the two agree.
 */
const MAX_TAGS = 20;
const MAX_TAG_LENGTH = 120;

const GAME_DIR = path.join(__dirname, "..", "..", "Game");
const GAME_HEADER = path.join(GAME_DIR, "Source", "ShadowGods", "Public", "Net", "ShadowGodsNpcDialogueProvider.h");

/** No NPC has this id, so a request the schema accepts stops at the route's 404 and never reaches the model. */
const NO_SUCH_NPC = "npc_does_not_exist";

const body = (worldContextTags: string[]) => ({ playerId: "player-1", playerLine: "Hello.", worldContextTags });
/** `count` distinct tags of `length` characters. */
const tags = (count: number, length = 12) => Array.from({ length: count }, (_, i) => String(i).padStart(length, "t"));

let app: FastifyInstance;

before(async () => {
  app = await buildServer();
  await app.ready();
});

after(async () => {
  await app.close();
  cleanup();
});

describe("dialogue world-context tags", () => {
  test("the schema takes exactly the limit and no more", () => {
    assert.ok(dialogueBodySchema.safeParse(body(tags(MAX_TAGS, MAX_TAG_LENGTH))).success, `${MAX_TAGS} tags of ${MAX_TAG_LENGTH} characters`);
    assert.ok(dialogueBodySchema.safeParse({ playerId: "player-1", playerLine: "Hello." }).success, "no tags at all");
    assert.ok(!dialogueBodySchema.safeParse(body(tags(MAX_TAGS + 1))).success, `${MAX_TAGS + 1} tags`);
    assert.ok(!dialogueBodySchema.safeParse(body([...tags(2), "x".repeat(MAX_TAG_LENGTH + 1)])).success, `a tag of ${MAX_TAG_LENGTH + 1} characters`);
    assert.ok(!dialogueBodySchema.safeParse(body([...tags(2), ""])).success, "an empty tag");
  });

  test("the route lets the biggest valid request through and answers 400 to more", async () => {
    // Validation runs before the NPC lookup: a request that passes it stops at the 404 for the NPC that
    // does not exist, one that fails it is a 400. Either way nothing is sent to the model.
    const post = (worldContextTags: string[]) =>
      app.inject({
        method: "POST",
        url: `/api/npcs/${NO_SUCH_NPC}/dialogue`,
        headers: { "x-server-secret": process.env.GAME_SERVER_SHARED_SECRET! },
        payload: body(worldContextTags),
      });

    assert.equal((await post(tags(MAX_TAGS, MAX_TAG_LENGTH))).statusCode, 404, "the biggest valid request gets past validation");

    const tooMany = await post(tags(MAX_TAGS + 1));
    assert.equal(tooMany.statusCode, 400);
    assert.equal(tooMany.json().details[0].path, "worldContextTags");

    const tooLong = await post([...tags(2), "x".repeat(MAX_TAG_LENGTH + 1)]);
    assert.equal(tooLong.statusCode, 400);
    assert.equal(tooLong.json().details[0].path, "worldContextTags.2");
  });

  test("the game's limits are the schema's", (t) => {
    if (!fs.existsSync(GAME_DIR)) {
      t.skip("the game's source is not next to the Control Plane");
      return;
    }
    assert.ok(fs.existsSync(GAME_HEADER), "ShadowGodsNpcDialogueProvider.h is where this test looks for it; if it moved, update GAME_HEADER");
    const header = fs.readFileSync(GAME_HEADER, "utf8");
    const limit = (name: string): number => {
      const match = new RegExp(`\\b${name}\\s*=\\s*(\\d+)\\s*;`).exec(header);
      assert.ok(match, `${name} is declared in ShadowGodsNpcDialogueProvider.h`);
      return Number(match[1]);
    };
    assert.equal(limit("MaxWorldContextTags"), MAX_TAGS);
    assert.equal(limit("MaxWorldContextTagLength"), MAX_TAG_LENGTH);
  });
});
