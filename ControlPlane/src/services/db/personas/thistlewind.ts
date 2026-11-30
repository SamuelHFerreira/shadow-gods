import type { AuthoredNpcSeed } from "./types";

/**
 * Thistlewind's speaking NPCs: GDD/continents/continent-04-thistlewind.md, "People of Hush".
 *
 * Empty until the TW-D data package fills it. Copy the GDD's persona blocks here the way
 * galeport.ts does: the shared setting block (HUSH_SETTING) as a constant, one prompt per NPC, and
 * ids equal to the roster's ControlPlaneId. personas/index.ts already seeds this list, so adding
 * an NPC touches no other file.
 */
export const personas: readonly AuthoredNpcSeed[] = [];
