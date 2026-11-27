import type { FastifyInstance } from "fastify";
import { requireServerSecret } from "../plugins/auth";
import { getNpcById } from "../services/db/npcRepo";
import { appendConversationTurn, getRecentConversation } from "../services/db/conversationRepo";
import { generateNpcLine } from "../services/llm/anthropicClient";
import { dialogueBodySchema } from "../schemas/dialogue";
import { npcIdParamSchema } from "../schemas/common";
import { parseOrReject } from "../util/validate";

export async function dialogueRoutes(app: FastifyInstance): Promise<void> {
  app.post(
    "/api/npcs/:id/dialogue",
    {
      preHandler: requireServerSecret,
      config: {
        // Cost cap: every call can hit the paid LLM API. Keyed by caller IP,
        // i.e. per dedicated server. Over the limit, the server gets a 429
        // and shows its own local fallback line.
        rateLimit: { max: 30, timeWindow: "1 minute" },
      },
    },
    async (request, reply) => {
      const params = parseOrReject(npcIdParamSchema, request.params, reply);
      if (!params) return;
      const body = parseOrReject(dialogueBodySchema, request.body, reply);
      if (!body) return;

      const npc = getNpcById(params.id);
      if (!npc) {
        reply.code(404).send({ error: "not found" });
        return;
      }

      const history = getRecentConversation(npc.id, body.playerId, npc.memory_window_turns);

      // Always keep the player's line in the transcript, even if the model
      // call below fails - it preserves conversational context for the next
      // attempt and the fallback line itself is not stored as if the NPC
      // "really" said it.
      appendConversationTurn(npc.id, body.playerId, "player", body.playerLine);

      const result = await generateNpcLine(npc, history, body.playerLine, body.worldContextTags, request.log);

      if (!result.usedFallback) {
        appendConversationTurn(npc.id, body.playerId, "npc", result.line);
      }

      // Always 200: gameplay must never block or crash on an LLM hiccup.
      reply.send({ line: result.line });
    },
  );
}
