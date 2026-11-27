import { useEffect, useState } from "react";
import { api, ApiError, type BalanceSnapshot } from "../api";

function formatValue(value: unknown): string {
  return JSON.stringify(value, null, 2);
}

interface EditState {
  key: string;
  text: string;
  error: string | null;
}

export default function BalancePage() {
  const [snapshot, setSnapshot] = useState<BalanceSnapshot | null>(null);
  const [loadError, setLoadError] = useState<string | null>(null);
  const [editing, setEditing] = useState<EditState | null>(null);
  const [saving, setSaving] = useState(false);

  const [newKey, setNewKey] = useState("");
  const [newValueText, setNewValueText] = useState("");
  const [newError, setNewError] = useState<string | null>(null);

  async function load() {
    try {
      setSnapshot(await api.getBalance());
      setLoadError(null);
    } catch (err) {
      setLoadError(err instanceof ApiError ? err.message : "Failed to load balance parameters");
    }
  }

  useEffect(() => {
    void load();
  }, []);

  function startEdit(key: string, value: unknown) {
    setEditing({ key, text: formatValue(value), error: null });
  }

  async function saveEdit() {
    if (!editing) return;
    let parsed: unknown;
    try {
      parsed = JSON.parse(editing.text);
    } catch {
      parsed = undefined;
    }
    if (typeof parsed !== "number" || !Number.isFinite(parsed)) {
      setEditing({ ...editing, error: "Value must be a number (e.g. 42 or 1.5)" });
      return;
    }
    setSaving(true);
    try {
      await api.putBalance(editing.key, parsed);
      setEditing(null);
      await load();
    } catch (err) {
      setEditing({ ...editing, error: err instanceof ApiError ? err.message : "Save failed" });
    } finally {
      setSaving(false);
    }
  }

  async function addParam(e: React.FormEvent) {
    e.preventDefault();
    setNewError(null);
    if (!newKey.trim()) {
      setNewError("Key is required");
      return;
    }
    let parsed: unknown;
    try {
      parsed = JSON.parse(newValueText);
    } catch {
      parsed = undefined;
    }
    if (typeof parsed !== "number" || !Number.isFinite(parsed)) {
      setNewError("Value must be a number (e.g. 42 or 1.5)");
      return;
    }
    try {
      await api.putBalance(newKey.trim(), parsed);
      setNewKey("");
      setNewValueText("");
      await load();
    } catch (err) {
      setNewError(err instanceof ApiError ? err.message : "Failed to add parameter");
    }
  }

  if (loadError) {
    return (
      <div className="panel">
        <p className="error-text">{loadError}</p>
      </div>
    );
  }
  if (!snapshot) {
    return <p className="muted">Loading...</p>;
  }

  const keys = Object.keys(snapshot.params).sort();

  return (
    <div className="stack">
      <div className="toolbar">
        <h2 style={{ margin: 0, fontSize: "1rem" }}>Balance parameters</h2>
        <span className="muted">version {snapshot.version}</span>
      </div>

      <div className="panel table-wrap">
        <table>
          <thead>
            <tr>
              <th style={{ width: "30%" }}>Key</th>
              <th>Value</th>
              <th style={{ width: "1%" }}></th>
            </tr>
          </thead>
          <tbody>
            {keys.length === 0 && (
              <tr>
                <td colSpan={3} className="muted">
                  No balance parameters yet. Add one below.
                </td>
              </tr>
            )}
            {keys.map((key) => (
              <tr key={key}>
                <td>
                  <code>{key}</code>
                </td>
                <td>
                  {editing?.key === key ? (
                    <div className="stack">
                      <textarea
                        rows={Math.min(8, editing.text.split("\n").length + 1)}
                        value={editing.text}
                        onChange={(e) => setEditing({ ...editing, text: e.target.value, error: null })}
                      />
                      {editing.error && <p className="error-text">{editing.error}</p>}
                    </div>
                  ) : (
                    <pre style={{ margin: 0, whiteSpace: "pre-wrap" }}>{formatValue(snapshot.params[key])}</pre>
                  )}
                </td>
                <td>
                  {editing?.key === key ? (
                    <div className="row-actions">
                      <button className="primary" onClick={saveEdit} disabled={saving}>
                        Save
                      </button>
                      <button className="secondary" onClick={() => setEditing(null)} disabled={saving}>
                        Cancel
                      </button>
                    </div>
                  ) : (
                    <button className="link" onClick={() => startEdit(key, snapshot.params[key])}>
                      Edit
                    </button>
                  )}
                </td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>

      <div className="panel">
        <h3 style={{ marginTop: 0, fontSize: "0.92rem" }}>Add / overwrite a parameter</h3>
        <form onSubmit={addParam}>
          <div className="field-row">
            <div>
              <label htmlFor="new-key">Key</label>
              <input id="new-key" type="text" value={newKey} onChange={(e) => setNewKey(e.target.value)} placeholder="e.g. player_max_stamina" />
            </div>
          </div>
          <label htmlFor="new-value">Value (number)</label>
          <textarea id="new-value" rows={3} value={newValueText} onChange={(e) => setNewValueText(e.target.value)} placeholder="100" />
          {newError && <p className="error-text">{newError}</p>}
          <div style={{ marginTop: "0.6rem" }}>
            <button className="primary" type="submit">
              Save parameter
            </button>
          </div>
        </form>
      </div>
    </div>
  );
}
