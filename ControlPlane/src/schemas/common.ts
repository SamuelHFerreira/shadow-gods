import { z } from "zod";

/** Allowlisted balance-param key: identifier-like, no path/SQL-unfriendly characters. */
export const balanceKeySchema = z
  .string()
  .min(1)
  .max(200)
  .regex(/^[A-Za-z0-9_.:-]+$/, "key may only contain letters, numbers, '_', '.', ':' and '-'");

/** Allowlisted NPC id shape - either our generated `npc_<uuid>` or a caller-supplied id in the same charset. */
export const npcIdSchema = z
  .string()
  .min(1)
  .max(120)
  .regex(/^[A-Za-z0-9_.:-]+$/, "id may only contain letters, numbers, '_', '.', ':' and '-'");

export const balanceKeyParamSchema = z.object({ key: balanceKeySchema });
export const npcIdParamSchema = z.object({ id: npcIdSchema });
