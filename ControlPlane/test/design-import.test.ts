import "./enable-import-requests";
import { ADMIN_TOKEN, cleanup, testDir } from "./setup";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { after, before, test } from "node:test";
import type { FastifyInstance } from "fastify";
import { buildServer } from "../src/server";

let app: FastifyInstance;
let session = "";

before(async () => {
  app = await buildServer();
  await app.ready();
  const login = await app.inject({ method: "POST", url: "/api/auth/login", payload: { token: ADMIN_TOKEN } });
  session = login.cookies.find((c) => c.name === "cp_session")!.value;
});

after(async () => {
  await app.close();
  cleanup();
});

test("an import request is a file in pending/ that the Windows helper picks up", async () => {
  const bad = await app.inject({ method: "POST", url: "/api/design/import-requests", cookies: { cp_session: session }, payload: { assets: ["../x"] } });
  assert.equal(bad.statusCode, 400);

  const res = await app.inject({ method: "POST", url: "/api/design/import-requests", cookies: { cp_session: session }, payload: { assets: ["Crate_New"], note: "test" } });
  assert.equal(res.statusCode, 201);
  const { request, helper } = res.json();
  assert.match(request.id, /^\d{8}T\d{6}Z_[0-9a-f]{8}$/);
  assert.equal(helper, "Game\\Tools\\art\\process_import_requests.bat");
  const file = path.join(testDir, "import-requests", "pending", `${request.id}.json`);
  const written = JSON.parse(fs.readFileSync(file, "utf8"));
  assert.deepEqual(written.assets, ["Crate_New"]);
  assert.equal(written.steps, "meshes");

  const list = await app.inject({ method: "GET", url: "/api/design/import-requests", cookies: { cp_session: session } });
  assert.deepEqual(list.json().requests, [{ id: request.id, status: "pending", createdAt: request.createdAt.replace(/\.\d+Z$/, "Z") }]);
});
