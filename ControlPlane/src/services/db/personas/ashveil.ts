import type { AuthoredNpcSeed } from "./types";

/**
 * Ashveil's speaking NPCs: GDD/continents/continent-03-ashveil.md, "People of Ballast".
 *
 * Empty until the AV-D data package fills it. Copy the GDD's persona blocks here the way
 * galeport.ts does: the shared setting block (BALLAST_SETTING) as a constant, one prompt per NPC, and
 * ids equal to the roster's ControlPlaneId. personas/index.ts already seeds this list, so adding
 * an NPC touches no other file.
 */
export const personas: readonly AuthoredNpcSeed[] = [];
