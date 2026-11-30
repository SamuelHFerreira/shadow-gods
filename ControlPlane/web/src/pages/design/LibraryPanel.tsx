import { useEffect, useState } from "react";
import { api, ApiError, type LibraryItem } from "../../api";
import { count, safeApiUrl } from "./designUtil";
import { BuildView } from "./SpecWorkbench";

interface Props {
  refreshKey: number;
  onLoadSpec: (path: string, text: string) => void;
}

export default function LibraryPanel({ refreshKey, onLoadSpec }: Props) {
  const [items, setItems] = useState<LibraryItem[] | null>(null);
  const [outputAvailable, setOutputAvailable] = useState(true);
  const [error, setError] = useState<string | null>(null);
  const [filter, setFilter] = useState("");
  const [kind, setKind] = useState("");
  const [selected, setSelected] = useState<LibraryItem | null>(null);
  const [specText, setSpecText] = useState<string | null>(null);
  const [specError, setSpecError] = useState<string | null>(null);

  async function load() {
    try {
      const library = await api.design.library();
      setItems(library.items);
      setOutputAvailable(library.outputAvailable);
      setError(null);
      setSelected((current) => (current ? (library.items.find((i) => i.name === current.name) ?? null) : null));
    } catch (err) {
      setError(err instanceof ApiError ? err.message : "Failed to load the library");
    }
  }

  useEffect(() => {
    void load();
  }, [refreshKey]);

  useEffect(() => {
    setSpecText(null);
    setSpecError(null);
    if (!selected?.specPath) return;
    let cancelled = false;
    api.design
      .librarySpec(selected.specPath)
      .then((r) => !cancelled && setSpecText(JSON.stringify(r.spec, null, 2)))
      .catch((err) => !cancelled && setSpecError(err instanceof ApiError ? err.message : "Failed to load the spec"));
    return () => {
      cancelled = true;
    };
  }, [selected?.specPath]);

  const kinds = [...new Set((items ?? []).map((i) => i.kind).filter((k): k is string => k !== null))].sort();
  const needle = filter.trim().toLowerCase();
  const shown = (items ?? []).filter((i) => (!kind || i.kind === kind) && (!needle || i.name.toLowerCase().includes(needle)));

  return (
    <div className="panel stack">
      <div className="toolbar" style={{ marginBottom: 0 }}>
        <h3 className="section-title">Library: what the engine already has</h3>
        <div className="row-actions">
          <select aria-label="Filter by kind" value={kind} onChange={(e) => setKind(e.target.value)}>
            <option value="">all kinds</option>
            {kinds.map((k) => (
              <option key={k} value={k}>
                {k}
              </option>
            ))}
          </select>
          <input type="text" aria-label="Filter by name" placeholder="Filter by name" value={filter} onChange={(e) => setFilter(e.target.value)} />
          <button className="secondary" type="button" onClick={() => void load()}>
            Refresh
          </button>
        </div>
      </div>
      {!outputAvailable && <p className="muted">The shared design output is not available to this server: only the specs are listed.</p>}
      {error && <p className="error-text">{error}</p>}
      {items === null && !error && <p className="muted">Loading...</p>}

      <div className="library-grid">
        {shown.map((item) => {
          const thumb = safeApiUrl(item.previews[0]?.url);
          return (
            <button key={item.name} type="button" className={`library-card${selected?.name === item.name ? " selected" : ""}`} onClick={() => setSelected(item)}>
              <div className="library-thumb">{thumb ? <img src={thumb} alt={item.name} loading="lazy" /> : <span className="muted">no preview</span>}</div>
              <div className="library-name">{item.name}</div>
              <div className="muted">
                {item.kind ?? "?"} {item.built ? `- ${count(item.triangles)} tris` : ""}
              </div>
              <div>
                {item.specPath ? <span className="badge authored">spec</span> : <span className="badge dynamic">no spec</span>}{" "}
                {item.built ? <span className="badge authored">built</span> : <span className="badge dynamic">not built</span>}
              </div>
            </button>
          );
        })}
      </div>

      {selected && (
        <div className="panel stack library-detail">
          <div className="toolbar" style={{ marginBottom: 0 }}>
            <h3 className="section-title">{selected.name}</h3>
            <div className="row-actions">
              {selected.specPath && specText && (
                <button className="primary" type="button" onClick={() => onLoadSpec(selected.specPath!, specText)}>
                  Load into editor
                </button>
              )}
              <button className="secondary" type="button" onClick={() => setSelected(null)}>
                Close
              </button>
            </div>
          </div>
          <p className="muted" style={{ margin: 0 }}>
            {selected.kind ?? "unknown kind"}
            {selected.specPath && (
              <>
                {" "}
                - <code>specs/{selected.specPath}</code>
              </>
            )}
            {selected.kits.length > 0 && ` - kit ${selected.kits.join(", ")}`}
          </p>
          {selected.notes && <p className="muted">{selected.notes}</p>}
          {selected.built && <BuildView result={{ assets: selected.assets, previews: selected.previews, notes: [] }} />}
          {specError && <p className="error-text">{specError}</p>}
          {specText && <pre className="spec-view">{specText}</pre>}
        </div>
      )}
    </div>
  );
}
