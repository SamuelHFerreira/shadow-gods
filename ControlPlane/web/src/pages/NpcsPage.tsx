import { useEffect, useState } from "react";
import { api, ApiError, type NpcDto } from "../api";
import NpcForm from "./NpcForm";

type Mode = { kind: "list" } | { kind: "create" } | { kind: "edit"; npc: NpcDto };

export default function NpcsPage() {
  const [npcs, setNpcs] = useState<NpcDto[] | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [mode, setMode] = useState<Mode>({ kind: "list" });
  const [deletingId, setDeletingId] = useState<string | null>(null);

  async function load() {
    try {
      setNpcs(await api.listNpcs());
      setError(null);
    } catch (err) {
      setError(err instanceof ApiError ? err.message : "Failed to load NPCs");
    }
  }

  useEffect(() => {
    void load();
  }, []);

  async function handleDelete(npc: NpcDto) {
    if (!window.confirm(`Delete "${npc.displayName}" and its conversation history? This cannot be undone.`)) return;
    setDeletingId(npc.id);
    try {
      await api.deleteNpc(npc.id);
      if (mode.kind === "edit" && mode.npc.id === npc.id) setMode({ kind: "list" });
      await load();
    } catch (err) {
      setError(err instanceof ApiError ? err.message : "Failed to delete NPC");
    } finally {
      setDeletingId(null);
    }
  }

  function handleSaved() {
    setMode({ kind: "list" });
    void load();
  }

  return (
    <div className="two-col">
      <div className="stack">
        <div className="toolbar">
          <h2 style={{ margin: 0, fontSize: "1rem" }}>NPCs</h2>
          <button className="primary" onClick={() => setMode({ kind: "create" })}>
            New authored NPC
          </button>
        </div>

        {error && <p className="error-text">{error}</p>}

        <div className="panel table-wrap">
          <table>
            <thead>
              <tr>
                <th>Name</th>
                <th>Origin</th>
                <th>Model</th>
                <th style={{ width: "1%" }}></th>
              </tr>
            </thead>
            <tbody>
              {npcs?.length === 0 && (
                <tr>
                  <td colSpan={4} className="muted">
                    No NPCs yet. Create one, or have the game server register one at runtime.
                  </td>
                </tr>
              )}
              {npcs?.map((npc) => (
                <tr key={npc.id}>
                  <td>
                    <button className="link" style={{ padding: 0, fontWeight: 600 }} onClick={() => setMode({ kind: "edit", npc })}>
                      {npc.displayName}
                    </button>
                    <div className="muted">
                      <code>{npc.id}</code>
                    </div>
                  </td>
                  <td>
                    <span className={`badge ${npc.origin}`}>{npc.origin}</span>
                  </td>
                  <td>{npc.model}</td>
                  <td>
                    <div className="row-actions">
                      <button className="secondary" onClick={() => setMode({ kind: "edit", npc })}>
                        Edit
                      </button>
                      <button className="danger" onClick={() => void handleDelete(npc)} disabled={deletingId === npc.id}>
                        {deletingId === npc.id ? "Deleting..." : "Delete"}
                      </button>
                    </div>
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
      </div>

      <div>
        {mode.kind === "create" && <NpcForm existing={null} onSaved={handleSaved} onCancel={() => setMode({ kind: "list" })} />}
        {mode.kind === "edit" && <NpcForm existing={mode.npc} onSaved={handleSaved} onCancel={() => setMode({ kind: "list" })} />}
        {mode.kind === "list" && (
          <div className="panel">
            <p className="muted" style={{ margin: 0 }}>
              Select an NPC to edit its persona and model settings, or create a new authored NPC. NPCs the game server
              registers at runtime (origin <span className="badge dynamic">dynamic</span>) show up here automatically.
            </p>
          </div>
        )}
      </div>
    </div>
  );
}
