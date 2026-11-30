import fs from "node:fs/promises";
import path from "node:path";

/**
 * Path containment for everything the Design Engine tab touches on disk. Client input never
 * becomes a path directly: ids and names are allowlisted by the route schemas first, and every
 * path built from them is checked again here, lexically and (for existing files) after
 * resolving symlinks.
 */
export class PathEscapeError extends Error {
  constructor() {
    super("path escapes its base directory");
    this.name = "PathEscapeError";
  }
}

export function isInside(base: string, target: string): boolean {
  const root = path.resolve(base);
  const resolved = path.resolve(target);
  return resolved === root || resolved.startsWith(root + path.sep);
}

/** `base` joined with `segments`; throws when the result is not strictly inside `base`. */
export function resolveInside(base: string, ...segments: string[]): string {
  for (const segment of segments) {
    if (segment.includes("\0")) throw new PathEscapeError();
  }
  const root = path.resolve(base);
  const target = path.resolve(root, ...segments);
  if (target === root || !target.startsWith(root + path.sep)) throw new PathEscapeError();
  return target;
}

/**
 * The real path of an existing `target`, checked to stay inside the real path of `base` (so a
 * symlink inside the base cannot lead out of it). Returns null when the file does not exist.
 */
export async function realpathInside(base: string, target: string): Promise<string | null> {
  let realBase: string;
  let realTarget: string;
  try {
    realBase = await fs.realpath(base);
    realTarget = await fs.realpath(target);
  } catch (err) {
    if ((err as NodeJS.ErrnoException).code === "ENOENT") return null;
    throw err;
  }
  if (realTarget !== realBase && !realTarget.startsWith(realBase + path.sep)) throw new PathEscapeError();
  return realTarget;
}

export async function exists(target: string): Promise<boolean> {
  try {
    await fs.access(target);
    return true;
  } catch {
    return false;
  }
}

/** Writes `data` to `target` through a temporary file and a rename, so readers never see half a file. */
export async function writeFileAtomic(target: string, data: string | Buffer, mode = 0o644): Promise<void> {
  const temporary = `${target}.${process.pid}.${Date.now()}.tmp`;
  await fs.writeFile(temporary, data, { mode, flag: "wx" });
  try {
    await fs.rename(temporary, target);
  } catch (err) {
    await fs.rm(temporary, { force: true });
    throw err;
  }
}
