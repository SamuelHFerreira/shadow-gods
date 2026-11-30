import fs from "node:fs";
import fsp from "node:fs/promises";
import type { FastifyInstance, FastifyReply } from "fastify";
import { requireAdminSession } from "../plugins/auth";
import { writeAuditLog } from "../services/db/auditRepo";
import {
  MAX_BASE64_CHARS,
  MAX_SPEC_BYTES,
  PROPOSE_KINDS,
  buildOutputBodySchema,
  buildPreviewBodySchema,
  designSpecSchema,
  importRequestBodySchema,
  jobFileParamSchema,
  jobIdParamSchema,
  libraryPreviewParamSchema,
  proposeBodySchema,
  saveSpecBodySchema,
  specPathQuerySchema,
  uploadBodySchema,
  uploadIdParamSchema,
} from "../schemas/design";
import {
  DesignRequestError,
  blueprintRegions,
  buildKinds,
  startAnalyse,
  startBuildOutput,
  startBuildPreview,
  startPropose,
  startSaveSpec,
  type BuildKind,
} from "../services/design/designService";
import { EngineError, stopAllEngineProcesses } from "../services/design/engineRunner";
import {
  IMPORT_HELPER,
  createImportRequest,
  importRequestsDisabledReason,
  listImportRequests,
} from "../services/design/importRequests";
import { cleanScratchOnBoot, getJob, getJobFile, jobLimiterStats, startJobSweeper } from "../services/design/jobs";
import { buildLibrary, designOutputAvailable, libraryPreviewPath, readSpecFile } from "../services/design/library";
import { PathEscapeError, realpathInside } from "../services/design/safePath";
import {
  MAX_IMAGE_SIDE,
  MAX_UPLOAD_BYTES,
  UploadRejected,
  decodeBase64Strict,
  getUpload,
  listUploads,
  storeUpload,
  sweepUploads,
  toUploadDto,
  uploadImagePath,
} from "../services/design/uploads";
import { config } from "../config";
import { parseOrReject } from "../util/validate";

// Per-IP limits. Every route also requires the admin session, checked in onRequest so that an
// unauthenticated request is refused before its body is read.
const READ_LIMIT = { rateLimit: { max: 120, timeWindow: "1 minute" } };
const IMAGE_LIMIT = { rateLimit: { max: 600, timeWindow: "1 minute" } };
const POLL_LIMIT = { rateLimit: { max: 300, timeWindow: "1 minute" } };
const UPLOAD_LIMIT = { rateLimit: { max: 20, timeWindow: "1 minute" } };
const JOB_LIMIT = { rateLimit: { max: 30, timeWindow: "1 minute" } };
const ACTION_LIMIT = { rateLimit: { max: 10, timeWindow: "1 minute" } };

const UPLOAD_SWEEP_MS = 30 * 60_000;
const SPEC_BODY_LIMIT = MAX_SPEC_BYTES + 16 * 1024;

/** Sends the client-safe form of a design error; false when `err` is not one (the global handler logs it). */
function sendDesignError(reply: FastifyReply, err: unknown): boolean {
  if (err instanceof DesignRequestError) {
    reply.code(err.statusCode).send({ error: err.message, code: err.code, details: err.details });
    return true;
  }
  if (err instanceof UploadRejected) {
    reply.code(err.statusCode).send({ error: err.message });
    return true;
  }
  if (err instanceof EngineError) {
    const status = err.kind === "busy" ? 429 : err.kind === "unavailable" ? 503 : 502;
    reply.code(status).send({ error: err.safeMessage, code: err.kind });
    return true;
  }
  if (err instanceof PathEscapeError) {
    reply.code(400).send({ error: "invalid path" });
    return true;
  }
  return false;
}

/** Streams an image the server itself located; headers keep a browser from treating it as anything else. */
function sendImage(reply: FastifyReply, absolutePath: string, mime: string): FastifyReply {
  return reply
    .header("Content-Type", mime)
    .header("X-Content-Type-Options", "nosniff")
    .header("Content-Security-Policy", "default-src 'none'; sandbox")
    .header("Content-Disposition", "inline")
    .header("Cache-Control", "private, max-age=300")
    .send(fs.createReadStream(absolutePath));
}

