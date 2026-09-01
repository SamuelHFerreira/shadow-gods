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
});

function loadConfig() {
  const parsed = envSchema.safeParse(process.env);
  if (!parsed.success) {
    const issues = parsed.error.issues.map((i) => `  - ${i.path.join(".")}: ${i.message}`).join("\n");
    // Intentionally thrown before the logger exists - this is a startup
    // configuration error, not a request-time error.
    throw new Error(`Invalid/missing environment configuration:\n${issues}\nSee ControlPlane/.env.example.`);
  }
  return parsed.data;
}

const env = loadConfig();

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

  sessionTtlSeconds: 4 * 60 * 60, // 4 hours
  npcDialogueTimeoutMs: 5000,

  webDistDir: path.resolve(__dirname, "..", "web", "dist"),
} as const;
