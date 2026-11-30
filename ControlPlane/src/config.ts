import path from "node:path";
import { z } from "zod";

/**
 * All runtime configuration is loaded from environment variables (see
 * `.env.example`). We fail fast at startup if a required secret is missing
 * rather than limping along with an insecure default - except for
 * ANTHROPIC_API_KEY, which is allowed to be absent: the dialogue route
 * degrades to a fallback line instead of the whole service refusing to boot.
 */
const envSchema = z.object({
  NODE_ENV: z.enum(["development", "test", "production"]).default("development"),
  PORT: z.coerce.number().int().min(1).max(65535).default(8787),
  DB_PATH: z.string().min(1).default("./data/control-plane.sqlite3"),

  GAME_SERVER_SHARED_SECRET: z.string().min(16, "GAME_SERVER_SHARED_SECRET must be at least 16 characters"),
  ADMIN_TOKEN: z.string().min(16, "ADMIN_TOKEN must be at least 16 characters"),
  SESSION_SECRET: z.string().min(32, "SESSION_SECRET must be at least 32 characters"),

  ANTHROPIC_API_KEY: z.string().optional().default(""),
  DEFAULT_NPC_MODEL: z.string().min(1).default("claude-haiku-4-5-20251001"),

  // Test mode only (see Game/Docs/agent-npc-test-mode.md): "agent-bridge" hands each
  // dialogue request to an external agent through files in
  // NPC_AGENT_BRIDGE_DIR instead of calling the Anthropic API.
  NPC_LLM_PROVIDER: z.enum(["anthropic", "agent-bridge"]).default("anthropic"),
  NPC_AGENT_BRIDGE_DIR: z.string().optional().default(""),
  NPC_AGENT_BRIDGE_TIMEOUT_MS: z.coerce.number().int().min(1000).max(600000).default(120000),

  // Design Engine tab: runs shadow-god-design-engine (SGDE, Python) on uploaded reference
  // images and specs. See README.md, "Design Engine tab".
  SGDE_ENGINE_DIR: z.string().optional().default(""),
  SGDE_PYTHON: z.string().min(1).default("python3"),
  SGDE_ART_ROOT: z.string().optional().default(""),
  SHADOWGODS_ART_ROOT: z.string().optional().default(""),
  DESIGN_UPLOADS_DIR: z.string().min(1).default("./data/design/uploads"),
  DESIGN_SCRATCH_DIR: z.string().min(1).default("./data/design/jobs"),
  DESIGN_MAX_CONCURRENT_JOBS: z.coerce.number().int().min(1).max(8).default(2),
  DESIGN_MAX_QUEUED_JOBS: z.coerce.number().int().min(0).max(50).default(6),
  DESIGN_BUILD_TIMEOUT_SECONDS: z.coerce.number().int().min(30).max(7200).default(900),
  DESIGN_JOB_TTL_MINUTES: z.coerce.number().int().min(5).max(10080).default(60),
  DESIGN_UPLOAD_TTL_HOURS: z.coerce.number().int().min(1).max(8760).default(168),
  DESIGN_MAX_UPLOADS: z.coerce.number().int().min(1).max(10000).default(200),
  // Off by default: "Request import into game" writes a job file that a helper on the Windows
  // side runs (Game/Tools/art/process_import_requests.bat); the server never runs Unreal itself.
  DESIGN_IMPORT_REQUESTS_ENABLED: z.enum(["true", "false", "1", "0"]).default("false"),
  DESIGN_IMPORT_REQUESTS_DIR: z.string().optional().default(""),
});

/**
 * The art root as a path this OS can open: SGDE_ART_ROOT, else SHADOWGODS_ART_ROOT (what SGDE
 * itself reads), else SGDE's default J:\ShadowGodsArt. A Windows drive path seen from Linux/WSL
 * becomes /mnt/<drive>/..., as in sgde/paths.py.
 */
function resolveArtRoot(configured: string): string {
  const raw = configured || "J:\\ShadowGodsArt";
  if (process.platform !== "win32" && /^[A-Za-z]:[\\/]/.test(raw)) {
    return `/mnt/${raw[0]!.toLowerCase()}/${raw.slice(3).replace(/\\/g, "/")}`;
  }
  return path.resolve(raw);
}

function resolveFromCwd(value: string): string {
  return path.isAbsolute(value) ? value : path.resolve(process.cwd(), value);
}

