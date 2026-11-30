import type { AuthoredNpcSeed } from "./types";

/**
 * The Sunwound's speaking NPCs: GDD/continents/continent-07-sunwound.md, "People of Gildmaw".
 *
 * Empty until the SW-D data package fills it. Copy the GDD's persona blocks here the way
 * galeport.ts does: the shared setting block (GILDMAW_SETTING) as a constant, one prompt per NPC, and
 * ids equal to the roster's ControlPlaneId. personas/index.ts already seeds this list, so adding
 * an NPC touches no other file.
 */
export const personas: readonly AuthoredNpcSeed[] = [];
