import fs from "node:fs/promises";
import path from "node:path";
import { config } from "../../config";
import { exists, realpathInside, resolveInside } from "./safePath";

/**
 * What the engine already has: the specs under `<engine>/specs` and the assets in the shared
 * design output's manifest.json (with their preview images under `_previews/<Kit>/`). Read-only.
 */

// specs/<folder>/<file>.json or specs/<file>.json, lower case (the repository's convention).
export const SPEC_PATH_PATTERN = /^(?:[a-z0-9_]{1,40}\/)?[a-z0-9][a-z0-9_]{0,99}\.json$/;
export const KIT_PATTERN = /^[A-Za-z0-9_]{1,64}$/;
export const PREVIEW_FILE_PATTERN = /^[A-Za-z0-9_][A-Za-z0-9_-]{0,127}\.png$/;

const MAX_SPEC_FILE_BYTES = 512 * 1024;
const MAX_SPEC_FILES = 500;
const MAX_MANIFEST_BYTES = 32 * 1024 * 1024;

export function specsDir(): string {
  return path.join(config.design.engineDir, "specs");
}

export interface SpecFileSummary {
  path: string;
  name: string | null;
  kind: string | null;
  kit: string | null;
  notes: string;
  readable: boolean;
}

export interface ManifestAsset {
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
}

export interface PreviewRef {
  name: string;
  url: string;
}

export interface LibraryItem {
  name: string;
  kind: string | null;
  specPath: string | null;
  kits: string[];
  built: boolean;
  triangles: number;
  assets: ManifestAsset[];
  previews: PreviewRef[];
  notes: string;
}

export function libraryPreviewUrl(kit: string, file: string): string {
  return `/api/design/library/previews/${encodeURIComponent(kit)}/${encodeURIComponent(file)}`;
}

/** The absolute path of a spec file from its relative path, or null when it is not a valid one. */
export function specFilePath(relative: string): string | null {
  if (!SPEC_PATH_PATTERN.test(relative)) return null;
  return resolveInside(specsDir(), ...relative.split("/"));
}

export async function readSpecFile(relative: string): Promise<{ path: string; text: string; data: unknown } | null> {
  const target = specFilePath(relative);
  if (!target) return null;
  const real = await realpathInside(specsDir(), target);
  if (!real) return null;
  const stat = await fs.stat(real);
  if (!stat.isFile() || stat.size > MAX_SPEC_FILE_BYTES) return null;
  const text = await fs.readFile(real, "utf8");
  try {
    return { path: relative, text, data: JSON.parse(text) };
  } catch {
    return { path: relative, text, data: null };
  }
}

function str(value: unknown): string | null {
  return typeof value === "string" ? value : null;
}

/** Every spec file (root and one folder deep, as the engine's specs/ is laid out); no symlinks. */
export async function listSpecFiles(): Promise<SpecFileSummary[]> {
  const root = specsDir();
  const relatives: string[] = [];
  const visit = async (folder: string, prefix: string, depth: number): Promise<void> => {
    let entries: import("node:fs").Dirent[];
    try {
      entries = await fs.readdir(folder, { withFileTypes: true });
    } catch {
      return;
    }
    for (const entry of entries.sort((a, b) => a.name.localeCompare(b.name))) {
      if (relatives.length >= MAX_SPEC_FILES) return;
      if (entry.isDirectory() && depth === 0) {
        await visit(path.join(folder, entry.name), `${entry.name}/`, 1);
      } else if (entry.isFile() && SPEC_PATH_PATTERN.test(prefix + entry.name)) {
        relatives.push(prefix + entry.name);
      }
    }
  };
  await visit(root, "", 0);
  const summaries: SpecFileSummary[] = [];
  for (const relative of relatives) {
    const file = await readSpecFile(relative).catch(() => null);
    const data = (file?.data ?? null) as Record<string, unknown> | null;
    summaries.push({
      path: relative,
      name: data ? str(data.name) : null,
      kind: data ? str(data.kind) : null,
      kit: data ? str(data.kit) : null,
      notes: data ? (str(data.notes) ?? "").slice(0, 300) : "",
      readable: data !== null && typeof data === "object",
    });
  }
  return summaries;
}

export async function designOutputAvailable(): Promise<boolean> {
  return exists(path.dirname(config.design.outputDir));
}

export async function readManifest(): Promise<ManifestAsset[]> {
  const manifestPath = path.join(config.design.outputDir, "manifest.json");
  let text: string;
  try {
    const stat = await fs.stat(manifestPath);
    if (stat.size > MAX_MANIFEST_BYTES) return [];
    text = await fs.readFile(manifestPath, "utf8");
  } catch {
    return [];
  }
  let assets: unknown;
  try {
    assets = (JSON.parse(text) as { assets?: unknown }).assets;
  } catch {
    return [];
  }
  if (!Array.isArray(assets)) return [];
  const out: ManifestAsset[] = [];
  for (const raw of assets as Array<Record<string, unknown>>) {
    const name = str(raw?.name);
    const kit = str(raw?.kit);
    if (!name || !kit) continue;
    out.push({
      name,
      kit,
      kind: str(raw.kind),
      spec: str(raw.spec),
      triangles: typeof raw.triangles === "number" ? raw.triangles : null,
      vertices: typeof raw.vertices === "number" ? raw.vertices : null,
      nanite: typeof raw.nanite === "boolean" ? raw.nanite : null,
      collision: str(raw.collision),
      ue_path: str(raw.ue_path),
      bounds_cm: raw.bounds_cm ?? null,
      slots: Array.isArray(raw.slots) ? raw.slots.filter((s): s is string => typeof s === "string") : [],
    });
  }
  return out;
}

