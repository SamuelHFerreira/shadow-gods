import { useEffect, useMemo, useState } from "react";
import {
  api,
  ApiError,
  type BuildResult,
  type DesignMeta,
  type ImportRequestSummary,
  type MeasuredField,
  type PaletteEvidence,
  type ProposeResult,
  type SaveSpecResult,
  type UploadDto,
} from "../../api";
import { COMMAND_LINE_ONLY, checkSpecText, count, duration, num, percent, safeApiUrl, safeHex, specTargetPath, suggestName } from "./designUtil";
import { useJob } from "./useJob";

function formatValue(value: unknown): string {
  if (value === null || value === undefined) return "-";
  if (typeof value === "number") return Number.isInteger(value) ? String(value) : value.toFixed(3);
  if (typeof value === "string" || typeof value === "boolean") return String(value);
  const text = JSON.stringify(value);
  return text.length > 80 ? `${text.slice(0, 77)}...` : text;
}

function MeasuredTable({ measured }: { measured: Record<string, MeasuredField> }) {
  return (
    <table className="compact">
      <thead>
        <tr>
          <th>Field</th>
          <th>Value</th>
          <th>Measured</th>
          <th>Confidence</th>
          <th>Source</th>
        </tr>
      </thead>
      <tbody>
        {Object.entries(measured).map(([field, m]) => (
          <tr key={field}>
            <td>
              <code>{field}</code>
            </td>
            <td>{formatValue(m.value)}</td>
            <td>{formatValue(m.measured)}</td>
            <td>
              <div className="confidence" title={percent(m.confidence)}>
                <div style={{ width: percent(Math.max(0, Math.min(1, m.confidence ?? 0))) }} />
              </div>
              <span className="muted">{num(m.confidence)}</span>
            </td>
            <td>
              <span className={`badge source-${m.source === "measured" ? "measured" : m.source === "clamped" ? "clamped" : "default"}`}>{m.source ?? "-"}</span>
            </td>
          </tr>
        ))}
      </tbody>
    </table>
  );
}

function PaletteRoles({ palette }: { palette: Record<string, PaletteEvidence | number> }) {
  const roles = Object.entries(palette).filter((entry): entry is [string, PaletteEvidence] => typeof entry[1] === "object" && entry[1] !== null);
  return (
    <table className="compact">
      <thead>
        <tr>
          <th>Role</th>
          <th>Reference colour</th>
          <th>Blueprint family</th>
          <th>Source</th>
        </tr>
      </thead>
      <tbody>
        {roles.map(([role, e]) => {
          const ref = safeHex(e.reference_hex);
          const fam = safeHex(e.family_hex);
          return (
            <tr key={role}>
              <td>{role}</td>
              <td>
                {ref ? (
                  <span className="inline-swatch">
                    <span className="swatch-chip small" style={{ background: ref }} />
                    <code>{ref}</code> <span className="muted">{percent(e.share ?? null)}</span>
                  </span>
                ) : (
                  <span className="muted">-</span>
                )}
              </td>
              <td>
                <span className="inline-swatch">
                  {fam && <span className="swatch-chip small" style={{ background: fam }} />}
                  <code>{e.family ?? "-"}</code>
                </span>
              </td>
              <td className="muted">{e.source ?? "-"}</td>
            </tr>
          );
        })}
      </tbody>
    </table>
  );
}

function sizeInMetres(bounds: { min?: number[]; max?: number[] } | null): string {
  const min = bounds?.min;
  const max = bounds?.max;
  if (!min || !max || min.length !== 3 || max.length !== 3) return "-";
  return [0, 1, 2].map((i) => ((max[i]! - min[i]!) / 100).toFixed(1)).join(" x ") + " m";
}

