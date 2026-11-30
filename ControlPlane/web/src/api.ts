export interface NpcDto {
  id: string;
  origin: "authored" | "dynamic";
  displayName: string;
  systemPrompt: string;
  loreTags: string[];
  provider: string;
  model: string;
  temperature: number;
  maxTokens: number;
  memoryWindowTurns: number;
  spawnedByServerSessionId: string | null;
  createdAt: string;
  updatedAt: string;
}

export interface BalanceSnapshot {
  version: number;
  params: Record<string, unknown>;
}

export class ApiError extends Error {
  constructor(
    public status: number,
    message: string,
    public code?: string,
    public details?: unknown,
  ) {
    super(message);
    this.name = "ApiError";
  }
}

async function request<T>(path: string, init?: RequestInit): Promise<T> {
  const res = await fetch(`/api${path}`, {
    ...init,
    credentials: "same-origin",
    // Only declare a JSON body when there is one: Fastify rejects an empty
    // body sent with content-type application/json (bodyless POST/DELETE).
    headers: {
      ...(init?.body !== undefined ? { "content-type": "application/json" } : {}),
      ...init?.headers,
    },
  });

  if (!res.ok) {
    let message = `Request failed (${res.status})`;
    let code: string | undefined;
    let details: unknown;
    try {
      const body = (await res.json()) as { error?: string; code?: string; details?: unknown };
      if (body.error) message = body.error;
      code = body.code;
      details = body.details;
    } catch {
      // response body wasn't JSON - keep the generic message
    }
    throw new ApiError(res.status, message, code, details);
  }

  if (res.status === 204) return undefined as T;
  return (await res.json()) as T;
}

export const api = {
  login: (token: string) => request<{ ok: true }>("/auth/login", { method: "POST", body: JSON.stringify({ token }) }),
  logout: () => request<{ ok: true }>("/auth/logout", { method: "POST" }),

  getBalance: () => request<BalanceSnapshot>("/balance"),
  putBalance: (key: string, value: number) =>
    request<{ key: string; value: unknown; version: number }>(`/balance/${encodeURIComponent(key)}`, {
      method: "PUT",
      body: JSON.stringify({ value }),
    }),

  listNpcs: () => request<NpcDto[]>("/npcs"),
  createNpc: (input: Partial<NpcDto> & { displayName: string; systemPrompt: string }) =>
    request<NpcDto>("/npcs", { method: "POST", body: JSON.stringify(input) }),
  patchNpc: (id: string, patch: Partial<NpcDto>) =>
    request<NpcDto>(`/npcs/${encodeURIComponent(id)}`, { method: "PATCH", body: JSON.stringify(patch) }),
  deleteNpc: (id: string) => request<{ ok: true }>(`/npcs/${encodeURIComponent(id)}`, { method: "DELETE" }),

  design: {
    meta: () => request<DesignMeta>("/design/meta"),
    listUploads: () => request<{ uploads: UploadDto[] }>("/design/uploads"),
    upload: (fileName: string, dataBase64: string) =>
      request<{ upload: UploadDto; existing: boolean }>("/design/uploads", { method: "POST", body: JSON.stringify({ fileName, dataBase64 }) }),
    analyse: (uploadId: string) =>
      request<{ job: JobDto<AnalyseResult> }>(`/design/uploads/${encodeURIComponent(uploadId)}/analyse`, { method: "POST", body: "{}" }),
    propose: (uploadId: string, input: { kind: string; region?: string; name?: string }) =>
      request<{ job: JobDto<ProposeResult> }>(`/design/uploads/${encodeURIComponent(uploadId)}/propose`, { method: "POST", body: JSON.stringify(input) }),
    buildPreview: (spec: unknown) => request<{ job: JobDto<BuildResult> }>("/design/builds", { method: "POST", body: JSON.stringify({ spec }) }),
    job: <T>(id: string) => request<{ job: JobDto<T> }>(`/design/jobs/${encodeURIComponent(id)}`),
    library: () => request<{ outputAvailable: boolean; items: LibraryItem[] }>("/design/library"),
    librarySpec: (path: string) => request<{ path: string; spec: unknown }>(`/design/library/spec?path=${encodeURIComponent(path)}`),
    saveSpec: (spec: unknown, overwrite: boolean) =>
      request<{ job: JobDto<SaveSpecResult> }>("/design/specs", { method: "POST", body: JSON.stringify({ spec, overwrite }) }),
    buildOutput: (path: string, confirmReplace: boolean) =>
      request<{ job: JobDto<BuildResult> }>("/design/specs/build", { method: "POST", body: JSON.stringify({ path, confirmReplace }) }),
    importRequests: () => request<ImportRequestsDto>("/design/import-requests"),
    requestImport: (assets: string[], note: string) =>
      request<{ request: ImportRequestSummary; helper: string }>("/design/import-requests", { method: "POST", body: JSON.stringify({ assets, note }) }),
  },
};

