import { spawn, type ChildProcess } from "node:child_process";
import path from "node:path";
import type { FastifyBaseLogger } from "fastify";
import { config } from "../../config";

/**
 * Runs shadow-god-design-engine (`python -m sgde ...`) as a child process:
 *  - spawned with an argument array (never a shell string), from the engine's own folder;
 *  - with an allowlisted environment, so no Control Plane secret reaches the child;
 *  - with a timeout (the whole process group is killed), and a cap on stdout;
 *  - stderr is kept (tail only) for the server log, and the client gets a scrubbed one-line
 *    message without stack traces or server paths.
 * Concurrency is limited by `Limiter` one level up (a design job may run the engine twice).
 */
export type EngineErrorKind = "busy" | "unavailable" | "timeout" | "failed" | "output";

export class EngineError extends Error {
  constructor(
    public readonly kind: EngineErrorKind,
    public readonly safeMessage: string,
  ) {
    super(safeMessage);
    this.name = "EngineError";
  }
}

/**
 * At most `maxRunning` tasks at once and `maxQueued` waiting. `run` admits or refuses
 * synchronously (EngineError "busy", which routes turn into 429), so a caller can check
 * capacity and register a job in the same tick.
 */
export class Limiter {
  private running = 0;
  private readonly waiting: Array<() => void> = [];

  constructor(
    private readonly maxRunning: number,
    private readonly maxQueued: number,
  ) {}

  get stats(): { running: number; queued: number } {
    return { running: this.running, queued: this.waiting.length };
  }

  run<T>(task: () => Promise<T>): Promise<T> {
    if (this.running >= this.maxRunning && this.waiting.length >= this.maxQueued) {
      throw new EngineError("busy", "too many design jobs are running or queued; try again in a minute");
    }
    return new Promise<T>((resolve, reject) => {
      const start = (): void => {
        this.running++;
        let promise: Promise<T>;
        try {
          promise = task();
        } catch (err) {
          promise = Promise.reject(err);
        }
        promise.then(resolve, reject).finally(() => {
          this.running--;
          this.waiting.shift()?.();
        });
      };
      if (this.running < this.maxRunning) start();
      else this.waiting.push(start);
    });
  }
}

const STDERR_TAIL_CHARS = 32_000;
const LOG_TAIL_CHARS = 4_000;
const DEFAULT_MAX_STDOUT = 8 * 1024 * 1024;
const KILL_GRACE_MS = 5_000;

// Variables the child may inherit; everything else (ADMIN_TOKEN, SESSION_SECRET, API keys...) is dropped.
const PASSTHROUGH_ENV = ["PATH", "HOME", "TMPDIR", "TEMP", "TMP", "LANG", "LC_ALL", "SYSTEMROOT", "SystemRoot", "WINDIR", "USERPROFILE", "PATHEXT", "COMSPEC"];

function childEnv(): NodeJS.ProcessEnv {
  const env: NodeJS.ProcessEnv = {};
  for (const key of PASSTHROUGH_ENV) {
    if (process.env[key] !== undefined) env[key] = process.env[key];
  }
  env.SHADOWGODS_ART_ROOT = config.design.artRoot;
  env.PYTHONIOENCODING = "utf-8";
  env.PYTHONDONTWRITEBYTECODE = "1";
  env.PYTHONUNBUFFERED = "1";
  env.MPLBACKEND = "Agg";
  return env;
}

const live = new Set<ChildProcess>();

function kill(child: ChildProcess, signal: NodeJS.Signals): void {
  if (child.exitCode !== null || child.signalCode !== null) return;
  try {
    // Detached on POSIX: the negative pid signals the whole process group (any worker the
    // engine started too).
    if (process.platform !== "win32" && child.pid !== undefined) process.kill(-child.pid, signal);
    else child.kill(signal);
  } catch {
    child.kill(signal);
  }
}

function stop(child: ChildProcess): void {
  kill(child, "SIGTERM");
  setTimeout(() => kill(child, "SIGKILL"), KILL_GRACE_MS).unref();
}

/** Stops every running engine process (server shutdown). */
export function stopAllEngineProcesses(): void {
  for (const child of live) stop(child);
}

