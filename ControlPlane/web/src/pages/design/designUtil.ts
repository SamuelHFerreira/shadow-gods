import type { DesignMeta } from "../../api";

/** Only server-built API paths are used as image sources. */
export function safeApiUrl(url: string | null | undefined): string | null {
  return typeof url === "string" && url.startsWith("/api/design/") ? url : null;
}

/** A #rrggbb colour from engine output, or null (never used unchecked in a style). */
export function safeHex(hex: unknown): string | null {
  return typeof hex === "string" && /^#[0-9a-fA-F]{6}$/.test(hex) ? hex : null;
}

export function percent(value: number | null | undefined, digits = 0): string {
  return typeof value === "number" && Number.isFinite(value) ? `${(value * 100).toFixed(digits)}%` : "-";
}

export function num(value: unknown, digits = 2): string {
  return typeof value === "number" && Number.isFinite(value) ? value.toFixed(digits) : "-";
}

export function count(value: number | null | undefined): string {
  return typeof value === "number" ? value.toLocaleString("en-US") : "-";
}

export function duration(seconds: number): string {
  return seconds < 60 ? `${seconds}s` : `${Math.floor(seconds / 60)}m ${String(seconds % 60).padStart(2, "0")}s`;
}

/** sRGB grey for OKLab lightness L (a = b = 0). */
export function greyForLightness(l: number): string {
  const linear = Math.max(0, Math.min(1, l)) ** 3;
  const srgb = linear <= 0.0031308 ? 12.92 * linear : 1.055 * linear ** (1 / 2.4) - 0.055;
  const v = Math.round(Math.max(0, Math.min(1, srgb)) * 255);
  return `rgb(${v}, ${v}, ${v})`;
}

const KIND_PREFIX: Record<string, string> = { airship: "Airship", npc: "Npc", prop: "Prop", env_piece: "EnvPiece" };

/** A spec name proposal from the upload's file name, in SGDE's rule (letters, digits, _). */
export function suggestName(kind: string, originalName: string): string {
  const stem = originalName
    .replace(/\.[A-Za-z0-9]{1,5}$/, "")
    .normalize("NFKD")
    .replace(/[\u0300-\u036f]/g, "")
    .replace(/^\d+x\d+_\d+_/, "");
  const words = stem.split(/[^A-Za-z0-9]+/).filter((w) => w.length > 0);
  const pascal = words
    .map((w) => w[0]!.toUpperCase() + w.slice(1))
    .join("")
    .slice(0, 40);
  return `${KIND_PREFIX[kind] ?? "Asset"}_${pascal || "Draft"}`;
}

/** Where the server will save a spec: specs/<kit in lower case>/<name in snake case>.json. */
export function specTargetPath(name: string, kit: string): string {
  const snake = name
    .replace(/([a-z0-9])([A-Z])/g, "$1_$2")
    .toLowerCase()
    .replace(/_+/g, "_")
    .replace(/^_+|_+$/g, "");
  const folder = kit.toLowerCase().replace(/_+/g, "_").replace(/^_+|_+$/g, "");
  return `${folder}/${snake}.json`;
}

export interface SpecCheck {
  spec: Record<string, unknown> | null;
  errors: string[];
  warnings: string[];
}

const NAME = /^[A-Za-z0-9_]{1,64}$/;
const TOP_LEVEL = new Set(["kind", "name", "kit", "seed", "params", "palette_roles", "inspired_by", "notes"]);
export const COMMAND_LINE_ONLY = new Set(["mountain_panorama"]);

/** Client-side checks of the spec editor's text (the server and the engine check again). */
export function checkSpecText(text: string, meta: DesignMeta | null): SpecCheck {
  const errors: string[] = [];
  const warnings: string[] = [];
  if (new TextEncoder().encode(text).length > (meta?.limits.maxSpecBytes ?? 131072)) {
    return { spec: null, errors: [`The spec is larger than ${meta?.limits.maxSpecBytes ?? 131072} bytes.`], warnings };
  }
  let parsed: unknown;
  try {
    parsed = JSON.parse(text);
  } catch (err) {
    return { spec: null, errors: [`Not valid JSON: ${err instanceof Error ? err.message : "parse error"}`], warnings };
  }
  if (parsed === null || typeof parsed !== "object" || Array.isArray(parsed)) {
    return { spec: null, errors: ["The spec must be a JSON object."], warnings };
  }
  const spec = parsed as Record<string, unknown>;
  for (const key of Object.keys(spec)) {
    if (!TOP_LEVEL.has(key)) errors.push(`Unknown field "${key}" (the engine accepts ${[...TOP_LEVEL].join(", ")}).`);
  }
  const kinds = meta?.buildKinds.map((k) => k.kind) ?? [];
  if (typeof spec.kind !== "string") errors.push('"kind" is required.');
  else if (kinds.length > 0 && !kinds.includes(spec.kind)) {
    errors.push(`"kind" must be a generator kind: ${kinds.join(", ")}. Drafts of kind prop, npc or env_piece need one of these before they can be built.`);
  } else if (COMMAND_LINE_ONLY.has(spec.kind)) {
    warnings.push(`${spec.kind} builds take 15-40 minutes: build them on the command line.`);
  }
  for (const key of ["name", "kit"]) {
    if (typeof spec[key] !== "string" || !NAME.test(spec[key] as string)) errors.push(`"${key}" must use letters, digits and _ only (1-64 characters).`);
  }
  if (spec.seed !== undefined && (typeof spec.seed !== "number" || !Number.isInteger(spec.seed) || spec.seed < 0)) errors.push('"seed" must be a non-negative integer.');
  if (spec.params !== undefined && (spec.params === null || typeof spec.params !== "object" || Array.isArray(spec.params))) errors.push('"params" must be an object.');
  if (spec.kind === "airship" && typeof spec.name === "string" && !spec.name.startsWith("Airship_")) {
    warnings.push('Airship names should start with "Airship_": otherwise the generator names the ship after its class (for example Airship_Cormorant) and would replace that ship.');
  }
  return { spec: errors.length === 0 ? spec : null, errors, warnings };
}
