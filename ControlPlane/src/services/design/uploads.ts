import crypto from "node:crypto";
import fs from "node:fs/promises";
import type { FastifyBaseLogger } from "fastify";
import { config } from "../../config";
import { sniffImage, type ImageFormat } from "./imageSniff";
import { resolveInside } from "./safePath";

/**
 * Uploaded reference images. Each is stored as `<DESIGN_UPLOADS_DIR>/<id>.<ext>` with a
 * server-generated id and the extension of its detected format, next to `<id>.json` (its
 * metadata). The client's file name is kept only as display text in the metadata; it never
 * becomes part of a path. Uploads expire after DESIGN_UPLOAD_TTL_HOURS, and at most
 * DESIGN_MAX_UPLOADS are kept (the oldest go first).
 */
export const MAX_UPLOAD_BYTES = 15 * 1024 * 1024;
export const MAX_IMAGE_SIDE = 8000;
export const UPLOAD_ID_PATTERN = /^ref_[0-9a-f]{24}$/;

export interface UploadMeta {
  id: string;
  format: ImageFormat;
  mime: string;
  ext: string;
  width: number;
  height: number;
  bytes: number;
  sha256: string;
  originalName: string;
  uploadedAt: string;
}

export class UploadRejected extends Error {
  constructor(
    message: string,
    public readonly statusCode = 400,
  ) {
    super(message);
    this.name = "UploadRejected";
  }
}

/** Display-only text: no control characters, no folders, at most 120 characters. */
export function displayName(raw: string | undefined): string {
  if (!raw) return "";
  const base = raw.split(/[\\/]/).pop() ?? "";
  return base
    .normalize("NFC")
    .replace(/[\u0000-\u001f\u007f-\u009f\u2028\u2029]/g, "")
    .trim()
    .slice(0, 120);
}

const BASE64 = /^[A-Za-z0-9+/]*={0,2}$/;

/** Strict base64 to bytes: an invalid character or length is rejected, never skipped. */
export function decodeBase64Strict(text: string): Buffer {
  if (text.length % 4 !== 0 || !BASE64.test(text)) throw new UploadRejected("dataBase64 is not valid base64");
  return Buffer.from(text, "base64");
}

function uploadsDir(): string {
  return config.design.uploadsDir;
}

function metaPath(id: string): string {
  return resolveInside(uploadsDir(), `${id}.json`);
}

export function uploadImagePath(meta: UploadMeta): string {
  return resolveInside(uploadsDir(), `${meta.id}.${meta.ext}`);
}

function isUploadMeta(value: unknown): value is UploadMeta {
  const v = value as UploadMeta;
  return (
    typeof v === "object" &&
    v !== null &&
    typeof v.id === "string" &&
    UPLOAD_ID_PATTERN.test(v.id) &&
    ["png", "jpg", "webp", "gif"].includes(v.ext) &&
    typeof v.width === "number" &&
    typeof v.height === "number"
  );
}

export async function getUpload(id: string): Promise<UploadMeta | null> {
  if (!UPLOAD_ID_PATTERN.test(id)) return null;
  try {
    const parsed: unknown = JSON.parse(await fs.readFile(metaPath(id), "utf8"));
    return isUploadMeta(parsed) && parsed.id === id ? parsed : null;
  } catch {
    return null;
  }
}

export async function listUploads(): Promise<UploadMeta[]> {
  let names: string[];
  try {
    names = await fs.readdir(uploadsDir());
  } catch {
    return [];
  }
  const ids = names.filter((n) => n.endsWith(".json")).map((n) => n.slice(0, -5)).filter((id) => UPLOAD_ID_PATTERN.test(id));
  const metas = await Promise.all(ids.map((id) => getUpload(id)));
  return metas.filter((m): m is UploadMeta => m !== null).sort((a, b) => b.uploadedAt.localeCompare(a.uploadedAt));
}

async function removeUpload(meta: UploadMeta): Promise<void> {
  await fs.rm(uploadImagePath(meta), { force: true });
  await fs.rm(metaPath(meta.id), { force: true });
}

/**
 * Validates and stores an image: magic bytes (PNG, JPEG, WebP, GIF), size, and the pixel size
 * from the header (the engine checks it again when it decodes the file). The same bytes
 * uploaded twice give the same upload.
 */
export async function storeUpload(data: Buffer, originalName: string | undefined): Promise<{ upload: UploadMeta; existing: boolean }> {
  if (data.length === 0) throw new UploadRejected("the image is empty");
  if (data.length > MAX_UPLOAD_BYTES) throw new UploadRejected(`the image is larger than ${MAX_UPLOAD_BYTES / (1024 * 1024)} MB`, 413);
  const image = sniffImage(data);
  if (!image) throw new UploadRejected("only PNG, JPEG, WebP and GIF images are accepted");
  if (image.width > MAX_IMAGE_SIDE || image.height > MAX_IMAGE_SIDE) {
    throw new UploadRejected(`the image is ${image.width}x${image.height} px; at most ${MAX_IMAGE_SIDE}x${MAX_IMAGE_SIDE} px is accepted`);
  }
  const sha256 = crypto.createHash("sha256").update(data).digest("hex");

  const existing = (await listUploads()).find((m) => m.sha256 === sha256);
  if (existing) return { upload: existing, existing: true };

  await fs.mkdir(uploadsDir(), { recursive: true, mode: 0o700 });
  const meta: UploadMeta = {
    id: `ref_${crypto.randomBytes(12).toString("hex")}`,
    format: image.format,
    mime: image.mime,
    ext: image.ext,
    width: image.width,
    height: image.height,
    bytes: data.length,
    sha256,
    originalName: displayName(originalName),
    uploadedAt: new Date().toISOString(),
  };
  await fs.writeFile(uploadImagePath(meta), data, { flag: "wx", mode: 0o600 });
  await fs.writeFile(metaPath(meta.id), JSON.stringify(meta, null, 1), { flag: "wx", mode: 0o600 });
  return { upload: meta, existing: false };
}

/** Removes uploads past their TTL, then the oldest beyond DESIGN_MAX_UPLOADS. */
export async function sweepUploads(log: FastifyBaseLogger, now = Date.now()): Promise<void> {
  const uploads = await listUploads();
  const keep: UploadMeta[] = [];
  for (const meta of uploads) {
    if (now - Date.parse(meta.uploadedAt) > config.design.uploadTtlMs) await removeUpload(meta).catch((err) => log.warn({ err, id: meta.id }, "could not remove an expired upload"));
    else keep.push(meta);
  }
  for (const meta of keep.slice(config.design.maxUploads)) {
    await removeUpload(meta).catch((err) => log.warn({ err, id: meta.id }, "could not remove an old upload"));
  }
}

export function toUploadDto(meta: UploadMeta): Omit<UploadMeta, "sha256" | "ext"> & { imageUrl: string } {
  return {
    id: meta.id,
    format: meta.format,
    mime: meta.mime,
    width: meta.width,
    height: meta.height,
    bytes: meta.bytes,
    originalName: meta.originalName,
    uploadedAt: meta.uploadedAt,
    imageUrl: `/api/design/uploads/${meta.id}/image`,
  };
}
