import { ADMIN_TOKEN, PNG_1X1, SESSION_SECRET, artRoot, cleanup, engineDir, testDir } from "./setup";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { after, before, describe, test } from "node:test";
import { signerFactory } from "@fastify/cookie";
import type { FastifyInstance, LightMyRequestResponse } from "fastify";
import { buildServer } from "../src/server";
import { db } from "../src/services/db";

let app: FastifyInstance;
let session = "";

before(async () => {
  app = await buildServer();
  await app.ready();
  const login = await app.inject({ method: "POST", url: "/api/auth/login", payload: { token: ADMIN_TOKEN } });
  assert.equal(login.statusCode, 200);
  session = login.cookies.find((c) => c.name === "cp_session")!.value;
});

after(async () => {
  await app.close();
  cleanup();
});

type Method = "GET" | "POST";

function call(method: Method, url: string, payload?: unknown, cookie: string | null = session): Promise<LightMyRequestResponse> {
  return app.inject({ method, url, payload: payload as never, cookies: cookie === null ? {} : { cp_session: cookie } });
}

function upload(bytes: Buffer, fileName = "ref.png"): Promise<LightMyRequestResponse> {
  return call("POST", "/api/design/uploads", { fileName, dataBase64: bytes.toString("base64") });
}

async function waitForJob(id: string): Promise<{ status: string; result: any; error: any }> {
  for (let i = 0; i < 200; i++) {
    const res = await call("GET", `/api/design/jobs/${id}`);
    assert.equal(res.statusCode, 200);
    const job = res.json().job;
    if (job.status === "succeeded" || job.status === "failed") return job;
    await new Promise((r) => setTimeout(r, 50));
  }
  throw new Error("job did not finish");
}

function auditActions(): string[] {
  return (db.prepare("SELECT action FROM admin_audit_log ORDER BY id").all() as Array<{ action: string }>).map((r) => r.action);
}

const crate = (name: string, extra: Record<string, unknown> = {}) => ({ kind: "crate", name, kit: "Props", seed: 4, params: {}, ...extra });

describe("auth", () => {
  const routes: Array<[Method, string, unknown?]> = [
    ["GET", "/api/design/meta"],
    ["GET", "/api/design/library"],
    ["GET", "/api/design/library/spec?path=props/crate_existing.json"],
    ["GET", "/api/design/library/previews/Props/Crate_X.png"],
    ["GET", "/api/design/uploads"],
    ["POST", "/api/design/uploads", { dataBase64: "aGVsbG8=" }],
    ["GET", `/api/design/uploads/ref_${"0".repeat(24)}/image`],
    ["POST", `/api/design/uploads/ref_${"0".repeat(24)}/analyse`, {}],
    ["POST", `/api/design/uploads/ref_${"0".repeat(24)}/propose`, { kind: "airship" }],
    ["POST", "/api/design/builds", { spec: crate("Crate_X") }],
    ["GET", `/api/design/jobs/job_${"0".repeat(24)}`],
    ["GET", `/api/design/jobs/job_${"0".repeat(24)}/files/mask.png`],
    ["POST", "/api/design/specs", { spec: crate("Crate_X") }],
    ["POST", "/api/design/specs/build", { path: "props/crate_existing.json" }],
    ["GET", "/api/design/import-requests"],
    ["POST", "/api/design/import-requests", {}],
  ];

  test("every design route needs the admin session", async () => {
    for (const [method, url, payload] of routes) {
      const res = await call(method, url, payload, null);
      assert.equal(res.statusCode, 401, `${method} ${url}`);
    }
  });

  test("forged and expired sessions are refused", async () => {
    const signer = signerFactory(SESSION_SECRET);
    const forged = signerFactory("another-secret-0123456789abcdef0123456789").sign(String(Date.now() + 60_000));
    for (const cookie of ["9999999999999", forged, signer.sign(String(Date.now() - 1000))]) {
      assert.equal((await call("GET", "/api/design/meta", undefined, cookie)).statusCode, 401);
    }
  });

  test("an unauthenticated upload is refused before its body is read", async () => {
    const big = { dataBase64: "A".repeat(4 * 1024 * 1024) };
    const res = await call("POST", "/api/design/uploads", big, null);
    assert.equal(res.statusCode, 401);
  });
});

