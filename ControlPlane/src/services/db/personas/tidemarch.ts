import type { AuthoredNpcSeed } from "./types";

/**
 * Tidemarch's speaking NPCs: GDD/continents/continent-06-tidemarch.md, "People of Moonhythe".
 *
 * Empty until the TM-D data package fills it. Copy the GDD's persona blocks here the way
 * galeport.ts does: the shared setting block (MOONHYTHE_SETTING) as a constant, one prompt per NPC, and
 * ids equal to the roster's ControlPlaneId. personas/index.ts already seeds this list, so adding
 * an NPC touches no other file.
 */
export const personas: readonly AuthoredNpcSeed[] = [];
