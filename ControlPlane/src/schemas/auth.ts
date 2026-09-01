import { z } from "zod";

export const loginBodySchema = z.object({
  token: z.string().min(1).max(500),
});
export type LoginBody = z.infer<typeof loginBodySchema>;