describe("meta", () => {
  test("reports the engine, regions and limits without server paths", async () => {
    const res = await call("GET", "/api/design/meta");
    assert.equal(res.statusCode, 200);
    const meta = res.json();
    assert.equal(meta.engineAvailable, true);
    assert.deepEqual(meta.buildKinds.map((k: { kind: string }) => k.kind), ["crate", "airship", "mountain_panorama"]);
    assert.deepEqual(meta.regions, [{ name: "galeport", label: "Galeport" }]);
    assert.equal(meta.limits.maxImageSide, 8000);
    assert.equal(meta.importRequests.enabled, false);
    assert.ok(!res.body.includes(testDir));
  });
});

describe("uploads", () => {
  test("only allowlisted images, checked by magic bytes", async () => {
    const svg = Buffer.from('<svg xmlns="http://www.w3.org/2000/svg" onload="alert(1)"/>');
    assert.equal((await upload(svg, "innocent.png")).statusCode, 400);
    assert.equal((await upload(Buffer.from("<html><script>alert(1)</script></html>"), "x.jpg")).statusCode, 400);
    assert.equal((await call("POST", "/api/design/uploads", { dataBase64: "not base64!" })).statusCode, 400);
    assert.equal((await call("POST", "/api/design/uploads", { dataBase64: "aGVsbG8=", extra: 1 })).statusCode, 400);
    const huge = Buffer.from(PNG_1X1);
    huge.writeUInt32BE(9000, 16);
    const tooLarge = await upload(huge);
    assert.equal(tooLarge.statusCode, 400);
    assert.match(tooLarge.json().error, /9000x1 px/);
  });

  test("an image is stored under a server id, never under the client's name", async () => {
    const res = await upload(PNG_1X1, "../../etc/evil<img src=x onerror=alert(1)>.png");
    assert.equal(res.statusCode, 201);
    const stored = res.json().upload;
    assert.match(stored.id, /^ref_[0-9a-f]{24}$/);
    assert.equal(stored.originalName, "evil<img src=x onerror=alert(1)>.png");
    assert.deepEqual(fs.readdirSync(path.join(testDir, "uploads")).sort(), [`${stored.id}.json`, `${stored.id}.png`]);
    const again = await upload(PNG_1X1, "other.png");
    assert.equal(again.statusCode, 200);
    assert.equal(again.json().upload.id, stored.id);

    const image = await call("GET", stored.imageUrl);
    assert.equal(image.statusCode, 200);
    assert.equal(image.headers["content-type"], "image/png");
    assert.equal(image.headers["x-content-type-options"], "nosniff");
    assert.match(String(image.headers["content-security-policy"]), /sandbox/);
    assert.deepEqual(image.rawPayload, PNG_1X1);
    assert.ok(auditActions().includes("design.upload"));
  });
});

