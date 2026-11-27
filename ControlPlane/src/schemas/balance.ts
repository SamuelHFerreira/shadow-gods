import { z } from "zod";

export const putBalanceBodySchema = z.object({
  // The UE5 dedicated server only consumes numeric params (they feed
  // GameplayEffect SetByCaller magnitudes), so reject anything else up front
  // instead of storing a value the game would silently ignore.
  value: z.number().finite(),
});
export type PutBalanceBody = z.infer<typeof putBalanceBodySchema>;