async function listPreviews(): Promise<Array<{ kit: string; file: string; stem: string }>> {
  const root = path.join(config.design.outputDir, "_previews");
  const out: Array<{ kit: string; file: string; stem: string }> = [];
  let kits: import("node:fs").Dirent[];
  try {
    kits = await fs.readdir(root, { withFileTypes: true });
  } catch {
    return out;
  }
  for (const kit of kits) {
    if (!kit.isDirectory() || !KIT_PATTERN.test(kit.name)) continue;
    let files: string[];
    try {
      files = await fs.readdir(path.join(root, kit.name));
    } catch {
      continue;
    }
    for (const file of files.sort()) {
      if (PREVIEW_FILE_PATTERN.test(file)) out.push({ kit: kit.name, file, stem: file.slice(0, -4) });
    }
  }
  return out;
}

/** The absolute path of a library preview, checked to stay inside the design output. */
export async function libraryPreviewPath(kit: string, file: string): Promise<string | null> {
  if (!KIT_PATTERN.test(kit) || !PREVIEW_FILE_PATTERN.test(file)) return null;
  const target = resolveInside(config.design.outputDir, "_previews", kit, file);
  return realpathInside(config.design.outputDir, target);
}

function previewRank(stem: string, owner: string): number {
  if (stem === `${owner}_hero`) return 0;
  if (stem === owner) return 1;
  if (stem === `${owner}_sheet`) return 2;
  return 3;
}

/**
 * Library items, one per spec name: the spec file (when there is one) and the assets its last
 * build put in the manifest, with their previews. A preview belongs to the asset or spec whose
 * name is its longest prefix (`Airship_Tern_Frame_sheet` goes to Airship_Tern_Frame, not
 * Airship_Tern).
 */
export async function buildLibrary(): Promise<LibraryItem[]> {
  const [specFiles, assets, previews] = await Promise.all([listSpecFiles(), readManifest(), listPreviews()]);
  const items = new Map<string, LibraryItem>();
  const item = (name: string): LibraryItem => {
    let found = items.get(name);
    if (!found) {
      found = { name, kind: null, specPath: null, kits: [], built: false, triangles: 0, assets: [], previews: [], notes: "" };
      items.set(name, found);
    }
    return found;
  };
  for (const spec of specFiles) {
    if (!spec.name) continue;
    const entry = item(spec.name);
    entry.specPath ??= spec.path;
    entry.kind ??= spec.kind;
    entry.notes ||= spec.notes;
  }
  const owners = new Map<string, LibraryItem>(); // "<kit>/<asset name>" and spec names -> item
  for (const asset of assets) {
    const entry = item(asset.spec ?? asset.name);
    entry.kind ??= asset.kind;
    entry.built = true;
    entry.triangles += asset.triangles ?? 0;
    entry.assets.push(asset);
    if (!entry.kits.includes(asset.kit)) entry.kits.push(asset.kit);
    owners.set(`${asset.kit}/${asset.name}`, entry);
  }
  const ranked = new Map<LibraryItem, Array<PreviewRef & { rank: number }>>();
  for (const preview of previews) {
    let bestOwner = "";
    let bestEntry: LibraryItem | null = null;
    const consider = (owner: string, entry: LibraryItem): void => {
      if (preview.stem !== owner && !preview.stem.startsWith(`${owner}_`)) return;
      if (owner.length > bestOwner.length) {
        bestOwner = owner;
        bestEntry = entry;
      }
    };
    for (const [key, entry] of owners) {
      const [kit, name] = key.split("/") as [string, string];
      if (kit === preview.kit) consider(name, entry);
    }
    for (const [name, entry] of items) {
      if (entry.built) consider(name, entry);
    }
    if (bestEntry) {
      const list = ranked.get(bestEntry) ?? [];
      list.push({ name: preview.file, url: libraryPreviewUrl(preview.kit, preview.file), rank: previewRank(preview.stem, bestOwner) });
      ranked.set(bestEntry, list);
    }
  }
  for (const [entry, list] of ranked) {
    list.sort((a, b) => a.rank - b.rank || a.name.localeCompare(b.name));
    entry.previews = list.map(({ name, url }) => ({ name, url }));
  }
  return [...items.values()].sort((a, b) => (a.kind ?? "~").localeCompare(b.kind ?? "~") || a.name.localeCompare(b.name));
}