export function BuildView({ result }: { result: BuildResult }) {
  const warnings = result.assets.flatMap((a) => (a.warnings ?? []).map((w) => `${a.name}: ${w}`));
  return (
    <div className="stack">
      {result.previews.length > 0 && (
        <div className="preview-grid">
          {result.previews.map((p) => {
            const url = safeApiUrl(p.url);
            return url ? (
              <a key={p.name} href={url} target="_blank" rel="noopener noreferrer" title="Open full size">
                <img src={url} alt={p.name} loading="lazy" />
                <span className="muted">{p.name}</span>
              </a>
            ) : null;
          })}
        </div>
      )}
      <div className="table-wrap">
        <table className="compact">
          <thead>
            <tr>
              <th>Asset</th>
              <th>Triangles</th>
              <th>Vertices</th>
              <th>Size</th>
              <th>Nanite</th>
              <th>Collision</th>
              <th>Slots</th>
            </tr>
          </thead>
          <tbody>
            {result.assets.map((a) => (
              <tr key={`${a.kit}/${a.name}`}>
                <td>
                  <code>{a.ue_path ?? `${a.kit}/${a.name}`}</code>
                </td>
                <td>{count(a.triangles)}</td>
                <td>{count(a.vertices)}</td>
                <td>{sizeInMetres(a.bounds_cm)}</td>
                <td>{a.nanite === null ? "-" : a.nanite ? "yes" : "no"}</td>
                <td>{a.collision ?? "-"}</td>
                <td title={a.slots.join(", ")}>{a.slots.length}</td>
              </tr>
            ))}
          </tbody>
        </table>
      </div>
      {result.replaced && result.replaced.length > 0 && (
        <p className="muted">Replaced: {result.replaced.map((r) => `${r.asset} (from ${r.spec ?? "?"})`).join(", ")}</p>
      )}
      {(result.notes.length > 0 || warnings.length > 0) && (
        <ul className="notes">
          {[...warnings, ...result.notes].map((note, i) => (
            <li key={i}>{note}</li>
          ))}
        </ul>
      )}
    </div>
  );
}

interface Props {
  meta: DesignMeta | null;
  upload: UploadDto | null;
  specText: string;
  onSpecText: (text: string) => void;
  saved: { path: string; text: string } | null;
  onSaved: (saved: { path: string; text: string } | null) => void;
  onLibraryChanged: () => void;
}

