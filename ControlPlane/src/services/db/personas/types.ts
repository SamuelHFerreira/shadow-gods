/**
 * An authored NPC persona: one row of the `npcs` table with origin 'authored'. `id` is the NPC
 * actor's ControlPlaneId in the game (its QuestNpcID for quest NPCs).
 */
export interface AuthoredNpcSeed {
  readonly id: string;
  readonly displayName: string;
  readonly systemPrompt: string;
  readonly loreTags: readonly string[];
}
