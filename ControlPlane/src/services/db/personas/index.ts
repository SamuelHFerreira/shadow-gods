import { personas as ashveil } from "./ashveil";
import { personas as galeport } from "./galeport";
import { personas as sunwound } from "./sunwound";
import { personas as thistlewind } from "./thistlewind";
import { personas as tidemarch } from "./tidemarch";
import type { AuthoredNpcSeed } from "./types";
import { personas as valcrest } from "./valcrest";

export type { AuthoredNpcSeed } from "./types";

/**
 * The authored personas, one module per region, in seeding order (Valcrest and Galeport, then the
 * kingdoms in the campaign's quest order). Each continent's team edits only its own module; this
 * list already includes every one of them.
 */
export const PERSONA_REGIONS: ReadonlyArray<readonly [region: string, personas: readonly AuthoredNpcSeed[]]> = [
  ["valcrest", valcrest],
  ["galeport", galeport],
  ["ashveil", ashveil],
  ["tidemarch", tidemarch],
  ["thistlewind", thistlewind],
  ["sunwound", sunwound],
];

/**
 * Concatenates the regions' personas in order. Throws when two entries share an id: the seed uses
 * INSERT OR IGNORE, so a duplicate would otherwise be dropped without a word.
 */
export function assembleAuthoredNpcs(
  regions: ReadonlyArray<readonly [string, readonly AuthoredNpcSeed[]]>,
): readonly AuthoredNpcSeed[] {
  const owner = new Map<string, string>();
  const assembled: AuthoredNpcSeed[] = [];
  for (const [region, personas] of regions) {
    for (const persona of personas) {
      const first = owner.get(persona.id);
      if (first !== undefined) {
        throw new Error(`authored NPC ${persona.id} is defined in both personas/${first}.ts and personas/${region}.ts`);
      }
      owner.set(persona.id, region);
      assembled.push(persona);
    }
  }
  return assembled;
}

/** Every authored NPC the Control Plane seeds, in seeding order. */
export const AUTHORED_NPCS: readonly AuthoredNpcSeed[] = assembleAuthoredNpcs(PERSONA_REGIONS);
