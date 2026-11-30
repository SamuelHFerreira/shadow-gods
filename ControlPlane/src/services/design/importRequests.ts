import crypto from "node:crypto";
import fs from "node:fs/promises";
import { config } from "../../config";
import { resolveInside } from "./safePath";

/**
 * "Request import into game": the Control Plane never runs Unreal. It writes a request file to
 * `<DESIGN_IMPORT_REQUESTS_DIR>/pending/`; on Windows, Game/Tools/art/process_import_requests.bat
 * moves pending requests to running/, runs build_art.bat with SHADOWGODS_ART_STEPS=meshes (which
 * imports every manifest asset whose .glb changed), then moves them to done/ or failed/. The
 * helper never reads a request's content: a file is only a trigger plus a note for people.
 */
export type ImportRequestStatus = "pending" | "running" | "done" | "failed";
const STATUS_DIRS: ImportRequestStatus[] = ["pending", "running", "done", "failed"];
export const IMPORT_REQUEST_ID_PATTERN = /^\d{8}T\d{6}Z_[0-9a-f]{8}$/;

export interface ImportRequestSummary {
  id: string;
  status: ImportRequestStatus;
  createdAt: string;
}

export const IMPORT_HELPER = "Game\\Tools\\art\\process_import_requests.bat";

export function importRequestsDisabledReason(): string | null {
  if (config.design.importRequestsEnabled) return null;
  return (
    "Import requests are off on this server. Set DESIGN_IMPORT_REQUESTS_ENABLED=true (and DESIGN_IMPORT_REQUESTS_DIR " +
    `if the art root is not shared) to queue them; ${IMPORT_HELPER} then runs the Unreal import on Windows.`
  );
}

function createdAtFromId(id: string): string {
  const m = /^(\d{4})(\d{2})(\d{2})T(\d{2})(\d{2})(\d{2})Z/.exec(id);
  return m ? `${m[1]}-${m[2]}-${m[3]}T${m[4]}:${m[5]}:${m[6]}Z` : "";
}

export async function createImportRequest(input: { assets?: string[]; note?: string }): Promise<ImportRequestSummary> {
  const now = new Date();
  const stamp = now.toISOString().replace(/[-:]/g, "").replace(/\.\d+Z$/, "Z");
  const id = `${stamp}_${crypto.randomBytes(4).toString("hex")}`;
  const pending = resolveInside(config.design.importRequestsDir, "pending");
  await fs.mkdir(pending, { recursive: true });
  const request = {
    id,
    createdAt: now.toISOString(),
    requestedBy: "control-plane admin",
    steps: "meshes",
    assets: input.assets ?? [],
    note: input.note ?? "",
    howTo: `Run ${IMPORT_HELPER} on Windows: it imports every asset in the design output's manifest.json whose .glb changed.`,
  };
  await fs.writeFile(resolveInside(pending, `${id}.json`), `${JSON.stringify(request, null, 2)}\n`, { flag: "wx" });
  return { id, status: "pending", createdAt: request.createdAt };
}

export async function listImportRequests(limit = 30): Promise<ImportRequestSummary[]> {
  const found: ImportRequestSummary[] = [];
  for (const status of STATUS_DIRS) {
    let names: string[];
    try {
      names = await fs.readdir(resolveInside(config.design.importRequestsDir, status));
    } catch {
      continue;
    }
    for (const name of names) {
      const id = name.endsWith(".json") ? name.slice(0, -5) : "";
      if (IMPORT_REQUEST_ID_PATTERN.test(id)) found.push({ id, status, createdAt: createdAtFromId(id) });
    }
  }
  return found.sort((a, b) => b.id.localeCompare(a.id)).slice(0, limit);
}
