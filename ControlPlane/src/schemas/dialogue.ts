import { z } from "zod";

export const dialogueBodySchema = z
  .object({
    playerId: z.string().min(1).max(200),
    playerLine: z.string().min(1).max(2000),
    worldContextTags: z.array(z.string().min(1).max(120)).max(20).optional(),
  })
  .strict();
export type DialogueBody = z.infer<typeof dialogueBodySchema>;
