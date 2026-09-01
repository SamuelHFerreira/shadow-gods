import { createHash, timingSafeEqual } from "node:crypto";

/**
 * Constant-time string comparison for secret checking (admin token, server
 * shared secret). Hashing both sides first equalizes buffer length before
 * `timingSafeEqual`, which throws on mismatched lengths and would otherwise
 * short-circuit before the safe comparison for inputs of different length.
 */
export function safeCompare(a: string, b: string): boolean {
  const digestA = createHash("sha256").update(a, "utf8").digest();
  const digestB = createHash("sha256").update(b, "utf8").digest();
  return timingSafeEqual(digestA, digestB);
}
