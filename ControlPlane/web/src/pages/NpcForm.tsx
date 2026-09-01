import { useState } from "react";
import { api, ApiError, type NpcDto } from "../api";

interface Props {
  existing: NpcDto | null;
  onSaved: () => void;
  onCancel: () => void;
}

interface FormState {
  displayName: string;
  systemPrompt: string;
  loreTagsText: string;
  model: string;
  temperature: string;
  maxTokens: string;
  memoryWindowTurns: string;
}

function toFormState(npc: NpcDto | null): FormState {
  if (!npc) {
    return { displayName: "", systemPrompt: "", loreTagsText: "", model: "", temperature: "", maxTokens: "", memoryWindowTurns: "" };
  }
  return {
    displayName: npc.displayName,
    systemPrompt: npc.systemPrompt,
    loreTagsText: npc.loreTags.join(", "),
    model: npc.model,
    temperature: String(npc.temperature),
    maxTokens: String(npc.maxTokens),
    memoryWindowTurns: String(npc.memoryWindowTurns),
  };
}

export default function NpcForm({ existing, onSaved, onCancel }: Props) {
  const [form, setForm] = useState<FormState>(() => toFormState(existing));
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);

  function set<K extends keyof FormState>(key: K, value: FormState[K]) {
    setForm((prev) => ({ ...prev, [key]: value }));
  }

  async function handleSubmit(e: React.FormEvent) {
    e.preventDefault();
    setError(null);

    if (!form.displayName.trim() || !form.systemPrompt.trim()) {
      setError("Display name and system prompt are required");
      return;
    }

    const loreTags = form.loreTagsText
      .split(",")
      .map((t) => t.trim())
      .filter((t) => t.length > 0);

    const temperature = form.temperature.trim() === "" ? undefined : Number(form.temperature);
    const maxTokens = form.maxTokens.trim() === "" ? undefined : Number(form.maxTokens);
    const memoryWindowTurns = form.memoryWindowTurns.trim() === "" ? undefined : Number(form.memoryWindowTurns);

    if (temperature !== undefined && Number.isNaN(temperature)) {
      setError("Temperature must be a number");
      return;
    }
    if (maxTokens !== undefined && Number.isNaN(maxTokens)) {
      setError("Max tokens must be a number");
      return;
    }
    if (memoryWindowTurns !== undefined && Number.isNaN(memoryWindowTurns)) {
      setError("Memory window turns must be a number");
      return;
    }

    setBusy(true);
    try {
      if (existing) {
        await api.patchNpc(existing.id, {
          displayName: form.displayName.trim(),
          systemPrompt: form.systemPrompt,
          loreTags,
          model: form.model.trim() || undefined,
          temperature,
          maxTokens,
          memoryWindowTurns,
        });
      } else {
        await api.createNpc({
          displayName: form.displayName.trim(),
          systemPrompt: form.systemPrompt,
          loreTags,
          model: form.model.trim() || undefined,
          temperature,
          maxTokens,
          memoryWindowTurns,
        });
      }
      onSaved();
    } catch (err) {
      setError(err instanceof ApiError ? err.message : "Save failed");
    } finally {
      setBusy(false);
    }
  }

  return (
    <form className="panel" onSubmit={handleSubmit}>
      <div className="toolbar" style={{ marginBottom: "0.4rem" }}>
        <h3 style={{ margin: 0, fontSize: "0.95rem" }}>{existing ? `Edit ${existing.displayName}` : "New authored NPC"}</h3>
        {existing && <span className={`badge ${existing.origin}`}>{existing.origin}</span>}
      </div>
      {existing && (
        <p className="muted" style={{ marginTop: 0 }}>
          id: <code>{existing.id}</code>
        </p>
      )}

      <label htmlFor="displayName">Display name</label>
      <input id="displayName" type="text" value={form.displayName} onChange={(e) => set("displayName", e.target.value)} />

      <label htmlFor="systemPrompt">System prompt (persona)</label>
      <textarea id="systemPrompt" rows={6} value={form.systemPrompt} onChange={(e) => set("systemPrompt", e.target.value)} />

      <label htmlFor="loreTags">Lore tags (comma-separated)</label>
      <input id="loreTags" type="text" value={form.loreTagsText} onChange={(e) => set("loreTagsText", e.target.value)} placeholder="King Eric, the eclipse, Continent_Valcrest" />

      <div className="field-row">
        <div>
          <label htmlFor="model">Model</label>
          <input id="model" type="text" value={form.model} onChange={(e) => set("model", e.target.value)} placeholder="claude-haiku-4-5-20251001 (default)" />
        </div>
        <div>
          <label htmlFor="temperature">Temperature</label>
          <input id="temperature" type="number" step="0.1" min="0" max="2" value={form.temperature} onChange={(e) => set("temperature", e.target.value)} placeholder="0.8" />
        </div>
        <div>
          <label htmlFor="maxTokens">Max tokens</label>
          <input id="maxTokens" type="number" min="1" max="4000" value={form.maxTokens} onChange={(e) => set("maxTokens", e.target.value)} placeholder="200" />
        </div>
        <div>
          <label htmlFor="memoryWindowTurns">Memory window (turns)</label>
          <input
            id="memoryWindowTurns"
            type="number"
            min="0"
            max="50"
            value={form.memoryWindowTurns}
            onChange={(e) => set("memoryWindowTurns", e.target.value)}
            placeholder="6"
          />
        </div>
      </div>

      {error && <p className="error-text">{error}</p>}

      <div className="row-actions" style={{ marginTop: "0.9rem" }}>
        <button className="primary" type="submit" disabled={busy}>
          {busy ? "Saving..." : "Save"}
        </button>
        <button className="secondary" type="button" onClick={onCancel} disabled={busy}>
          Cancel
        </button>
      </div>
    </form>
  );
}
