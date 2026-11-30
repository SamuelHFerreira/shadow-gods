/**
 * Identifies an uploaded reference image by its magic bytes (never by its file name or the
 * client's MIME type) and reads its pixel size from the header. Only PNG, JPEG, WebP and GIF are
 * accepted; anything else (SVG, HTML, BMP, TIFF, archives...) is rejected. Pillow identifies
 * formats by the same signatures, so the engine decodes exactly what was allowlisted here.
 */
export type ImageFormat = "png" | "jpeg" | "webp" | "gif";

export interface ImageInfo {
  format: ImageFormat;
  mime: string;
  ext: string;
  width: number;
  height: number;
}

const MIME: Record<ImageFormat, string> = {
  png: "image/png",
  jpeg: "image/jpeg",
  webp: "image/webp",
  gif: "image/gif",
};
const EXT: Record<ImageFormat, string> = { png: "png", jpeg: "jpg", webp: "webp", gif: "gif" };

const PNG_SIGNATURE = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);

function info(format: ImageFormat, width: number, height: number): ImageInfo | null {
  if (!Number.isInteger(width) || !Number.isInteger(height) || width < 1 || height < 1) return null;
  return { format, mime: MIME[format], ext: EXT[format], width, height };
}

function sniffPng(buf: Buffer): ImageInfo | null {
  if (buf.length < 24 || !buf.subarray(0, 8).equals(PNG_SIGNATURE)) return null;
  if (buf.toString("latin1", 12, 16) !== "IHDR") return null;
  return info("png", buf.readUInt32BE(16), buf.readUInt32BE(20));
}

function sniffGif(buf: Buffer): ImageInfo | null {
  if (buf.length < 10) return null;
  const signature = buf.toString("latin1", 0, 6);
  if (signature !== "GIF87a" && signature !== "GIF89a") return null;
  return info("gif", buf.readUInt16LE(6), buf.readUInt16LE(8));
}

function sniffWebp(buf: Buffer): ImageInfo | null {
  if (buf.length < 30 || buf.toString("latin1", 0, 4) !== "RIFF" || buf.toString("latin1", 8, 12) !== "WEBP") return null;
  const chunk = buf.toString("latin1", 12, 16);
  if (chunk === "VP8 ") {
    // Lossy: a 3-byte frame tag, the start code 9d 01 2a, then 14-bit width and height.
    if (buf[23] !== 0x9d || buf[24] !== 0x01 || buf[25] !== 0x2a) return null;
    return info("webp", buf.readUInt16LE(26) & 0x3fff, buf.readUInt16LE(28) & 0x3fff);
  }
  if (chunk === "VP8L") {
    // Lossless: signature 0x2f, then (width - 1) and (height - 1) in 14 bits each.
    if (buf[20] !== 0x2f) return null;
    const bits = buf.readUInt32LE(21);
    return info("webp", (bits & 0x3fff) + 1, ((bits >>> 14) & 0x3fff) + 1);
  }
  if (chunk === "VP8X") {
    // Extended: canvas (width - 1) and (height - 1) in 24 bits each.
    return info("webp", buf.readUIntLE(24, 3) + 1, buf.readUIntLE(27, 3) + 1);
  }
  return null;
}

// Start-of-frame markers carry the image size; DHT (c4), JPG (c8) and DAC (cc) do not.
const JPEG_SOF = new Set([0xc0, 0xc1, 0xc2, 0xc3, 0xc5, 0xc6, 0xc7, 0xc9, 0xca, 0xcb, 0xcd, 0xce, 0xcf]);

function sniffJpeg(buf: Buffer): ImageInfo | null {
  if (buf.length < 4 || buf[0] !== 0xff || buf[1] !== 0xd8 || buf[2] !== 0xff) return null;
  let offset = 2;
  // Walk the marker segments up to the frame header; bounded by the buffer and a step limit.
  for (let steps = 0; steps < 10_000 && offset + 4 <= buf.length; steps++) {
    if (buf[offset] !== 0xff) return null;
    const marker = buf[offset + 1]!;
    if (marker === 0xff) {
      offset += 1; // fill byte
      continue;
    }
    if (marker === 0xd8 || marker === 0x01 || (marker >= 0xd0 && marker <= 0xd7)) {
      offset += 2; // markers without a length
      continue;
    }
    if (marker === 0xd9 || marker === 0xda) return null; // end of image / start of scan before any frame header
    const length = buf.readUInt16BE(offset + 2);
    if (length < 2) return null;
    if (JPEG_SOF.has(marker)) {
      if (offset + 9 > buf.length) return null;
      return info("jpeg", buf.readUInt16BE(offset + 7), buf.readUInt16BE(offset + 5));
    }
    offset += 2 + length;
  }
  return null;
}

export function sniffImage(buf: Buffer): ImageInfo | null {
  return sniffPng(buf) ?? sniffJpeg(buf) ?? sniffWebp(buf) ?? sniffGif(buf);
}

export function mimeForFormat(format: ImageFormat): string {
  return MIME[format];
}
