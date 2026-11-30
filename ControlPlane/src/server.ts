import fs from "node:fs";
import Fastify, { type FastifyError, type FastifyInstance } from "fastify";
import fastifyStatic from "@fastify/static";
import fastifyRateLimit from "@fastify/rate-limit";
import { config } from "./config";
import { registerCookiePlugin } from "./plugins/auth";
import { healthRoutes } from "./routes/health";
import { authRoutes } from "./routes/auth";
import { balanceRoutes } from "./routes/balance";
import { npcRoutes } from "./routes/npcs";
import { dialogueRoutes } from "./routes/dialogue";
import { designRoutes } from "./routes/design";

export async function buildServer(): Promise<FastifyInstance> {
  const app = Fastify({
    logger: {
      level: config.isProduction ? "info" : config.nodeEnv === "test" ? "silent" : "debug",
      // Redact anything that could carry a secret or session token if it
      // ever ends up in a logged request/response object.
      redact: {
        paths: [
          "req.headers.authorization",
          "req.headers['x-server-secret']",
          "req.headers.cookie",
          "res.headers['set-cookie']",
        ],
        censor: "[redacted]",
      },
    },
    // Not behind a reverse proxy: trusting X-Forwarded-For would let any
    // client spoof request.ip and get a fresh rate-limit bucket per request.
    // If a TLS reverse proxy is added in front, set this to that proxy's IP.
    trustProxy: false,
  });

  // Global safety net: never leak internals (stack traces, SQL, secrets) to
  // an HTTP client. Every caught exception is still logged server-side.
  // Registered BEFORE any plugin/route so every encapsulated child context
  // inherits it (Fastify copies the handler at register() time).
  app.setErrorHandler((error: FastifyError, request, reply) => {
    request.log.error({ err: error, path: request.url }, "unhandled request error");
    const statusCode = error.statusCode && error.statusCode >= 400 && error.statusCode < 500 ? error.statusCode : 500;
    if (statusCode < 500) {
      reply.code(statusCode).send({ error: error.message || "invalid request" });
      return;
    }
    reply.code(500).send({ error: "internal server error" });
  });

  await registerCookiePlugin(app);
  await app.register(fastifyRateLimit, { global: false });

  await app.register(healthRoutes);
  await app.register(authRoutes);
  await app.register(balanceRoutes);
  await app.register(npcRoutes);
  await app.register(dialogueRoutes);
  await app.register(designRoutes);

  if (config.npcLlmProvider === "agent-bridge") {
    app.log.warn({ bridgeDir: config.npcAgentBridgeDir }, "TEST MODE: NPC dialogue is answered by external agents through the agent bridge, not the Anthropic API");
  }

  // Serve the admin web UI's production build as static files from the same
  // origin, when it has been built. In local dev the game owner typically
  // runs `npm run dev` inside web/ instead (Vite dev server proxies /api to
  // this backend) - see web/vite.config.ts.
  if (fs.existsSync(config.webDistDir)) {
    await app.register(fastifyStatic, {
      root: config.webDistDir,
      wildcard: false,
    });
    app.setNotFoundHandler((request, reply) => {
      if (request.raw.method === "GET" && !request.url.startsWith("/api/")) {
        reply.sendFile("index.html");
        return;
      }
      reply.code(404).send({ error: "not found" });
    });
  } else {
    app.setNotFoundHandler((_request, reply) => {
      reply.code(404).send({ error: "not found" });
    });
  }

  return app;
}
