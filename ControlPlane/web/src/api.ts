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
    try {
      const body = (await res.json()) as { error?: string };
      if (body.error) message = body.error;
    } catch {
      // response body wasn't JSON - keep the generic message
    }
    throw new ApiError(res.status, message);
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
};
