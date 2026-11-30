import crypto from "node:crypto";
import fs from "node:fs/promises";
import path from "node:path";
import type { FastifyBaseLogger } from "fastify";
import { config } from "../../config";
import { writeAuditLog } from "../db/auditRepo";
import type { DesignSpec } from "../../schemas/design";
import { EngineError, engineNotes, parseEngineJson, runEngine, scrubPaths } from "./engineRunner";
import { JOB_FILE_PATTERN, JobFailure, startJob, type JobContext, type JobDto } from "./jobs";
import { designOutputAvailable, listSpecFiles, readManifest, specsDir } from "./library";
import { exists, realpathInside, resolveInside, writeFileAtomic } from "./safePath";
import { MAX_IMAGE_SIDE, uploadImagePath, type UploadMeta } from "./uploads";

/**
 * The Design Engine tab's operations. Long ones (analyse, propose, builds, saving a spec) run as
 * jobs; the request returns the job and the client polls it. Every engine run goes through
 * engineRunner (argument array, fixed working directory, timeout); jobs share one concurrency
 * limit (DESIGN_MAX_CONCURRENT_JOBS) and builds into the shared design output run one at a time.
 */

/** A refusal the route turns into an HTTP error with a client-safe message. */
export class DesignRequestError extends Error {
  constructor(
    public readonly statusCode: number,
    message: string,
    public readonly code?: string,
    public readonly details?: unknown,
  ) {
    super(message);
    this.name = "DesignRequestError";
  }
}

// Kinds too slow for an interactive build (the panorama takes 15-40 minutes).
const COMMAND_LINE_ONLY_KINDS = new Set(["mountain_panorama"]);
const QUICK_TIMEOUT_MS = 60_000;
const KINDS_CACHE_MS = 10 * 60_000;

export interface BuildKind {
  kind: string;
  description: string;
}

let kindsCache: { at: number; kinds: BuildKind[] } | null = null;
let kindsInFlight: Promise<BuildKind[]> | null = null;

/** The engine's generator kinds (`sgde kinds --json`), cached for ten minutes. */
export async function buildKinds(log: FastifyBaseLogger): Promise<BuildKind[]> {
  if (kindsCache && Date.now() - kindsCache.at < KINDS_CACHE_MS) return kindsCache.kinds;
  kindsInFlight ??= (async () => {
    try {
      if (!(await exists(path.join(config.design.engineDir, "sgde")))) {
        throw new EngineError("unavailable", "the design engine is not available to this server (SGDE_ENGINE_DIR)");
      }
      const run = await runEngine(["kinds", "--json"], { timeoutMs: QUICK_TIMEOUT_MS, log, maxStdoutBytes: 256 * 1024 });
      const parsed = parseEngineJson<unknown>(run.stdout, log);
      const kinds = Array.isArray(parsed)
        ? parsed
            .filter((k): k is BuildKind => typeof k?.kind === "string" && /^[a-z][a-z0-9_]{0,39}$/.test(k.kind))
            .map((k) => ({ kind: k.kind, description: typeof k.description === "string" ? k.description.slice(0, 300) : "" }))
        : [];
      kindsCache = { at: Date.now(), kinds };
      return kinds;
    } finally {
      kindsInFlight = null;
    }
  })();
  return kindsInFlight;
}

export interface RegionInfo {
  name: string;
  label: string;
}

/** Blueprint regions (blueprint/regions.json), for the propose step's region picker. */
export async function blueprintRegions(): Promise<RegionInfo[]> {
  try {
    const text = await fs.readFile(path.join(config.design.engineDir, "blueprint", "regions.json"), "utf8");
    const regions = (JSON.parse(text) as { regions?: Record<string, { display_name?: unknown }> }).regions ?? {};
    return Object.entries(regions)
      .filter(([name]) => /^[a-z][a-z0-9_]{0,39}$/.test(name))
      .map(([name, entry]) => ({ name, label: typeof entry?.display_name === "string" ? entry.display_name.slice(0, 120) : name }));
  } catch {
    return [];
  }
}