describe("jobs", () => {
  let uploadId = "";
  before(async () => {
    uploadId = (await upload(PNG_1X1)).json().upload.id;
  });

  test("analyse returns the analysis and its mask, without server paths", async () => {
    const res = await call("POST", `/api/design/uploads/${uploadId}/analyse`, {});
    assert.equal(res.statusCode, 202);
    const job = await waitForJob(res.json().job.id);
    assert.equal(job.status, "succeeded", JSON.stringify(job.error));
    assert.equal(job.result.analysis.palette[0].hex, "#112233");
    assert.ok(!JSON.stringify(job).includes(testDir));
    const mask = await call("GET", job.result.maskUrl);
    assert.equal(mask.statusCode, 200);
    assert.equal(mask.headers["content-type"], "image/png");
  });

  test("propose validates its input and names the reference by its display name", async () => {
    assert.equal((await call("POST", `/api/design/uploads/${uploadId}/propose`, { kind: "spaceship" })).statusCode, 400);
    assert.equal((await call("POST", `/api/design/uploads/${uploadId}/propose`, { kind: "airship", region: "atlantis" })).statusCode, 400);
    assert.equal((await call("POST", `/api/design/uploads/${uploadId}/propose`, { kind: "airship", name: "../x" })).statusCode, 400);
    const res = await call("POST", `/api/design/uploads/${uploadId}/propose`, { kind: "airship", region: "galeport", name: "Airship_Test" });
    assert.equal(res.statusCode, 202);
    const job = await waitForJob(res.json().job.id);
    assert.equal(job.status, "succeeded", JSON.stringify(job.error));
    assert.equal(job.result.spec.name, "Airship_Test");
    assert.deepEqual(job.result.spec.inspired_by, ["reference upload: evil<img src=x onerror=alert(1)>.png"]);
    assert.equal((await call("GET", job.result.previewUrl)).statusCode, 200);
  });

  test("preview builds check the spec and expose only images inside the job", async () => {
    const unknown = await call("POST", "/api/design/builds", { spec: { ...crate("Crate_T"), kind: "spaceship" } });
    assert.equal(unknown.statusCode, 400);
    assert.equal(unknown.json().code, "unknown_kind");
    const slow = await call("POST", "/api/design/builds", { spec: { ...crate("Horizon_T"), kind: "mountain_panorama" } });
    assert.equal(slow.json().code, "too_slow");
    assert.equal((await call("POST", "/api/design/builds", { spec: { ...crate("Crate_T"), colour: "red" } })).statusCode, 400);

    const res = await call("POST", "/api/design/builds", { spec: crate("Crate_T") });
    assert.equal(res.statusCode, 202);
    const job = await waitForJob(res.json().job.id);
    assert.equal(job.status, "succeeded", JSON.stringify(job.error));
    assert.equal(job.result.assets[0].triangles, 12);
    assert.deepEqual(job.result.previews.map((p: { name: string }) => p.name), ["Crate_T.png"]); // not /etc/passwd
    assert.deepEqual(job.result.notes, ["Crate_T: 2 directed edges repeated in Props"]);
    assert.equal((await call("GET", job.result.previews[0].url)).statusCode, 200);
    assert.equal((await call("GET", `/api/design/jobs/${res.json().job.id}/files/passwd.png`)).statusCode, 404);
    const leftovers = fs.readdirSync(path.join(testDir, "jobs", res.json().job.id), { recursive: true }).map(String);
    assert.ok(!leftovers.some((f) => f.endsWith(".glb")), "the preview job drops its meshes");
  });
});

