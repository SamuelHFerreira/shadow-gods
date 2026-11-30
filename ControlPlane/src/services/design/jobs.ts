import crypto from "node:crypto";
import fs from "node:fs/promises";
import path from "node:path";
import type { FastifyBaseLogger } from "fastify";
import { config } from "../../config";
import { EngineError, Limiter } from "./engineRunner";
import { PathEscapeError, realpathInside, resolveInside } from "./safePath";

/**
 * In-memory registry of design jobs (analyse, propose, builds, spec saves). Each job gets a
 * scratch folder `<DESIGN_SCRATCH_DIR>/<job id>`; both are removed DESIGN_JOB_TTL_MINUTES after
 * the job finishes, and leftover folders are removed on boot (the registry does not survive a
 * restart). The client polls GET /api/design/jobs/:id.
 */
export type JobType = "analyse" | "propose" | "build-preview" | "save-spec" | "build-output";
export type JobStatus = "queued" | "running" | "succeeded" | "failed";

export const JOB_ID_PATTERN = /^job_[0-9a-f]{24}$/;
// Names under which a job exposes its images (map keys, never used to build a path).
export const JOB_FILE_PATTERN = /^[A-Za-z0-9_][A-Za-z0-9_.-]{0,127}\.png$/;

/** A failure whose message, code and details are safe to show the client. */
export class JobFailure extends Error {
  constructor(
    message: string,
    public readonly code?: string,
    public readonly details?: unknown,
  ) {
    super(message);
    this.name = "JobFailure";
  }
}

interface JobRecord {
  id: string;
  type: JobType;
  label: string;
  status: JobStatus;
  createdAt: number;
  startedAt: number | null;
  finishedAt: number | null;
  dir: string;
  files: Map<string, string>;
  result: unknown;
  error: { message: string; code?: string; details?: unknown } | null;
}

export interface JobDto {
  id: string;
  type: JobType;
  label: string;
  status: JobStatus;
  createdAt: string;
  startedAt: string | null;
  finishedAt: string | null;
  result: unknown;
  error: { message: string; code?: string; details?: unknown } | null;
}

export interface JobContext {
  id: string;
  /** The job's scratch folder (created before the body runs). */
  dir: string;
  log: FastifyBaseLogger;
  /** Exposes an existing PNG inside `root` as `name`; returns its URL. */
  addFile(name: string, absolutePath: string, root: string): Promise<string>;
}

const MAX_JOBS_KEPT = 500;
const SWEEP_INTERVAL_MS = 5 * 60_000;

const jobs = new Map<string, JobRecord>();
const limiter = new Limiter(config.design.maxConcurrentJobs, config.design.maxQueuedJobs);

export function jobFileUrl(jobId: string, name: string): string {
  return `/api/design/jobs/${jobId}/files/${encodeURIComponent(name)}`;
}

function toDto(job: JobRecord): JobDto {
  const iso = (ms: number | null): string | null => (ms === null ? null : new Date(ms).toISOString());
  return {
    id: job.id,
    type: job.type,
    label: job.label,
    status: job.status,
    createdAt: new Date(job.createdAt).toISOString(),
    startedAt: iso(job.startedAt),
    finishedAt: iso(job.finishedAt),
    result: job.result,
    error: job.error,
  };
}

/**
 * Registers and queues a job. Throws EngineError("busy") synchronously when the queue is full,
 * before anything is registered.
 */