export default function SpecWorkbench({ meta, upload, specText, onSpecText, saved, onSaved, onLibraryChanged }: Props) {
  const [kind, setKind] = useState("airship");
  const [region, setRegion] = useState("");
  const [name, setName] = useState("");
  const propose = useJob<ProposeResult>();
  const preview = useJob<BuildResult>(2000);
  const save = useJob<SaveSpecResult>();
  const output = useJob<BuildResult>(2000);
  const [requests, setRequests] = useState<ImportRequestSummary[]>([]);
  const [importMessage, setImportMessage] = useState<string | null>(null);
  const [importError, setImportError] = useState<string | null>(null);
  const [importing, setImporting] = useState(false);

  useEffect(() => {
    if (upload) setName(suggestName(kind, upload.originalName || upload.id));
  }, [upload?.id, kind]);

  const importEnabled = meta?.importRequests.enabled === true;
  useEffect(() => {
    if (!importEnabled) return;
    api.design
      .importRequests()
      .then((r) => setRequests(r.requests))
      .catch(() => undefined);
  }, [importEnabled]);

  const check = useMemo(() => (specText.trim() ? checkSpecText(specText, meta) : null), [specText, meta]);
  const spec = check?.spec ?? null;
  const target = spec ? specTargetPath(String(spec.name), String(spec.kit)) : null;
  const savedCurrent = saved !== null && saved.text === specText;
  const slowKind = spec !== null && COMMAND_LINE_ONLY.has(String(spec.kind));

  async function runPropose() {
    if (!upload) return;
    const outcome = await propose.run(() => api.design.propose(upload.id, { kind, region: region || undefined, name: name.trim() || undefined }));
    if (outcome.job?.status === "succeeded" && outcome.job.result) {
      onSpecText(JSON.stringify(outcome.job.result.spec, null, 2));
      onSaved(null);
      preview.reset();
    }
  }

  function formatJson() {
    try {
      onSpecText(JSON.stringify(JSON.parse(specText), null, 2));
    } catch {
      // the validation list already says why
    }
  }

  async function saveSpec(overwrite: boolean) {
    if (!spec) return;
    const text = specText;
    const outcome = await save.run(() => api.design.saveSpec(spec, overwrite));
    if (outcome.requestError?.code === "exists" && !overwrite) {
      if (window.confirm(`${outcome.requestError.message}.\n\nOverwrite specs/${target ?? "?"}?`)) {
        await saveSpec(true);
      } else {
        save.setError("Not saved: the existing spec was kept.");
      }
      return;
    }
    if (outcome.job?.status === "succeeded" && outcome.job.result) {
      onSaved({ path: outcome.job.result.path, text });
      onLibraryChanged();
    }
  }

  async function buildOutput(confirmReplace: boolean) {
    if (!saved) return;
    const outcome = await output.run(() => api.design.buildOutput(saved.path, confirmReplace));
    const failed = outcome.job?.status === "failed" ? outcome.job.error : null;
    if (failed?.code === "conflict" && !confirmReplace) {
      const replaced = (failed.details as { replaced?: Array<{ asset: string; spec: string | null }> } | undefined)?.replaced ?? [];
      const list = replaced.map((r) => `  ${r.asset} (built from ${r.spec ?? "?"})`).join("\n");
      if (window.confirm(`${failed.message}:\n\n${list}\n\nReplace them in the design output?`)) {
        await buildOutput(true);
      }
      return;
    }
    if (outcome.job?.status === "succeeded") onLibraryChanged();
  }

  async function requestImport() {
    setImportError(null);
    setImportMessage(null);
    setImporting(true);
    try {
      const assets = output.result?.assets.map((a) => a.name) ?? [];
      const created = await api.design.requestImport(assets, spec ? `after building ${String(spec.name)}` : "");
      setImportMessage(`Request ${created.request.id} queued. Run ${created.helper} on Windows to import it.`);
      setRequests((await api.design.importRequests()).requests);
    } catch (err) {
      setImportError(err instanceof ApiError ? err.message : "The request failed");
    } finally {
      setImporting(false);
    }
  }

  const proposal = propose.result;
  return (
    <div className="stack">
      <div className="panel stack">
        <h3 className="section-title">3. Draft a spec from the reference</h3>
        <div className="field-row">
          <div>
            <label htmlFor="design-kind">Kind</label>
            <select id="design-kind" value={kind} onChange={(e) => setKind(e.target.value)}>
              {(meta?.proposeKinds ?? ["airship"]).map((k) => (
                <option key={k} value={k}>
                  {k}
                </option>
              ))}
            </select>
          </div>
          <div>
            <label htmlFor="design-region">Region</label>
            <select id="design-region" value={region} onChange={(e) => setRegion(e.target.value)}>
              <option value="">default for the kind</option>
              {(meta?.regions ?? []).map((r) => (
                <option key={r.name} value={r.name}>
                  {r.name}
                </option>
              ))}
            </select>
          </div>
          <div>
            <label htmlFor="design-name">Spec name</label>
            <input id="design-name" type="text" value={name} maxLength={64} onChange={(e) => setName(e.target.value)} />
          </div>
        </div>
        <div className="row-actions">
          <button className="primary" type="button" disabled={!upload || propose.busy} onClick={() => void runPropose()}>
            {propose.busy ? `Proposing... ${duration(propose.elapsedSeconds)}` : "Propose spec"}
          </button>
          {!upload && <span className="muted">Upload a reference first.</span>}
        </div>
        {kind !== "airship" && (
          <p className="muted" style={{ margin: 0 }}>
            Drafts of kind {kind} carry measured proportions and palette roles but no generator exists for that kind yet: change "kind" in the editor (for
            example to lathe_prop, crate, barrel or rock) and adapt "params" before building.
          </p>
        )}
        {propose.error && <p className="error-text">{propose.error}</p>}
        {proposal && (
          <div className="stack">
            {safeApiUrl(proposal.previewUrl) && (
              <figure>
                <img className="wide" src={safeApiUrl(proposal.previewUrl)!} alt="Proposal: outline, measured lines and matched families" />
                <figcaption className="muted">Outline and matched families. This image contains the reference: local review only.</figcaption>
              </figure>
            )}
            {proposal.measured && (
              <>
                <h4>Measured proportions</h4>
                <MeasuredTable measured={proposal.measured} />
              </>
            )}
            {proposal.palette && (
              <>
                <h4>Palette roles</h4>
                <PaletteRoles palette={proposal.palette} />
              </>
            )}
            {proposal.notes && <p className="muted">{proposal.notes}</p>}
          </div>
        )}
      </div>

      <div className="panel stack">
        <div className="toolbar" style={{ marginBottom: 0 }}>
          <h3 className="section-title">4. Spec editor and preview build</h3>
          {target && (
            <span className="muted">
              saves as <code>specs/{target}</code>
            </span>
          )}
        </div>
        <textarea
          className="spec-editor"
          rows={18}
          spellCheck={false}
          value={specText}
          placeholder="Propose a spec above, or load one from the library below."
          onChange={(e) => onSpecText(e.target.value)}
        />
        {check && check.errors.length > 0 && (
          <ul className="notes error-text">
            {check.errors.map((e, i) => (
              <li key={i}>{e}</li>
            ))}
          </ul>
        )}
        {check && check.warnings.length > 0 && (
          <ul className="notes warning-text">
            {check.warnings.map((w, i) => (
              <li key={i}>{w}</li>
            ))}
          </ul>
        )}
        <div className="row-actions">
          <button className="primary" type="button" disabled={!spec || slowKind || preview.busy} onClick={() => void preview.run(() => api.design.buildPreview(spec))}>
            {preview.busy ? `Building preview... ${duration(preview.elapsedSeconds)}` : "Build preview"}
          </button>
          <button className="secondary" type="button" disabled={!specText.trim()} onClick={formatJson}>
            Format JSON
          </button>
        </div>
        <p className="muted" style={{ margin: 0 }}>
          A preview build runs in a scratch folder and touches nothing else. Props take seconds; airships take a few minutes.
        </p>
        {preview.error && <p className="error-text">{preview.error}</p>}
        {preview.result && <BuildView result={preview.result} />}
      </div>

      <div className="panel stack">
        <h3 className="section-title">5. Add to the game</h3>
        <div className="action-row">
          <div>
            <strong>Save spec to engine</strong>
            <p className="muted">
              Writes <code>{target ? `specs/${target}` : "specs/<kit>/<name>.json"}</code> in the engine folder. An existing file is only replaced after you confirm.
            </p>
          </div>
          <button className="primary" type="button" disabled={!spec || save.busy} onClick={() => void saveSpec(false)}>
            {save.busy ? "Saving..." : "Save spec"}
          </button>
        </div>
        {save.error && <p className="error-text">{save.error}</p>}
        {save.result && savedCurrent && (
          <p className="muted">
            Saved <code>specs/{save.result.path}</code>
            {save.result.overwritten ? " (overwritten)" : ""}.
          </p>
        )}

        <div className="action-row">
          <div>
            <strong>Build into design output</strong>
            <p className="muted">
              Builds the saved spec into the shared <code>Source/Design/Meshes</code> and its manifest, which the next art import (the "meshes" step) picks up. Replacing
              assets another spec built needs your confirmation.
            </p>
            {!savedCurrent && <p className="muted">Save the spec as it is in the editor first.</p>}
            {meta && !meta.outputAvailable && <p className="error-text">The design output folder is not available to this server (SGDE_ART_ROOT).</p>}
          </div>
          <button
            className="primary"
            type="button"
            disabled={!savedCurrent || output.busy || slowKind || meta?.outputAvailable === false}
            onClick={() => void buildOutput(false)}
          >
            {output.busy ? `Building... ${duration(output.elapsedSeconds)}` : "Build into design output"}
          </button>
        </div>
        {output.error && output.job?.error?.code !== "conflict" && <p className="error-text">{output.error}</p>}
        {output.job?.error?.code === "conflict" && !output.busy && <p className="muted">Not built: the existing assets were kept.</p>}
        {output.result && <BuildView result={output.result} />}

        <div className="action-row">
          <div>
            <strong>Request import into game</strong>
            {importEnabled ? (
              <p className="muted">
                Queues an import request; <code>{meta?.importRequests.helper}</code> runs the Unreal import (build_art.bat, meshes step) on Windows.
              </p>
            ) : (
              <p className="muted">{meta?.importRequests.reason ?? "Import requests are not enabled on this server."}</p>
            )}
          </div>
          <button className="secondary" type="button" disabled={!importEnabled || importing} onClick={() => void requestImport()}>
            {importing ? "Requesting..." : "Request import"}
          </button>
        </div>
        {importMessage && <p className="muted">{importMessage}</p>}
        {importError && <p className="error-text">{importError}</p>}
        {importEnabled && requests.length > 0 && (
          <table className="compact">
            <thead>
              <tr>
                <th>Request</th>
                <th>Status</th>
              </tr>
            </thead>
            <tbody>
              {requests.slice(0, 8).map((r) => (
                <tr key={r.id}>
                  <td>
                    <code>{r.id}</code>
                  </td>
                  <td>{r.status}</td>
                </tr>
              ))}
            </tbody>
          </table>
        )}
      </div>
    </div>
  );
}
