import { PNG_1X1, cleanup, testDir } from "./setup";
import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { after, describe, test } from "node:test";
import Fastify from "fastify";
import { designSpecSchema, jobFileParamSchema, libraryPreviewParamSchema, specPathSchema, uploadIdParamSchema } from "../src/schemas/design";
import { specTarget } from "../src/services/design/designService";
import { EngineError, Limiter, engineNotes, runEngine, safeEngineMessage, scrubPaths } from "../src/services/design/engineRunner";
import { sniffImage } from "../src/services/design/imageSniff";
import { PathEscapeError, realpathInside, resolveInside } from "../src/services/design/safePath";
import { decodeBase64Strict, displayName } from "../src/services/design/uploads";

after(cleanup);
const log = Fastify({ logger: false }).log;

// ------------------------------------------------------------------------- image headers

const PNG_SIGNATURE = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);

function png(width: number, height: number): Buffer {
  const b = Buffer.alloc(33);
  PNG_SIGNATURE.copy(b, 0);
  b.writeUInt32BE(13, 8);
  b.write("IHDR", 12, "latin1");
  b.writeUInt32BE(width, 16);
  b.writeUInt32BE(height, 20);
  return b;
}

function jpeg(width: number, height: number, sof = 0xc0): Buffer {
  const app0 = [0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00];
  const frame = [0xff, sof, 0x00, 0x11, 0x08, height >> 8, height & 0xff, width >> 8, width & 0xff, 0x03, 1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1];
  return Buffer.from([0xff, 0xd8, ...app0, 0xff, 0xff, ...frame]);
}

function gif(width: number, height: number): Buffer {
  const b = Buffer.alloc(13);
  b.write("GIF89a", 0, "latin1");
  b.writeUInt16LE(width, 6);
  b.writeUInt16LE(height, 8);
  return b;
}

function webp(chunk: "VP8 " | "VP8L" | "VP8X", width: number, height: number): Buffer {
  const b = Buffer.alloc(32);
  b.write("RIFF", 0, "latin1");
  b.writeUInt32LE(24, 4);
  b.write("WEBP", 8, "latin1");
  b.write(chunk, 12, "latin1");
  b.writeUInt32LE(12, 16);
  if (chunk === "VP8 ") {
    b[23] = 0x9d;
    b[24] = 0x01;
    b[25] = 0x2a;
    b.writeUInt16LE(width, 26);
    b.writeUInt16LE(height, 28);
  } else if (chunk === "VP8L") {
    b[20] = 0x2f;
    b.writeUInt32LE((((height - 1) << 14) | (width - 1)) >>> 0, 21);
  } else {
    b.writeUIntLE(width - 1, 24, 3);
    b.writeUIntLE(height - 1, 27, 3);
  }
  return b;
}

describe("sniffImage", () => {
  test("identifies the allowlisted formats by magic bytes and reads their size", () => {
    assert.deepEqual(sniffImage(PNG_1X1), { format: "png", mime: "image/png", ext: "png", width: 1, height: 1 });
    assert.equal(sniffImage(png(1100, 519))?.width, 1100);
    assert.deepEqual(
      [jpeg(1100, 519), jpeg(640, 480, 0xc2)].map((b) => sniffImage(b)),
      [
        { format: "jpeg", mime: "image/jpeg", ext: "jpg", width: 1100, height: 519 },
        { format: "jpeg", mime: "image/jpeg", ext: "jpg", width: 640, height: 480 },
      ],
    );
    assert.deepEqual(sniffImage(gif(320, 200)), { format: "gif", mime: "image/gif", ext: "gif", width: 320, height: 200 });
    for (const chunk of ["VP8 ", "VP8L", "VP8X"] as const) {
      const info = sniffImage(webp(chunk, 300, 150));
      assert.equal(info?.format, "webp", chunk);
      assert.equal(info?.width, 300, chunk);
      assert.equal(info?.height, 150, chunk);
    }
  });

  test("rejects everything else, whatever it is named", () => {
    const rejected = [
      Buffer.from('<svg xmlns="http://www.w3.org/2000/svg"><script>alert(1)</script></svg>'),
      Buffer.from("<!DOCTYPE html><html><body>hi</body></html>"),
      Buffer.from("BM6\u0000\u0000\u0000"),
      Buffer.from([0x49, 0x49, 0x2a, 0x00, 0x08, 0x00, 0x00, 0x00]), // TIFF
      Buffer.alloc(0),
      PNG_SIGNATURE, // truncated
      png(0, 10),
      Buffer.from([0xff, 0xd8, 0xff, 0xda, 0x00, 0x08, 0, 0, 0, 0, 0, 0]), // scan before any frame header
      Buffer.from("RIFF\u0000\u0000\u0000\u0000WAVEfmt "),
    ];
    for (const buf of rejected) assert.equal(sniffImage(buf), null, buf.subarray(0, 12).toString("latin1"));
  });
});