export async function designRoutes(app: FastifyInstance): Promise<void> {
  const admin = { onRequest: requireAdminSession };

  await fsp.mkdir(config.design.scratchDir, { recursive: true, mode: 0o700 });
  await cleanScratchOnBoot(app.log);
  void sweepUploads(app.log);
  const stopJobSweeper = startJobSweeper(app.log);
  const uploadSweeper = setInterval(() => void sweepUploads(app.log), UPLOAD_SWEEP_MS);
  uploadSweeper.unref();
  app.addHook("onClose", async () => {
    stopJobSweeper();
    clearInterval(uploadSweeper);
    stopAllEngineProcesses();
  });

  // ------------------------------------------------------------------------------ meta, library

  app.get("/api/design/meta", { ...admin, config: READ_LIMIT }, async (request, reply) => {
    let kinds: BuildKind[] = [];
    let engineMessage: string | null = null;
    try {
      kinds = await buildKinds(request.log);
    } catch (err) {
      if (!(err instanceof EngineError)) request.log.error({ err }, "design engine check failed");
      engineMessage = err instanceof EngineError ? err.safeMessage : "the design engine is not available";
    }
    reply.send({
      engineAvailable: engineMessage === null,
      engineMessage,
      outputAvailable: await designOutputAvailable(),
      proposeKinds: PROPOSE_KINDS,
      buildKinds: kinds,
      regions: await blueprintRegions(),
      limits: { maxUploadBytes: MAX_UPLOAD_BYTES, maxImageSide: MAX_IMAGE_SIDE, maxSpecBytes: MAX_SPEC_BYTES },
      importRequests: { enabled: config.design.importRequestsEnabled, reason: importRequestsDisabledReason(), helper: IMPORT_HELPER },
      jobs: jobLimiterStats(),
    });
  });

  app.get("/api/design/library", { ...admin, config: READ_LIMIT }, async (_request, reply) => {
    reply.send({ outputAvailable: await designOutputAvailable(), items: await buildLibrary() });
  });

  app.get("/api/design/library/spec", { ...admin, config: READ_LIMIT }, async (request, reply) => {
    const query = parseOrReject(specPathQuerySchema, request.query, reply);
    if (!query) return;
    try {
      const file = await readSpecFile(query.path);
      if (!file) {
        reply.code(404).send({ error: "not found" });
        return;
      }
      if (file.data === null) {
        reply.code(422).send({ error: "the spec file is not valid JSON" });
        return;
      }
      reply.send({ path: file.path, spec: file.data });
    } catch (err) {
      if (!sendDesignError(reply, err)) throw err;
    }
  });

  app.get("/api/design/library/previews/:kit/:file", { ...admin, config: IMAGE_LIMIT }, async (request, reply) => {
    const params = parseOrReject(libraryPreviewParamSchema, request.params, reply);
    if (!params) return;
    try {
      const file = await libraryPreviewPath(params.kit, params.file);
      if (!file) {
        reply.code(404).send({ error: "not found" });
        return;
      }
      return sendImage(reply, file, "image/png");
    } catch (err) {
      if (!sendDesignError(reply, err)) throw err;
    }
  });

  // ------------------------------------------------------------------------------------ uploads

  app.post(
    "/api/design/uploads",
    { ...admin, bodyLimit: MAX_BASE64_CHARS + 64 * 1024, config: UPLOAD_LIMIT },
    async (request, reply) => {
      const body = parseOrReject(uploadBodySchema, request.body, reply);
      if (!body) return;
      try {
        const { upload, existing } = await storeUpload(decodeBase64Strict(body.dataBase64), body.fileName);
        writeAuditLog("admin", existing ? "design.upload_repeat" : "design.upload", upload.id);
        // The client's file name is user data: it is stored for display, not logged.
        request.log.info({ uploadId: upload.id, format: upload.format, bytes: upload.bytes, width: upload.width, height: upload.height, existing }, "design reference uploaded");
        void sweepUploads(request.log);
        reply.code(existing ? 200 : 201).send({ upload: toUploadDto(upload), existing });
      } catch (err) {
        if (err instanceof UploadRejected) request.log.warn({ reason: err.message }, "design upload rejected");
        if (!sendDesignError(reply, err)) throw err;
      }
    },
  );

  app.get("/api/design/uploads", { ...admin, config: READ_LIMIT }, async (_request, reply) => {
    reply.send({ uploads: (await listUploads()).slice(0, 50).map(toUploadDto) });
  });

  app.get("/api/design/uploads/:id/image", { ...admin, config: IMAGE_LIMIT }, async (request, reply) => {
    const params = parseOrReject(uploadIdParamSchema, request.params, reply);
    if (!params) return;
    const upload = await getUpload(params.id);
    const file = upload ? await realpathInside(config.design.uploadsDir, uploadImagePath(upload)) : null;
    if (!upload || !file) {
      reply.code(404).send({ error: "not found" });
      return;
    }
    return sendImage(reply, file, upload.mime);
  });

  app.post("/api/design/uploads/:id/analyse", { ...admin, config: JOB_LIMIT }, async (request, reply) => {
    const params = parseOrReject(uploadIdParamSchema, request.params, reply);
    if (!params) return;
    const upload = await getUpload(params.id);
    if (!upload) {
      reply.code(404).send({ error: "not found" });
      return;
    }
    try {
      const job = startAnalyse(upload, request.log);
      writeAuditLog("admin", "design.analyse", upload.id);
      reply.code(202).send({ job });
    } catch (err) {
      if (!sendDesignError(reply, err)) throw err;
    }
  });

  app.post("/api/design/uploads/:id/propose", { ...admin, config: JOB_LIMIT }, async (request, reply) => {
    const params = parseOrReject(uploadIdParamSchema, request.params, reply);
    if (!params) return;
    const body = parseOrReject(proposeBodySchema, request.body, reply);
    if (!body) return;
    const upload = await getUpload(params.id);
    if (!upload) {
      reply.code(404).send({ error: "not found" });
      return;
    }
    const regions = await blueprintRegions();
    if (body.region && regions.length > 0 && !regions.some((r) => r.name === body.region)) {
      reply.code(400).send({ error: `unknown region '${body.region}'` });
      return;
    }
    try {
      const job = startPropose(upload, body, request.log);
      writeAuditLog("admin", "design.propose", `${upload.id}:${body.kind}`);
      reply.code(202).send({ job });
    } catch (err) {
      if (!sendDesignError(reply, err)) throw err;
    }
  });

  // --------------------------------------------------------------------------------------- jobs

  app.post("/api/design/builds", { ...admin, bodyLimit: SPEC_BODY_LIMIT, config: JOB_LIMIT }, async (request, reply) => {
    const body = parseOrReject(buildPreviewBodySchema, request.body, reply);
    if (!body) return;
    try {
      const job = await startBuildPreview(body.spec, request.log);
      writeAuditLog("admin", "design.build_preview", body.spec.name);
      reply.code(202).send({ job });
    } catch (err) {
      if (!sendDesignError(reply, err)) throw err;
    }
  });

  app.get("/api/design/jobs/:id", { ...admin, config: POLL_LIMIT }, async (request, reply) => {
    const params = parseOrReject(jobIdParamSchema, request.params, reply);
    if (!params) return;
    const job = getJob(params.id);
    if (!job) {
      reply.code(404).send({ error: "not found (jobs expire after their TTL)" });
      return;
    }
    reply.send({ job });
  });

  app.get("/api/design/jobs/:id/files/:name", { ...admin, config: IMAGE_LIMIT }, async (request, reply) => {
    const params = parseOrReject(jobFileParamSchema, request.params, reply);
    if (!params) return;
    const file = getJobFile(params.id, params.name);
    if (!file) {
      reply.code(404).send({ error: "not found" });
      return;
    }
    return sendImage(reply, file, "image/png");
  });

  // ----------------------------------------------------------------------------- add to the game

  app.post("/api/design/specs", { ...admin, bodyLimit: SPEC_BODY_LIMIT, config: ACTION_LIMIT }, async (request, reply) => {
    const body = parseOrReject(saveSpecBodySchema, request.body, reply);
    if (!body) return;
    try {
      const job = await startSaveSpec(body.spec, body.overwrite === true, request.log);
      reply.code(202).send({ job });
    } catch (err) {
      if (!sendDesignError(reply, err)) throw err;
    }
  });

  app.post("/api/design/specs/build", { ...admin, config: ACTION_LIMIT }, async (request, reply) => {
    const body = parseOrReject(buildOutputBodySchema, request.body, reply);
    if (!body) return;
    try {
      const file = await readSpecFile(body.path);
      if (!file) {
        reply.code(404).send({ error: "no such spec; save it first" });
        return;
      }
      const spec = parseOrReject(designSpecSchema, file.data, reply);
      if (!spec) return;
      const job = await startBuildOutput(body.path, spec, body.confirmReplace === true, request.log);
      reply.code(202).send({ job });
    } catch (err) {
      if (!sendDesignError(reply, err)) throw err;
    }
  });

  app.get("/api/design/import-requests", { ...admin, config: READ_LIMIT }, async (_request, reply) => {
    reply.send({
      enabled: config.design.importRequestsEnabled,
      reason: importRequestsDisabledReason(),
      helper: IMPORT_HELPER,
      requests: config.design.importRequestsEnabled ? await listImportRequests() : [],
    });
  });

  app.post("/api/design/import-requests", { ...admin, config: ACTION_LIMIT }, async (request, reply) => {
    const reason = importRequestsDisabledReason();
    if (reason) {
      reply.code(403).send({ error: reason, code: "disabled" });
      return;
    }
    const body = parseOrReject(importRequestBodySchema, request.body ?? {}, reply);
    if (!body) return;
    try {
      const created = await createImportRequest(body);
      writeAuditLog("admin", "design.import_request", created.id);
      request.log.info({ requestId: created.id, assets: body.assets?.length ?? 0 }, "design import requested");
      reply.code(201).send({ request: created, helper: IMPORT_HELPER });
    } catch (err) {
      if (!sendDesignError(reply, err)) throw err;
    }
  });
}