/** sha256 of the spec with sorted keys: the same spec gives the same hash however it was written. */
export function specHash(spec: unknown): string {
  const canonical = (value: unknown): unknown => {
    if (Array.isArray(value)) return value.map(canonical);
    if (value !== null && typeof value === "object") {
      return Object.fromEntries(
        Object.keys(value as Record<string, unknown>)
          .sort()
          .map((k) => [k, canonical((value as Record<string, unknown>)[k])]),
      );
    }
    return value;
  };
  return crypto.createHash("sha256").update(JSON.stringify(canonical(spec))).digest("hex");
}

/** specs/<folder>/<file>.json for a spec: the folder is the kit in lower case (as specs/airships
 * holds kit Airships), the file the name in snake case (Harbour_CargoCrane -> harbour_cargo_crane). */
export function specTarget(spec: Pick<DesignSpec, "name" | "kit">): string {
  const snake = spec.name
    .replace(/([a-z0-9])([A-Z])/g, "$1_$2")
    .toLowerCase()
    .replace(/_+/g, "_")
    .replace(/^_+|_+$/g, "");
  const folder = spec.kit.toLowerCase().replace(/_+/g, "_").replace(/^_+|_+$/g, "");
  if (!/^[a-z0-9][a-z0-9_]{0,99}$/.test(snake) || !/^[a-z0-9][a-z0-9_]{0,39}$/.test(folder)) {
    throw new DesignRequestError(400, "name and kit must start with a letter or digit");
  }
  return `${folder}/${snake}.json`;
}

/** Refuses specs the engine cannot build here: an unknown kind, or a command-line-only kind. */
export async function assertBuildable(spec: Pick<DesignSpec, "kind">, log: FastifyBaseLogger): Promise<void> {
  const kinds = await buildKinds(log);
  if (!kinds.some((k) => k.kind === spec.kind)) {
    throw new DesignRequestError(400, `unknown kind '${spec.kind}': a spec needs one of the generator kinds (${kinds.map((k) => k.kind).join(", ")})`, "unknown_kind");
  }
  if (COMMAND_LINE_ONLY_KINDS.has(spec.kind)) {
    throw new DesignRequestError(400, `${spec.kind} builds take 15-40 minutes; run them with 'python3 -m sgde build' on the command line`, "too_slow");
  }
}

// ------------------------------------------------------------------------------- analyse/propose

export function startAnalyse(upload: UploadMeta, log: FastifyBaseLogger): JobDto {
  const image = uploadImagePath(upload);
  return startJob("analyse", upload.id, log, async (ctx) => {
    const maskPath = path.join(ctx.dir, "mask.png");
    const run = await runEngine(["refs", "show", image, "--json", "--max-side", String(MAX_IMAGE_SIDE), "--mask", maskPath], {
      timeoutMs: config.design.analyseTimeoutMs,
      log: ctx.log,
      maxStdoutBytes: 2 * 1024 * 1024,
    });
    const parsed = parseEngineJson<{ tags?: unknown; analysis?: unknown }>(run.stdout, ctx.log);
    if (!parsed.analysis || typeof parsed.analysis !== "object") throw new EngineError("failed", "the design engine returned no analysis");
    const maskUrl = await ctx.addFile("mask.png", maskPath, ctx.dir).catch(() => null);
    // `path` (a server path) is deliberately not passed on.
    return { uploadId: upload.id, analysis: parsed.analysis, tags: Array.isArray(parsed.tags) ? parsed.tags : [], maskUrl };
  });
}