function loadConfig() {
  const parsed = envSchema.safeParse(process.env);
  if (!parsed.success) {
    const issues = parsed.error.issues.map((i) => `  - ${i.path.join(".")}: ${i.message}`).join("\n");
    // Intentionally thrown before the logger exists - this is a startup
    // configuration error, not a request-time error.
    throw new Error(`Invalid/missing environment configuration:\n${issues}\nSee ControlPlane/.env.example.`);
  }
  if (parsed.data.NPC_LLM_PROVIDER === "agent-bridge") {
    // A test harness must never answer real players' dialogue.
    if (parsed.data.NODE_ENV === "production") {
      throw new Error("NPC_LLM_PROVIDER=agent-bridge is a test mode and is refused when NODE_ENV=production.");
    }
    if (!parsed.data.NPC_AGENT_BRIDGE_DIR) {
      throw new Error("NPC_LLM_PROVIDER=agent-bridge requires NPC_AGENT_BRIDGE_DIR.");
    }
  }
  return parsed.data;
}

const env = loadConfig();

const sgdeArtRoot = resolveArtRoot(env.SGDE_ART_ROOT || env.SHADOWGODS_ART_ROOT);
const sgdeDesignDir = path.join(sgdeArtRoot, "Source", "Design");

export const config = {
  nodeEnv: env.NODE_ENV,
  isProduction: env.NODE_ENV === "production",
  port: env.PORT,
  dbPath: path.isAbsolute(env.DB_PATH) ? env.DB_PATH : path.resolve(process.cwd(), env.DB_PATH),

  gameServerSharedSecret: env.GAME_SERVER_SHARED_SECRET,
  adminToken: env.ADMIN_TOKEN,
  sessionSecret: env.SESSION_SECRET,

  anthropicApiKey: env.ANTHROPIC_API_KEY,
  defaultNpcModel: env.DEFAULT_NPC_MODEL,

  npcLlmProvider: env.NPC_LLM_PROVIDER,
  npcAgentBridgeDir: env.NPC_AGENT_BRIDGE_DIR ? path.resolve(env.NPC_AGENT_BRIDGE_DIR) : "",
  npcAgentBridgeTimeoutMs: env.NPC_AGENT_BRIDGE_TIMEOUT_MS,

  sessionTtlSeconds: 4 * 60 * 60, // 4 hours
  npcDialogueTimeoutMs: 5000,

  webDistDir: path.resolve(__dirname, "..", "web", "dist"),

  design: {
    // The engine sits next to the Control Plane in the repository (src/ or dist/ -> ../../Game/...).
    engineDir: env.SGDE_ENGINE_DIR
      ? resolveFromCwd(env.SGDE_ENGINE_DIR)
      : path.resolve(__dirname, "..", "..", "Game", "Tools", "shadow-god-design-engine"),
    python: env.SGDE_PYTHON,
    artRoot: sgdeArtRoot,
    // `sgde build`'s default output, which the art import ("meshes" step) reads.
    outputDir: path.join(sgdeDesignDir, "Meshes"),
    uploadsDir: resolveFromCwd(env.DESIGN_UPLOADS_DIR),
    scratchDir: resolveFromCwd(env.DESIGN_SCRATCH_DIR),
    maxConcurrentJobs: env.DESIGN_MAX_CONCURRENT_JOBS,
    maxQueuedJobs: env.DESIGN_MAX_QUEUED_JOBS,
    buildTimeoutMs: env.DESIGN_BUILD_TIMEOUT_SECONDS * 1000,
    analyseTimeoutMs: 120_000,
    jobTtlMs: env.DESIGN_JOB_TTL_MINUTES * 60_000,
    uploadTtlMs: env.DESIGN_UPLOAD_TTL_HOURS * 3_600_000,
    maxUploads: env.DESIGN_MAX_UPLOADS,
    importRequestsEnabled: env.DESIGN_IMPORT_REQUESTS_ENABLED === "true" || env.DESIGN_IMPORT_REQUESTS_ENABLED === "1",
    importRequestsDir: env.DESIGN_IMPORT_REQUESTS_DIR
      ? resolveFromCwd(env.DESIGN_IMPORT_REQUESTS_DIR)
      : path.join(sgdeDesignDir, "import-requests"),
  },
} as const;