// --- Design Engine tab ---

export type JobStatus = "queued" | "running" | "succeeded" | "failed";

export interface JobDto<T = unknown> {
  id: string;
  type: string;
  label: string;
  status: JobStatus;
  createdAt: string;
  startedAt: string | null;
  finishedAt: string | null;
  result: T | null;
  error: { message: string; code?: string; details?: unknown } | null;
}

export interface DesignMeta {
  engineAvailable: boolean;
  engineMessage: string | null;
  outputAvailable: boolean;
  proposeKinds: string[];
  buildKinds: Array<{ kind: string; description: string }>;
  regions: Array<{ name: string; label: string }>;
  limits: { maxUploadBytes: number; maxImageSide: number; maxSpecBytes: number };
  importRequests: { enabled: boolean; reason: string | null; helper: string };
  jobs: { running: number; queued: number };
}

export interface UploadDto {
  id: string;
  format: string;
  mime: string;
  width: number;
  height: number;
  bytes: number;
  originalName: string;
  uploadedAt: string;
  imageUrl: string;
}

export interface Swatch {
  hex: string;
  lab: number[];
  share: number;
}

export interface ReferenceAnalysis {
  size: [number, number];
  original_size?: [number, number];
  has_alpha?: boolean;
  palette: Swatch[];
  subject_palette: Swatch[] | null;
  value: { histogram: number[]; median: number; mean: number; p10: number; p90: number; near_black: number; near_white: number; key: string };
  saturation: { chroma_mean: number; chroma_median: number; chroma_p90: number; hsv_saturation_mean: number; colourfulness: string };
  temperature: {
    warm_share: number;
    cool_share: number;
    neutral_share: number;
    balance: number;
    dominant_hues: Array<{ hue_deg: number; name: string; weight: number }>;
  };
  contrast: { rms: number; local: number; edge_density: number };
  silhouette: {
    method: string;
    confidence: number;
    reliability: string;
    height_over_width?: number;
    area_share?: number;
    fill?: number;
    elongation?: number;
    main_axis_deg?: number;
    upper_mass_share?: number;
    subject_blobs?: number;
    touches?: string[];
  };
}

export interface AnalyseResult {
  uploadId: string;
  analysis: ReferenceAnalysis;
  tags: string[];
  maskUrl: string | null;
}

export interface MeasuredField {
  value: unknown;
  measured?: unknown;
  confidence?: number;
  source?: string;
}

export interface PaletteEvidence {
  reference_hex?: string | null;
  share?: number | null;
  family?: string;
  family_hex?: string | null;
  cost?: number | null;
  source?: string;
}

export interface ProposeResult {
  uploadId: string;
  spec: Record<string, unknown>;
  previewUrl: string | null;
  measured: Record<string, MeasuredField> | null;
  palette: Record<string, PaletteEvidence | number> | null;
  notes: string;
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
  bounds_cm: { min?: number[]; max?: number[] } | null;
  slots: string[];
  sockets?: number;
  warnings?: string[];
}

export interface PreviewRef {
  name: string;
  url: string;
}

export interface BuildResult {
  specHash?: string;
  path?: string;
  assets: BuiltAsset[];
  previews: PreviewRef[];
  notes: string[];
  replaced?: Array<{ asset: string; spec: string | null }>;
}

export interface SaveSpecResult {
  path: string;
  name: string;
  overwritten: boolean;
}

export interface LibraryItem {
  name: string;
  kind: string | null;
  specPath: string | null;
  kits: string[];
  built: boolean;
  triangles: number;
  assets: BuiltAsset[];
  previews: PreviewRef[];
  notes: string;
}

export interface ImportRequestSummary {
  id: string;
  status: "pending" | "running" | "done" | "failed";
  createdAt: string;
}

export interface ImportRequestsDto {
  enabled: boolean;
  reason: string | null;
  helper: string;
  requests: ImportRequestSummary[];
}