export function startJob(type: JobType, label: string, log: FastifyBaseLogger, body: (ctx: JobContext) => Promise<unknown>): JobDto {
  const id = `job_${crypto.randomBytes(12).toString("hex")}`;
  const dir = resolveInside(config.design.scratchDir, id);
  const job: JobRecord = {
    id,
    type,
    label,
    status: "queued",
    createdAt: Date.now(),
    startedAt: null,
    finishedAt: null,
    dir,
    files: new Map(),
    result: null,
    error: null,
  };
  const jobLog = log.child({ jobId: id, jobType: type });
  const context: JobContext = {
    id,
    dir,
    log: jobLog,
    async addFile(name, absolutePath, root) {
      if (!JOB_FILE_PATTERN.test(name)) throw new JobFailure("the engine wrote an unexpected file name");
      const real = await realpathInside(root, absolutePath);
      if (!real) throw new JobFailure("the engine did not write an expected image");
      job.files.set(name, real);
      return jobFileUrl(id, name);
    },
  };

  const running = limiter.run(async () => {
    job.status = "running";
    job.startedAt = Date.now();
    await fs.mkdir(dir, { recursive: true, mode: 0o700 });
    return body(context);
  });
  jobs.set(id, job);
  trimRegistry();

  running.then(
    (result) => {
      job.status = "succeeded";
      job.result = result ?? null;
      job.finishedAt = Date.now();
      jobLog.info({ ms: job.finishedAt - job.createdAt }, "design job succeeded");
    },
    (err: unknown) => {
      job.status = "failed";
      job.finishedAt = Date.now();
      if (err instanceof JobFailure) {
        job.error = { message: err.message, code: err.code, details: err.details };
        jobLog.info({ code: err.code, message: err.message }, "design job refused");
      } else if (err instanceof EngineError) {
        job.error = { message: err.safeMessage, code: err.kind };
        jobLog.warn({ kind: err.kind }, "design job failed in the engine");
      } else if (err instanceof PathEscapeError) {
        job.error = { message: "invalid path" };
        jobLog.warn({ err }, "design job refused a path");
      } else {
        job.error = { message: "internal error" };
        jobLog.error({ err }, "design job failed");
      }
    },
  );
  return toDto(job);
}

export function getJob(id: string): JobDto | null {
  const job = jobs.get(id);
  return job ? toDto(job) : null;
}

/** The absolute path of an image a job exposed under `name`, or null. */
export function getJobFile(id: string, name: string): string | null {
  return jobs.get(id)?.files.get(name) ?? null;
}

async function removeJobDir(dir: string): Promise<void> {
  // Only ever a job-id folder directly inside the scratch folder.
  const name = path.basename(dir);
  if (!JOB_ID_PATTERN.test(name)) return;
  await fs.rm(resolveInside(config.design.scratchDir, name), { recursive: true, force: true });
}

function trimRegistry(): void {
  if (jobs.size <= MAX_JOBS_KEPT) return;
  const finished = [...jobs.values()].filter((j) => j.finishedAt !== null).sort((a, b) => a.finishedAt! - b.finishedAt!);
  for (const job of finished.slice(0, jobs.size - MAX_JOBS_KEPT)) {
    jobs.delete(job.id);
    void removeJobDir(job.dir).catch(() => undefined);
  }
}

export async function sweepJobs(log: FastifyBaseLogger, now = Date.now()): Promise<void> {
  for (const job of [...jobs.values()]) {
    if (job.finishedAt !== null && now - job.finishedAt > config.design.jobTtlMs) {
      jobs.delete(job.id);
      try {
        await removeJobDir(job.dir);
      } catch (err) {
        log.warn({ err, jobId: job.id }, "could not remove a design job folder");
      }
    }
  }
}

/** Removes job folders left over from a previous run (their jobs are gone with the registry). */
export async function cleanScratchOnBoot(log: FastifyBaseLogger): Promise<void> {
  let names: string[];
  try {
    names = await fs.readdir(config.design.scratchDir);
  } catch {
    return;
  }
  for (const name of names) {
    if (JOB_ID_PATTERN.test(name) && !jobs.has(name)) {
      try {
        await fs.rm(resolveInside(config.design.scratchDir, name), { recursive: true, force: true });
      } catch (err) {
        log.warn({ err, name }, "could not remove a stale design job folder");
      }
    }
  }
}

export function startJobSweeper(log: FastifyBaseLogger): () => void {
  const timer = setInterval(() => void sweepJobs(log), SWEEP_INTERVAL_MS);
  timer.unref();
  return () => clearInterval(timer);
}

export function jobLimiterStats(): { running: number; queued: number } {
  return limiter.stats;
}
