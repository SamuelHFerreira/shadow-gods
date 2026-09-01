import type { FastifyInstance } from "fastify";
import { requireAdminOrServerSecret, requireAdminSession } from "../plugins/auth";
import { getBalanceSnapshot, upsertBalanceParam } from "../services/db/balanceRepo";
import { writeAuditLog } from "../services/db/auditRepo";
import { putBalanceBodySchema } from "../schemas/balance";
import { balanceKeyParamSchema } from "../schemas/common";
import { parseOrReject } from "../util/validate";

export async function balanceRoutes(app: FastifyInstance): Promise<void> {
  app.get("/api/balance", { preHandler: requireAdminOrServerSecret }, async (_request, reply) => {
    reply.send(getBalanceSnapshot());
  });

  app.put("/api/balance/:key", { preHandler: requireAdminSession }, async (request, reply) => {
    const params = parseOrReject(balanceKeyParamSchema, request.params, reply);
    if (!params) return;
    const body = parseOrReject(putBalanceBodySchema, request.body, reply);
    if (!body) return;

    const result = upsertBalanceParam(params.key, body.value, "admin");
    writeAuditLog("admin", "balance.upsert", params.key);
    reply.send(result);
  });
}