export function startPropose(upload: UploadMeta, input: { kind: string; region?: string; name?: string }, log: FastifyBaseLogger): JobDto {
  const image = uploadImagePath(upload);
  return startJob("propose", upload.id, log, async (ctx) => {
    const specOut = path.join(ctx.dir, "proposal.json");
    const args = ["refs", "propose", "--kind", input.kind, image, "--out", specOut, "--preview", "--json", "--max-side", String(MAX_IMAGE_SIDE)];
    if (input.region) args.push("--region", input.region);
    const run = await runEngine(args, { timeoutMs: config.design.analyseTimeoutMs, log: ctx.log, maxStdoutBytes: 2 * 1024 * 1024 });
    const parsed = parseEngineJson<{ spec?: Record<string, unknown>; preview_path?: unknown }>(run.stdout, ctx.log);
    const spec = parsed.spec;
    if (!spec || typeof spec !== "object") throw new EngineError("failed", "the design engine returned no draft spec");
    if (input.name) spec.name = input.name;
    // The engine names the reference after its file, which here is the server's upload id.
    const stored = `${upload.id}.${upload.ext}`;
    if (Array.isArray(spec.inspired_by)) {
      spec.inspired_by = spec.inspired_by.map((entry) => (entry === stored ? `reference upload: ${upload.originalName || upload.id}` : entry));
    }
    const previewUrl = typeof parsed.preview_path === "string" ? await ctx.addFile("proposal.png", parsed.preview_path, ctx.dir).catch(() => null) : null;
    const params = (spec.params ?? {}) as Record<string, unknown>;
    return {
      uploadId: upload.id,
      spec,
      previewUrl,
      measured: params._measured ?? null,
      palette: params._palette ?? null,
      notes: typeof spec.notes === "string" ? spec.notes : "",
    };
  });
}

// --------------------------------------------------------------------------------------- builds

interface BuildSummary {
  assets: Array<Record<string, unknown>>;
  previews: string[];
}

function parseBuildSummary(stdout: string, log: FastifyBaseLogger): BuildSummary {
  const parsed = parseEngineJson<{ assets?: unknown; previews?: unknown }>(stdout, log);
  const assets = Array.isArray(parsed.assets) ? parsed.assets.filter((a): a is Record<string, unknown> => typeof a === "object" && a !== null) : [];
  const previews = Array.isArray(parsed.previews) ? parsed.previews.filter((p): p is string => typeof p === "string") : [];
  return { assets, previews };
}

export interface BuiltAsset {
  name: string;
  kit: string;
  kind: string | null;
  spec: string | null;
  triangles: number | null;
  vertices: number | null;
  nanite: boolean | null;
  collision: string | null;
  ue_path: string | null;
  bounds_cm: unknown;
  slots: string[];
  sockets: number;
  warnings: string[];
}

function builtAsset(entry: Record<string, unknown>): BuiltAsset {
  const s = (v: unknown): string | null => (typeof v === "string" ? v : null);
  const n = (v: unknown): number | null => (typeof v === "number" ? v : null);
  const extras = (entry.extras ?? {}) as Record<string, unknown>;
  return {
    name: s(entry.name) ?? "",
    kit: s(entry.kit) ?? "",
    kind: s(entry.kind),
    spec: s(entry.spec),
    triangles: n(entry.triangles),
    vertices: n(entry.vertices),
    nanite: typeof entry.nanite === "boolean" ? entry.nanite : null,
    collision: s(entry.collision),
    ue_path: s(entry.ue_path),
    bounds_cm: entry.bounds_cm ?? null,
    slots: Array.isArray(entry.slots) ? entry.slots.filter((x): x is string => typeof x === "string") : [],
    sockets: Array.isArray(entry.sockets) ? entry.sockets.length : 0,
    warnings: Array.isArray(extras.warnings) ? extras.warnings.filter((w): w is string => typeof w === "string").map((w) => scrubPaths(w).slice(0, 300)) : [],
  };
}

async function exposePreviews(ctx: JobContext, previews: string[], root: string): Promise<Array<{ name: string; url: string }>> {
  const out: Array<{ name: string; url: string }> = [];
  for (const preview of previews) {
    const name = path.basename(preview);
    if (!JOB_FILE_PATTERN.test(name) || out.some((p) => p.name === name)) continue;
    try {
      out.push({ name, url: await ctx.addFile(name, preview, root) });
    } catch (err) {
      ctx.log.warn({ err, name }, "skipped a preview outside the expected folder");
    }
  }
  return out;
}