describe("add to the game", () => {
  const specsDir = path.join(engineDir, "specs");

  test("saving refuses overwrites without confirmation and duplicate names", async () => {
    const exists = await call("POST", "/api/design/specs", { spec: crate("Crate_Existing", { notes: "new" }) });
    assert.equal(exists.statusCode, 409);
    assert.equal(exists.json().code, "exists");
    const taken = await call("POST", "/api/design/specs", { spec: { ...crate("crate_existing"), kit: "Other" } });
    assert.equal(taken.statusCode, 409);
    assert.equal(taken.json().code, "name_taken");
    assert.equal((await call("POST", "/api/design/specs", { spec: { ...crate("Crate_X"), kit: "../specs" } })).statusCode, 400);

    const overwrite = await call("POST", "/api/design/specs", { spec: crate("Crate_Existing", { notes: "new" }), overwrite: true });
    assert.equal(overwrite.statusCode, 202);
    const job = await waitForJob(overwrite.json().job.id);
    assert.equal(job.status, "succeeded", JSON.stringify(job.error));
    assert.deepEqual(job.result, { path: "props/crate_existing.json", name: "Crate_Existing", overwritten: true });
    assert.equal(JSON.parse(fs.readFileSync(path.join(specsDir, "props", "crate_existing.json"), "utf8")).notes, "new");
    assert.ok(auditActions().includes("design.spec_overwrite"));
  });

  test("a new spec is checked by the engine, then written", async () => {
    const failing = await call("POST", "/api/design/specs", { spec: crate("Crate_Bad", { notes: "FAILCHECK" }) });
    const failed = await waitForJob(failing.json().job.id);
    assert.equal(failed.status, "failed");
    assert.match(failed.error.message, /^design engine: spec.json: unknown kind 'nope'$/);
    assert.ok(!fs.existsSync(path.join(specsDir, "props", "crate_bad.json")));

    const res = await call("POST", "/api/design/specs", { spec: crate("Crate_New") });
    const job = await waitForJob(res.json().job.id);
    assert.equal(job.status, "succeeded", JSON.stringify(job.error));
    assert.equal(job.result.path, "props/crate_new.json");
    assert.equal(JSON.parse(fs.readFileSync(path.join(specsDir, "props", "crate_new.json"), "utf8")).name, "Crate_New");
    assert.ok(auditActions().includes("design.spec_save"));
  });

  test("building into the design output asks before replacing another spec's assets", async () => {
    const meshes = path.join(artRoot, "Source", "Design", "Meshes");
    fs.writeFileSync(path.join(meshes, "manifest.json"), JSON.stringify({ assets: [{ name: "Crate_New", kit: "Props", spec: "Other_Spec", glb: "Props/Crate_New.glb" }] }));
    assert.equal((await call("POST", "/api/design/specs/build", { path: "../package.json" })).statusCode, 400);
    assert.equal((await call("POST", "/api/design/specs/build", { path: "props/missing.json" })).statusCode, 404);

    const first = await call("POST", "/api/design/specs/build", { path: "props/crate_new.json" });
    assert.equal(first.statusCode, 202);
    const conflict = await waitForJob(first.json().job.id);
    assert.equal(conflict.status, "failed");
    assert.equal(conflict.error.code, "conflict");
    assert.deepEqual(conflict.error.details, { replaced: [{ asset: "Props/Crate_New", spec: "Other_Spec" }] });

    const confirmed = await call("POST", "/api/design/specs/build", { path: "props/crate_new.json", confirmReplace: true });
    const job = await waitForJob(confirmed.json().job.id);
    assert.equal(job.status, "succeeded", JSON.stringify(job.error));
    assert.ok(fs.existsSync(path.join(meshes, "Props", "Crate_New.glb")), "built into the shared output");
    assert.equal(job.result.previews[0].name, "Crate_New.png");
    assert.ok(auditActions().includes("design.build_output") && auditActions().includes("design.build_output_replace"));
  });

  test("import requests are refused while disabled", async () => {
    const res = await call("POST", "/api/design/import-requests", {});
    assert.equal(res.statusCode, 403);
    assert.equal(res.json().code, "disabled");
    assert.equal((await call("GET", "/api/design/import-requests")).json().enabled, false);
  });
});

describe("library", () => {
  test("lists specs and built assets with previews", async () => {
    const res = await call("GET", "/api/design/library");
    assert.equal(res.statusCode, 200);
    const items = res.json().items as Array<{ name: string; specPath: string | null; built: boolean; previews: Array<{ url: string }> }>;
    const existing = items.find((i) => i.name === "Crate_Existing");
    assert.equal(existing?.specPath, "props/crate_existing.json");
    assert.equal(existing?.built, false);
    const built = items.find((i) => i.name === "Crate_New");
    assert.equal(built?.built, true);
    assert.equal((await call("GET", built!.previews[0]!.url)).statusCode, 200);
    assert.ok(!res.body.includes(testDir));

    const spec = await call("GET", "/api/design/library/spec?path=props/crate_new.json");
    assert.equal(spec.json().spec.name, "Crate_New");
    for (const url of ["/api/design/library/spec?path=../../package.json", "/api/design/library/previews/..%2F..%2F/x.png", "/api/design/library/previews/Props/..%2Fmanifest.png"]) {
      assert.equal((await call("GET", url)).statusCode, 400, url);
    }
  });
});
