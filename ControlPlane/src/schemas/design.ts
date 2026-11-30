import { z } from "zod";
import { JOB_FILE_PATTERN, JOB_ID_PATTERN } from "../services/design/jobs";
import { KIT_PATTERN, PREVIEW_FILE_PATTERN, SPEC_PATH_PATTERN } from "../services/design/library";
import { MAX_UPLOAD_BYTES, UPLOAD_ID_PATTERN } from "../services/design/uploads";

/** The kinds `sgde refs propose` drafts (not the same list as the generator kinds). */
export const PROPOSE_KINDS = ["npc", "prop", "airship", "env_piece"] as const;
export const MAX_SPEC_BYTES = 128 * 1024;
const MAX_SPEC_DEPTH = 16;
// Base64 of the largest accepted image.
export const MAX_BASE64_CHARS = Math.ceil(MAX_UPLOAD_BYTES / 3) * 4;

/** SGDE's own rule for names and kits (they become /ShadowGodsArt/Meshes/<Kit>/SM_<Name>). */
export const assetNameSchema = z
  .string()
  .min(1)
  .max(64)
  .regex(/^[A-Za-z0-9_]+$/, "use letters, digits and _ only");

const identifierSchema = z
  .string()
  .min(1)
  .max(40)
  .regex(/^[a-z][a-z0-9_]*$/, "use lower-case letters, digits and _ only");

/** True when `value` nests deeper than `max` levels (iterative, so no recursion limit applies). */
function nestedDeeperThan(value: unknown, max: number): boolean {
  const stack: Array<[unknown, number]> = [[value, 0]];
  while (stack.length > 0) {
    const [current, depth] = stack.pop()!;
    if (depth > max) return true;
    if (current !== null && typeof current === "object") {
      for (const child of Object.values(current)) stack.push([child, depth + 1]);
    }
  }
  return false;
}

/**
 * The shape of an SGDE spec (sgde/specs.py Spec.from_dict): unknown top-level fields are refused,
 * as the engine refuses them. Whether `kind` is a registered generator, and the generator's own
 * parameters, are checked by the engine.
 */
export const designSpecSchema = z
  .object({
    kind: identifierSchema,
    name: assetNameSchema,
    kit: assetNameSchema,
    seed: z.number().int().min(0).max(2147483647).optional(),
    params: z.record(z.unknown()).optional(),
    palette_roles: z.record(z.string().max(64)).optional(),
    inspired_by: z.array(z.string().max(300)).max(20).optional(),
    notes: z.string().max(4000).optional(),
  })
  .strict()
  .superRefine((spec, ctx) => {
    const bytes = Buffer.byteLength(JSON.stringify(spec), "utf8");
    if (bytes > MAX_SPEC_BYTES) {
      ctx.addIssue({ code: z.ZodIssueCode.custom, message: `the spec is ${bytes} bytes; at most ${MAX_SPEC_BYTES} are accepted` });
    } else if (nestedDeeperThan(spec, MAX_SPEC_DEPTH)) {
      ctx.addIssue({ code: z.ZodIssueCode.custom, message: `the spec is nested deeper than ${MAX_SPEC_DEPTH} levels` });
    }
  });

export type DesignSpec = z.infer<typeof designSpecSchema>;

export const uploadBodySchema = z
  .object({
    fileName: z.string().max(255).optional(),
    dataBase64: z.string().min(1).max(MAX_BASE64_CHARS, "the image is larger than 15 MB"),
  })
  .strict();

export const uploadIdParamSchema = z.object({ id: z.string().regex(UPLOAD_ID_PATTERN, "invalid upload id") });
export const jobIdParamSchema = z.object({ id: z.string().regex(JOB_ID_PATTERN, "invalid job id") });
export const jobFileParamSchema = z.object({
  id: z.string().regex(JOB_ID_PATTERN, "invalid job id"),
  name: z.string().regex(JOB_FILE_PATTERN, "invalid file name"),
});
export const libraryPreviewParamSchema = z.object({
  kit: z.string().regex(KIT_PATTERN, "invalid kit"),
  file: z.string().regex(PREVIEW_FILE_PATTERN, "invalid file name"),
});
export const specPathSchema = z.string().max(160).regex(SPEC_PATH_PATTERN, "expected <folder>/<name>.json under specs/");
export const specPathQuerySchema = z.object({ path: specPathSchema }).strict();

export const proposeBodySchema = z
  .object({
    kind: z.enum(PROPOSE_KINDS),
    region: identifierSchema.optional(),
    name: assetNameSchema.optional(),
  })
  .strict();

export const buildPreviewBodySchema = z.object({ spec: designSpecSchema }).strict();
export const saveSpecBodySchema = z.object({ spec: designSpecSchema, overwrite: z.boolean().optional() }).strict();
export const buildOutputBodySchema = z.object({ path: specPathSchema, confirmReplace: z.boolean().optional() }).strict();
export const importRequestBodySchema = z
  .object({
    assets: z.array(assetNameSchema).max(100).optional(),
    note: z.string().max(200).optional(),
  })
  .strict();
