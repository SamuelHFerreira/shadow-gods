import type { FastifyReply } from "fastify";
import type { ZodType } from "zod";

/**
 * Parses `input` against `schema`. On failure, sends a 400 with a compact
 * list of validation issues (no internals/stack traces) and returns
 * `undefined` - callers must check for that and return early without
 * proceeding to use the data.
 */
export function parseOrReject<T>(schema: ZodType<T>, input: unknown, reply: FastifyReply): T | undefined {
  const result = schema.safeParse(input);
  if (!result.success) {
    reply.code(400).send({
      error: "invalid request",
      details: result.error.issues.map((issue) => ({ path: issue.path.join("."), message: issue.message })),
    });
    return undefined;
  }
  return result.data;
}
