import { z } from "zod";

export const putBalanceBodySchema = z.object({
  value: z.unknown().refine((v) => v !== undefined, { message: "value is required" }),
});
export type PutBalanceBody = z.infer<typeof putBalanceBodySchema>;
