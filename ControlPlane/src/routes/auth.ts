import type { FastifyInstance } from "fastify";
import { config } from "../config";
import { clearAdminSession, issueAdminSession } from "../plugins/auth";
import { writeAuditLog } from "../services/db/auditRepo";
import { loginBodySchema } from "../schemas/auth";
import { safeCompare } from "../util/safeCompare";
import { parseOrReject } from "../util/validate";

export async function authRoutes(app: FastifyInstance): Promise<void> {
  app.post(
    "/api/auth/login",
    {
      config: {
        // Slow down credential guessing without leaking whether a given
        // token is "close" to correct - generic 401 either way, see below.
        rateLimit: { max: 10, timeWindow: "1 minute" },
      },
    },
    async (request, reply) => {
      const body = parseOrReject(loginBodySchema, request.body, reply);
      if (!body) return;

      const ok = safeCompare(body.token, config.adminToken);
      if (!ok) {
        writeAuditLog("admin", "login_failure");
        request.log.warn({ ip: request.ip }, "admin login failed");
        reply.code(401).send({ error: "invalid credentials" });
        return;
      }

      issueAdminSession(reply);
      writeAuditLog("admin", "login_success");
      reply.send({ ok: true });
    },
  );

  app.post("/api/auth/logout", async (_request, reply) => {
    clearAdminSession(reply);
    reply.send({ ok: true });
  });
}
