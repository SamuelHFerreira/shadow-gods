import { z } from "zod";

// Shared field validators (no defaults here - defaults are applied explicitly
// per-route so PATCH semantics stay "only touch what's provided").
const displayName = z.string().trim().min(1).max(200);
const systemPrompt = z.string().min(1).max(8000);
const loreTags = z.array(z.string().min(1).max(120)).max(50);
// Only the Anthropic provider is implemented right now; reject anything else
// rather than silently accepting an unsupported value.
const provider = z.literal("anthropic");
const model = z.string().min(1).max(200);
const temperature = z.number().min(0).max(2);
const maxTokens = z.number().int().min(1).max(4000);
const memoryWindowTurns = z.number().int().min(0).max(50);
const spawnedByServerSessionId = z.string().min(1).max(200);
const idField = z
  .string()
  .min(1)
  .max(120)
  .regex(/^[A-Za-z0-9_.:-]+$/, "id may only contain letters, numbers, '_', '.', ':' and '-'");

/** POST /api/npcs - admin creates an authored NPC. */
export const createNpcBodySchema = z
  .object({
    id: idField.optional(),
    displayName,
    systemPrompt,
    loreTags: loreTags.optional(),
    provider: provider.optional(),
    model: model.optional(),
    temperature: temperature.optional(),
    maxTokens: maxTokens.optional(),
    memoryWindowTurns: memoryWindowTurns.optional(),
  })
  .strict();
export type CreateNpcBody = z.infer<typeof createNpcBodySchema>;

/** PATCH /api/npcs/:id - admin partial update. All fields optional, but at least one required. */
export const patchNpcBodySchema = z
  .object({
    displayName: displayName.optional(),
    systemPrompt: systemPrompt.optional(),
    loreTags: loreTags.optional(),
    provider: provider.optional(),
    model: model.optional(),
    temperature: temperature.optional(),
    maxTokens: maxTokens.optional(),
    memoryWindowTurns: memoryWindowTurns.optional(),
  })
  .strict()
  .refine((body) => Object.keys(body).length > 0, { message: "at least one field must be provided" });
export type PatchNpcBody = z.infer<typeof patchNpcBodySchema>;

/** POST /api/npcs/register - UE5 server registers a new dynamic NPC at runtime. */
export const registerNpcBodySchema = z
  .object({
    id: idField.optional(),
    displayName,
    systemPrompt,
    loreTags: loreTags.optional(),
    model: model.optional(),
    temperature: temperature.optional(),
    maxTokens: maxTokens.optional(),
    memoryWindowTurns: memoryWindowTurns.optional(),
    spawnedByServerSessionId,
  })
  .strict();
export type RegisterNpcBody = z.infer<typeof registerNpcBodySchema>;