// ------------------------------------------------------------------------------- uploads

describe("upload input", () => {
  test("base64 is decoded strictly", () => {
    assert.equal(decodeBase64Strict("aGVsbG8=").toString(), "hello");
    for (const bad of ["aGVs bG8=", "aGVsbG8", "aGV$bG8=", "aGVsbG8=\n", "a=GVsbG8"]) {
      assert.throws(() => decodeBase64Strict(bad), /not valid base64/, bad);
    }
  });

  test("the client's file name is reduced to display text", () => {
    assert.equal(displayName("../../etc/passwd"), "passwd");
    assert.equal(displayName("C:\\Users\\x\\evil<img src=x>.png"), "evil<img src=x>.png");
    assert.equal(displayName("a\u0000b\u001fc\u007f.png"), "abc.png");
    assert.equal(displayName("x".repeat(300)).length, 120);
    assert.equal(displayName(undefined), "");
  });
});

// ----------------------------------------------------------------------------- path safety

describe("path safety", () => {
  test("resolveInside keeps paths strictly inside the base", () => {
    const base = path.join(testDir, "base");
    assert.equal(resolveInside(base, "a", "b.json"), path.join(base, "a", "b.json"));
    for (const segments of [["../x"], ["/etc/passwd"], ["a/../../x"], [""], ["."], ["a\u0000b"]]) {
      assert.throws(() => resolveInside(base, ...segments), PathEscapeError, JSON.stringify(segments));
    }
  });

  test("realpathInside refuses a symlink leading out of the base", async () => {
    const base = fs.mkdtempSync(path.join(testDir, "links-"));
    const outside = fs.mkdtempSync(path.join(os.tmpdir(), "cp-outside-"));
    try {
      fs.writeFileSync(path.join(outside, "secret.png"), "x");
      fs.writeFileSync(path.join(base, "inside.png"), "x");
      fs.symlinkSync(path.join(outside, "secret.png"), path.join(base, "link.png"));
      assert.equal(await realpathInside(base, path.join(base, "inside.png")), fs.realpathSync(path.join(base, "inside.png")));
      await assert.rejects(realpathInside(base, path.join(base, "link.png")), PathEscapeError);
      assert.equal(await realpathInside(base, path.join(base, "missing.png")), null);
    } finally {
      fs.rmSync(outside, { recursive: true, force: true });
    }
  });

  test("route parameters only accept their own shapes", () => {
    for (const p of ["props/crate.json", "crate_cargo.json", "airships/airship_tern_frame.json"]) assert.ok(specPathSchema.safeParse(p).success, p);
    for (const p of ["../x.json", "props/../x.json", "/etc/x.json", "Props/x.json", "props/x.JSON", "a/b/c.json", "props/.x.json", "props\\x.json", "_x.json"]) {
      assert.ok(!specPathSchema.safeParse(p).success, p);
    }
    for (const name of ["../x.png", "a/b.png", "x.svg", ".png", "x.png/", "%2e%2e.png"]) {
      assert.ok(!jobFileParamSchema.safeParse({ id: `job_${"a".repeat(24)}`, name }).success, name);
    }
    assert.ok(!jobFileParamSchema.safeParse({ id: "job_../../x", name: "mask.png" }).success);
    assert.ok(!libraryPreviewParamSchema.safeParse({ kit: "..", file: "x.png" }).success);
    assert.ok(!libraryPreviewParamSchema.safeParse({ kit: "Props", file: "..png" }).success);
    assert.ok(!libraryPreviewParamSchema.safeParse({ kit: "Props", file: "a.b.png" }).success);
    assert.ok(libraryPreviewParamSchema.safeParse({ kit: "Airships", file: "Airship_Tern_hero.png" }).success);
    assert.ok(!uploadIdParamSchema.safeParse({ id: "ref_../../x" }).success);
  });
});

// ---------------------------------------------------------------------------------- specs

