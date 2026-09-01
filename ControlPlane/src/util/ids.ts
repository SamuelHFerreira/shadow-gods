import { randomUUID } from "node:crypto";

export function newNpcId(): string {
  return `npc_${randomUUID()}`;
}

export function nowIso(): string {
  return new Date().toISOString();
}