// Absolute paths in engine messages are reduced to their last component.
const POSIX_PATH = /(?<![\w.~-])\/(?:[^\s'"`:,;()[\]{}<>]+\/)*[^\s'"`:,;()[\]{}<>]+/g;
const WINDOWS_PATH = /\b[A-Za-z]:\\(?:[^\s'"`:,;()[\]{}<>\\]+\\)*[^\s'"`:,;()[\]{}<>\\]*/g;

export function scrubPaths(text: string): string {
  return text
    .replace(WINDOWS_PATH, (match) => path.win32.basename(match) || "<path>")
    .replace(POSIX_PATH, (match) => path.posix.basename(match) || "<path>");
}

// The exception types whose messages describe the input (a bad spec, image or region) rather
// than the engine's internals.
const INPUT_ERROR = /^(?:[A-Za-z_][\w]*\.)*(ValueError|KeyError|FileNotFoundError|RuntimeError|UnidentifiedImageError|DecompressionBombError|JSONDecodeError)\s*:\s*(.+)$/;
const MAX_MESSAGE_CHARS = 400;

/**
 * A one-line, client-safe message from the engine's stderr: its own `error: ...` lines, or the
 * message of a known input-error exception (never the traceback), with paths reduced to file
 * names. Anything else becomes a generic message; the full stderr only goes to the server log.
 */
export function safeEngineMessage(stderr: string): string {
  const lines = stderr
    .split(/\r?\n/)
    .map((line) => line.trim())
    .filter((line) => line.length > 0);
  let message: string | null = null;
  const own = lines.filter((line) => line.startsWith("error: ")).map((line) => line.slice("error: ".length));
  if (own.length > 0) {
    message = own.slice(0, 3).join("; ");
  } else {
    const match = INPUT_ERROR.exec(lines[lines.length - 1] ?? "");
    if (match) message = match[2]!.replace(/^(["'])(.*)\1$/, "$2");
  }
  if (!message) return "the design engine failed (details are in the server log)";
  const scrubbed = scrubPaths(message);
  return `design engine: ${scrubbed.length > MAX_MESSAGE_CHARS ? `${scrubbed.slice(0, MAX_MESSAGE_CHARS)}...` : scrubbed}`;
}

/** Build notes the engine prints ("  note: <asset>: ..."), scrubbed, at most `limit`. */
export function engineNotes(stderr: string, limit = 20): string[] {
  return stderr
    .split(/\r?\n/)
    .map((line) => /^\s*note:\s*(.+)$/.exec(line)?.[1])
    .filter((note): note is string => typeof note === "string")
    .slice(0, limit)
    .map((note) => scrubPaths(note).slice(0, 300));
}

export interface EngineRun {
  stdout: string;
  stderr: string;
}

export interface EngineRunOptions {
  timeoutMs: number;
  log: FastifyBaseLogger;
  maxStdoutBytes?: number;
}

export function runEngine(args: string[], options: EngineRunOptions): Promise<EngineRun> {
  const { timeoutMs, log } = options;
  const maxStdout = options.maxStdoutBytes ?? DEFAULT_MAX_STDOUT;
  return new Promise<EngineRun>((resolve, reject) => {
    const started = Date.now();
    let child: ChildProcess;
    try {
      child = spawn(config.design.python, ["-m", "sgde", ...args], {
        cwd: config.design.engineDir,
        env: childEnv(),
        shell: false,
        windowsHide: true,
        stdio: ["ignore", "pipe", "pipe"],
        detached: process.platform !== "win32",
      });
    } catch (err) {
      log.error({ err }, "design engine could not be started");
      reject(new EngineError("unavailable", "the design engine could not be started"));
      return;
    }
    live.add(child);

    const stdoutChunks: Buffer[] = [];
    let stdoutBytes = 0;
    let stderrTail = "";
    let failure: EngineError | null = null;

    const timer = setTimeout(() => {
      failure ??= new EngineError("timeout", `the design engine took longer than ${Math.round(timeoutMs / 1000)} s and was stopped`);
      stop(child);
    }, timeoutMs);

    child.stdout!.on("data", (chunk: Buffer) => {
      stdoutBytes += chunk.length;
      if (stdoutBytes > maxStdout) {
        if (!failure) {
          failure = new EngineError("output", "the design engine produced more output than allowed");
          stop(child);
        }
        return;
      }
      stdoutChunks.push(chunk);
    });
    child.stderr!.on("data", (chunk: Buffer) => {
      stderrTail = (stderrTail + chunk.toString("utf8")).slice(-STDERR_TAIL_CHARS);
    });
    child.on("error", (err) => {
      log.error({ err, python: config.design.python }, "design engine process error");
      failure ??= new EngineError("unavailable", "the design engine's Python could not be started");
    });
    child.on("close", (code, signal) => {
      clearTimeout(timer);
      live.delete(child);
      const elapsedMs = Date.now() - started;
      const command = args[0] === "refs" ? `refs ${args[1]}` : args[0];
      if (failure) {
        log.warn({ command, args, code, signal, elapsedMs, stderr: stderrTail.slice(-LOG_TAIL_CHARS) }, `design engine ${failure.kind}`);
        reject(failure);
        return;
      }
      if (code === 0) {
        log.debug({ command, elapsedMs }, "design engine run finished");
        resolve({ stdout: Buffer.concat(stdoutChunks).toString("utf8"), stderr: stderrTail });
        return;
      }
      log.warn({ command, args, code, signal, elapsedMs, stderr: stderrTail.slice(-LOG_TAIL_CHARS) }, "design engine failed");
      reject(new EngineError("failed", safeEngineMessage(stderrTail)));
    });
  });
}

/** Parses the engine's --json stdout; a malformed document is an engine failure, not a client error. */
export function parseEngineJson<T>(stdout: string, log: FastifyBaseLogger): T {
  try {
    return JSON.parse(stdout) as T;
  } catch (err) {
    log.error({ err, head: stdout.slice(0, 200) }, "design engine printed invalid JSON");
    throw new EngineError("failed", "the design engine returned an unreadable result");
  }
}