describe("spec validation", () => {
  const draft = { kind: "airship", name: "Airship_Test", kit: "Galeport_Airships", seed: 7, params: { ship_class: "tern", _measured: {} }, palette_roles: { primary: "Wood_HullOak" }, inspired_by: ["x"], notes: "n" };

  test("accepts a draft as the engine writes it", () => {
    assert.ok(designSpecSchema.safeParse(draft).success);
  });

  test("refuses unknown fields, bad names, oversized and deeply nested specs", () => {
    const bad: unknown[] = [
      { ...draft, colour: "red" },
      { ...draft, name: "../evil" },
      { ...draft, name: "Has Space" },
      { ...draft, kit: "a/b" },
      { ...draft, kind: "Airship" },
      { ...draft, seed: -1 },
      { ...draft, params: { blob: "x".repeat(140 * 1024) } },
      { ...draft, params: JSON.parse("[".repeat(20) + "1" + "]".repeat(20)) },
      { ...draft, params: { deep: JSON.parse("[".repeat(20) + "1" + "]".repeat(20)) } },
    ];
    for (const spec of bad) assert.ok(!designSpecSchema.safeParse(spec).success, JSON.stringify(spec).slice(0, 80));
  });

  test("a spec is saved under specs/<kit>/<snake name>.json", () => {
    assert.equal(specTarget({ name: "Harbour_CargoCrane", kit: "Harbour" }), "harbour/harbour_cargo_crane.json");
    assert.equal(specTarget({ name: "Airship_SteamMarauder", kit: "Galeport_Airships" }), "galeport_airships/airship_steam_marauder.json");
    assert.equal(specTarget({ name: "Rock_Boulder_Vale_A", kit: "Nature" }), "nature/rock_boulder_vale_a.json");
    assert.throws(() => specTarget({ name: "___", kit: "Props" }));
  });
});

// ------------------------------------------------------------------------------ the runner

describe("engine runner", () => {
  test("client messages carry no traceback and no server path", () => {
    const traceback = [
      "Traceback (most recent call last):",
      '  File "/home/someone/engine/sgde/cli.py", line 42, in main',
      "ValueError: /home/someone/engine/specs/a.json: unknown fields ['colour']",
    ].join("\n");
    assert.equal(safeEngineMessage(traceback), "design engine: a.json: unknown fields ['colour']");
    assert.equal(safeEngineMessage("KeyError: \"unknown region 'x'; known: a, b\""), "design engine: unknown region 'x'; known: a, b");
    assert.equal(safeEngineMessage("error: /srv/jobs/job_1/spec.json: unknown kind 'nope'"), "design engine: spec.json: unknown kind 'nope'");
    assert.equal(safeEngineMessage("Traceback...\nZeroDivisionError: division by zero"), "the design engine failed (details are in the server log)");
    assert.equal(safeEngineMessage(""), "the design engine failed (details are in the server log)");
    assert.equal(scrubPaths("C:\\Users\\x\\art\\a.png and /mnt/j/Art/b.glb, ratio 1/2"), "a.png and b.glb, ratio 1/2");
    assert.deepEqual(engineNotes("x\n  note: Rock: 3 open edges in /tmp/a/b\n"), ["Rock: 3 open edges in b"]);
  });

  test("the limiter admits, queues, then refuses at once", async () => {
    const limiter = new Limiter(1, 1);
    const order: string[] = [];
    let release!: () => void;
    const first = limiter.run(() => new Promise<void>((resolve) => (release = () => (order.push("first"), resolve()))));
    const second = limiter.run(async () => void order.push("second"));
    assert.throws(() => limiter.run(async () => undefined), (err: unknown) => err instanceof EngineError && err.kind === "busy");
    assert.deepEqual(limiter.stats, { running: 1, queued: 1 });
    release();
    await Promise.all([first, second]);
    assert.deepEqual(order, ["first", "second"]);
  });

  test("a run past its timeout is killed", async () => {
    const started = Date.now();
    await assert.rejects(runEngine(["sleep"], { timeoutMs: 300, log }), (err: unknown) => err instanceof EngineError && err.kind === "timeout");
    assert.ok(Date.now() - started < 10_000);
  });

  test("a failing run gives a scrubbed message", async () => {
    await assert.rejects(runEngine(["fail"], { timeoutMs: 10_000, log }), (err: unknown) => err instanceof EngineError && err.safeMessage === "design engine: a.json: unknown fields ['colour']");
    await assert.rejects(runEngine(["crash"], { timeoutMs: 10_000, log }), (err: unknown) => err instanceof EngineError && err.safeMessage.startsWith("the design engine failed"));
  });

  test("the child gets no Control Plane secret", async () => {
    await runEngine(["kinds", "--json"], { timeoutMs: 10_000, log });
    const env = fs.readFileSync(path.join(testDir, "last-env.txt"), "utf8");
    for (const secret of ["ADMIN_TOKEN", "SESSION_SECRET", "GAME_SERVER_SHARED_SECRET", "ANTHROPIC_API_KEY", "test-admin-token", "test-anthropic-key"]) {
      assert.ok(!env.includes(secret), secret);
    }
    assert.match(env, /SHADOWGODS_ART_ROOT=/);
  });
});