/** A preview job keeps only images and statistics: its meshes (tens of MB for a ship) go at once. */
async function removeMeshes(outDir: string): Promise<void> {
  let entries: string[];
  try {
    entries = await fs.readdir(outDir, { recursive: true });
  } catch {
    return;
  }
  for (const entry of entries) {
    if (entry.endsWith(".glb")) await fs.rm(resolveInside(outDir, entry), { force: true });
  }
}

// The asset names a spec's last preview build produced, by spec hash (for the replace check).
const producedBySpec = new Map<string, { at: number; assets: Array<{ kit: string; name: string }> }>();

function rememberProduced(hash: string, assets: BuiltAsset[]): void {
  producedBySpec.set(hash, { at: Date.now(), assets: assets.map((a) => ({ kit: a.kit, name: a.name })) });
  for (const [key, value] of producedBySpec) {
    if (Date.now() - value.at > config.design.jobTtlMs) producedBySpec.delete(key);
  }
}

export async function startBuildPreview(spec: DesignSpec, log: FastifyBaseLogger): Promise<JobDto> {
  await assertBuildable(spec, log);
  const hash = specHash(spec);
  return startJob("build-preview", spec.name, log, async (ctx) => {
    const specPath = path.join(ctx.dir, "spec.json");
    await fs.writeFile(specPath, JSON.stringify(spec, null, 2), { flag: "wx" });
    const outDir = path.join(ctx.dir, "out");
    const run = await runEngine(["build", specPath, "--out", outDir, "--preview", "--json"], { timeoutMs: config.design.buildTimeoutMs, log: ctx.log });
    const summary = parseBuildSummary(run.stdout, ctx.log);
    const assets = summary.assets.map(builtAsset);
    rememberProduced(hash, assets);
    const previews = await exposePreviews(ctx, summary.previews, outDir);
    await removeMeshes(outDir);
    return { specHash: hash, assets, previews, notes: engineNotes(run.stderr) };
  });
}

// ------------------------------------------------------------------------------- add to the game

async function checkFolderInsideSpecs(relative: string): Promise<string> {
  const target = resolveInside(specsDir(), ...relative.split("/"));
  const folder = path.dirname(target);
  if ((await exists(folder)) && !(await realpathInside(specsDir(), folder))) throw new DesignRequestError(400, "invalid spec folder");
  return target;
}

/**
 * (a) Saves a spec into the engine's specs/<kit>/ folder. Refused (409) when another spec file
 * already uses the name (names map to Unreal assets, which ignore case), or when the file exists
 * and `overwrite` is not set; the engine validates the spec (`sgde build --check`) before it is
 * written.
 */
export async function startSaveSpec(spec: DesignSpec, overwrite: boolean, log: FastifyBaseLogger): Promise<JobDto> {
  await assertBuildable(spec, log);
  const relative = specTarget(spec);
  const target = await checkFolderInsideSpecs(relative);
  const specs = await listSpecFiles();
  const sameName = specs.find((s) => s.name !== null && s.name.toLowerCase() === spec.name.toLowerCase() && s.path !== relative);
  if (sameName) {
    throw new DesignRequestError(409, `a spec named ${sameName.name} already exists in specs/${sameName.path}; choose another name`, "name_taken", { path: sameName.path });
  }
  const existing = specs.find((s) => s.path === relative) ?? ((await exists(target)) ? { name: null } : null);
  if (existing && !overwrite) {
    throw new DesignRequestError(409, `specs/${relative} already exists; confirm to overwrite it`, "exists", { path: relative });
  }
  if (existing && existing.name?.toLowerCase() !== spec.name.toLowerCase()) {
    throw new DesignRequestError(409, `specs/${relative} holds another spec; it is not overwritten`, "other_spec", { path: relative });
  }
  return startJob("save-spec", relative, log, async (ctx) => {
    const draft = path.join(ctx.dir, "spec.json");
    const text = `${JSON.stringify(spec, null, 2)}\n`;
    await fs.writeFile(draft, text, { flag: "wx" });
    await runEngine(["build", draft, "--check", "--json"], { timeoutMs: QUICK_TIMEOUT_MS, log: ctx.log, maxStdoutBytes: 64 * 1024 });
    await fs.mkdir(path.dirname(target), { recursive: true });
    if (existing) {
      await writeFileAtomic(target, text);
    } else {
      try {
        await fs.writeFile(target, text, { flag: "wx" });
      } catch (err) {
        if ((err as NodeJS.ErrnoException).code === "EEXIST") throw new JobFailure(`specs/${relative} appeared meanwhile; confirm to overwrite it`, "exists", { path: relative });
        throw err;
      }
    }
    writeAuditLog("admin", existing ? "design.spec_overwrite" : "design.spec_save", relative);
    ctx.log.info({ path: relative, overwritten: Boolean(existing) }, "design spec saved");
    return { path: relative, name: spec.name, overwritten: Boolean(existing) };
  });
}

