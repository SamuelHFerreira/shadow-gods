import type { FastifyInstance } from "fastify";
import { requireAdminSession, requireServerSecret } from "../plugins/auth";
import { writeAuditLog } from "../services/db/auditRepo";
import { deleteNpc, getNpcById, insertNpc, listNpcs, patchNpc } from "../services/db/npcRepo";
import { npcRowToDto } from "../services/db/types";
import { createNpcBodySchema, patchNpcBodySchema, registerNpcBodySchema } from "../schemas/npc";
import { npcIdParamSchema } from "../schemas/common";
import { parseOrReject } from "../util/validate";
import { newNpcId } from "../util/ids";
import { config } from "../config";

const DEFAULT_TEMPERATURE = 0.8;
const DEFAULT_MAX_TOKENS = 200;
const DEFAULT_MEMORY_WINDOW_TURNS = 6;

export async function npcRoutes(app: FastifyInstance): Promise<void> {
  // --- Admin web UI: full CRUD over all NPCs (authored + dynamic) ---

  app.get("/api/npcs", { preHandler: requireAdminSession }, async (_request, reply) => {
    reply.send(listNpcs().map(npcRowToDto));
  });

  app.post("/api/npcs", { preHandler: requireAdminSession }, async (request, reply) => {
    const body = parseOrReject(createNpcBodySchema, request.body, reply);
    if (!body) return;

    const id = body.id ?? newNpcId();
    if (getNpcById(id)) {
      reply.code(409).send({ error: "an NPC with this id already exists" });
      return;
    }

    const row = insertNpc({
      id,
      origin: "authored",
      displayName: body.displayName,
      systemPrompt: body.systemPrompt,
      loreTags: body.loreTags ?? [],
      provider: body.provider ?? "anthropic",
      model: body.model ?? config.defaultNpcModel,
      temperature: body.temperature ?? DEFAULT_TEMPERATURE,
      maxTokens: body.maxTokens ?? DEFAULT_MAX_TOKENS,
      memoryWindowTurns: body.memoryWindowTurns ?? DEFAULT_MEMORY_WINDOW_TURNS,
      spawnedByServerSessionId: null,
    });
    writeAuditLog("admin", "npc.create", id);
    reply.code(201).send(npcRowToDto(row));
  });

  app.patch("/api/npcs/:id", { preHandler: requireAdminSession }, async (request, reply) => {
    const params = parseOrReject(npcIdParamSchema, request.params, reply);
    if (!params) return;
    const body = parseOrReject(patchNpcBodySchema, request.body, reply);
    if (!body) return;

    if (!getNpcById(params.id)) {
      reply.code(404).send({ error: "not found" });
      return;
    }

    const updated = patchNpc(params.id, body);
    if (!updated) {
      reply.code(404).send({ error: "not found" });
      return;
    }
    writeAuditLog("admin", "npc.update", params.id);
    reply.send(npcRowToDto(updated));
  });

  app.delete("/api/npcs/:id", { preHandler: requireAdminSession }, async (request, reply) => {
    const params = parseOrReject(npcIdParamSchema, request.params, reply);
    if (!params) return;

    const deleted = deleteNpc(params.id);
    if (!deleted) {
      reply.code(404).send({ error: "not found" });
      return;
    }
    writeAuditLog("admin", "npc.delete", params.id);
    reply.send({ ok: true });
  });

  // --- UE5 dedicated server: register a dynamically-spawned NPC at runtime ---

  app.post("/api/npcs/register", { preHandler: requireServerSecret }, async (request, reply) => {
    const body = parseOrReject(registerNpcBodySchema, request.body, reply);
    if (!body) return;

    const id = body.id ?? newNpcId();
    if (getNpcById(id)) {
      reply.code(409).send({ error: "an NPC with this id already exists" });
      return;
    }

    insertNpc({
      id,
      origin: "dynamic",
      displayName: body.displayName,
      systemPrompt: body.systemPrompt,
      loreTags: body.loreTags ?? [],
      provider: "anthropic",
      model: body.model ?? config.defaultNpcModel,
      temperature: body.temperature ?? DEFAULT_TEMPERATURE,
      maxTokens: body.maxTokens ?? DEFAULT_MAX_TOKENS,
      memoryWindowTurns: body.memoryWindowTurns ?? DEFAULT_MEMORY_WINDOW_TURNS,
      spawnedByServerSessionId: body.spawnedByServerSessionId,
    });
    writeAuditLog("game-server", "npc.register", id);
    reply.code(201).send({ id });
  });
}
