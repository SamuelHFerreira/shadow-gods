import type { FastifyInstance, FastifyReply, FastifyRequest } from "fastify";
import fastifyCookie from "@fastify/cookie";
import { config } from "../config";
import { safeCompare } from "../util/safeCompare";

/**
 * Two independent auth mechanisms, deliberately never interchangeable:
 *
 *  - Admin session cookie: proves a human logged into the web UI with
 *    ADMIN_TOKEN. Signed + httpOnly + short-lived, verified by
 *    `requireAdminSession`.
 *  - `X-Server-Secret` header: proves the caller is the UE5 dedicated
 *    server, verified against GAME_SERVER_SHARED_SECRET by
 *    `requireServerSecret`. Never accepted as proof of an admin session,
 *    and vice versa.
 */
export const SESSION_COOKIE_NAME = "cp_session";

export async function registerCookiePlugin(app: FastifyInstance): Promise<void> {
  await app.register(fastifyCookie, {
    secret: config.sessionSecret,
    hook: "onRequest",
  });
}

export function issueAdminSession(reply: FastifyReply): void {
  const expiresAtMs = Date.now() + config.sessionTtlSeconds * 1000;
  reply.setCookie(SESSION_COOKIE_NAME, String(expiresAtMs), {
    signed: true,
    httpOnly: true,
    sameSite: "lax",
    secure: config.isProduction,
    path: "/",
    maxAge: config.sessionTtlSeconds,
  });
}

export function clearAdminSession(reply: FastifyReply): void {
  reply.clearCookie(SESSION_COOKIE_NAME, { path: "/" });
}

function hasValidAdminSession(request: FastifyRequest): boolean {
  const raw = request.cookies[SESSION_COOKIE_NAME];
  if (!raw) return false;
  const unsigned = request.unsignCookie(raw);
  if (!unsigned.valid) return false;
  const expiresAtMs = Number(unsigned.value);
  if (!Number.isFinite(expiresAtMs)) return false;
  return Date.now() < expiresAtMs;
}

function getServerSecretHeader(request: FastifyRequest): string | undefined {
  const header = request.headers["x-server-secret"];
  return Array.isArray(header) ? header[0] : header;
}

function isValidServerSecret(request: FastifyRequest): boolean {
  const provided = getServerSecretHeader(request);
  return typeof provided === "string" && provided.length > 0 && safeCompare(provided, config.gameServerSharedSecret);
}

/** preHandler: UE5 dedicated server routes only. */
export async function requireServerSecret(request: FastifyRequest, reply: FastifyReply): Promise<void> {
  if (!isValidServerSecret(request)) {
    request.log.warn({ path: request.url }, "auth failure: invalid or missing X-Server-Secret");
    reply.code(401).send({ error: "unauthorized" });
  }
}

/** preHandler: admin web UI routes only. */
export async function requireAdminSession(request: FastifyRequest, reply: FastifyReply): Promise<void> {
  if (!hasValidAdminSession(request)) {
    request.log.warn({ path: request.url }, "auth failure: missing or expired admin session");
    reply.code(401).send({ error: "unauthorized" });
  }
}

/** preHandler: read-only routes usable by either the game server or the admin UI. */
export async function requireAdminOrServerSecret(request: FastifyRequest, reply: FastifyReply): Promise<void> {
  const serverSecretHeaderPresent = getServerSecretHeader(request) !== undefined;
  if (serverSecretHeaderPresent) {
    if (isValidServerSecret(request)) return;
    request.log.warn({ path: request.url }, "auth failure: invalid X-Server-Secret");
    reply.code(401).send({ error: "unauthorized" });
    return;
  }
  if (hasValidAdminSession(request)) return;
  request.log.warn({ path: request.url }, "auth failure: no valid server secret or admin session");
  reply.code(401).send({ error: "unauthorized" });
}