let outputQueue: Promise<unknown> = Promise.resolve();

/** Builds into the shared design output one at a time (they share its manifest.json). */
function withOutputLock<T>(task: () => Promise<T>): Promise<T> {
  const run = outputQueue.then(task, task);
  outputQueue = run.catch(() => undefined);
  return run;
}

/**
 * (a, continued) Builds a saved spec into the shared design output, so the next art import picks
 * it up. If the build would replace assets that another spec produced (the airship generator, for
 * instance, names a ship after its class unless the spec name starts with Airship_), the job
 * fails with code "conflict" unless `confirmReplace` is set. The asset names come from the
 * spec's last preview build, or from a build into the job's scratch folder.
 */
export async function startBuildOutput(relative: string, spec: DesignSpec, confirmReplace: boolean, log: FastifyBaseLogger): Promise<JobDto> {
  await assertBuildable(spec, log);
  if (!(await designOutputAvailable())) {
    throw new DesignRequestError(503, "the shared design output (<art root>/Source/Design) is not available to this server (SGDE_ART_ROOT)", "no_output");
  }
  const target = resolveInside(specsDir(), ...relative.split("/"));
  const hash = specHash(spec);
  return startJob("build-output", relative, log, async (ctx) => {
    let produced = producedBySpec.get(hash)?.assets;
    if (!produced) {
      const outDir = path.join(ctx.dir, "out");
      const dry = await runEngine(["build", target, "--out", outDir, "--json"], { timeoutMs: config.design.buildTimeoutMs, log: ctx.log });
      produced = parseBuildSummary(dry.stdout, ctx.log).assets.map(builtAsset);
      await removeMeshes(outDir);
    }
    const manifest = await readManifest();
    const replaced = produced
      .map((p) => manifest.find((m) => m.kit === p.kit && m.name.toLowerCase() === p.name.toLowerCase() && m.spec !== spec.name))
      .filter((m): m is NonNullable<typeof m> => m !== undefined)
      .map((m) => ({ asset: `${m.kit}/${m.name}`, spec: m.spec }));
    if (replaced.length > 0 && !confirmReplace) {
      throw new JobFailure(
        `building ${spec.name} would replace ${replaced.length} asset(s) that other specs built; confirm to replace them`,
        "conflict",
        { replaced },
      );
    }
    return withOutputLock(async () => {
      const run = await runEngine(["build", target, "--out", config.design.outputDir, "--preview", "--json"], {
        timeoutMs: config.design.buildTimeoutMs,
        log: ctx.log,
      });
      const summary = parseBuildSummary(run.stdout, ctx.log);
      const assets = summary.assets.map(builtAsset);
      const previews = await exposePreviews(ctx, summary.previews, config.design.outputDir);
      writeAuditLog("admin", "design.build_output", relative);
      if (replaced.length > 0) writeAuditLog("admin", "design.build_output_replace", replaced.map((r) => r.asset).join(",").slice(0, 500));
      ctx.log.info({ path: relative, assets: assets.length, replaced: replaced.length }, "design spec built into the design output");
      return { path: relative, assets, previews, replaced, notes: engineNotes(run.stderr) };
    });
  });
}
