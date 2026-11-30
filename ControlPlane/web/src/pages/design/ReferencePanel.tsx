import { useEffect, useRef, useState } from "react";
import { api, ApiError, type AnalyseResult, type DesignMeta, type ReferenceAnalysis, type Swatch, type UploadDto } from "../../api";
import { duration, greyForLightness, num, percent, safeApiUrl, safeHex } from "./designUtil";
import { useJob } from "./useJob";

const ACCEPTED_TYPES = ["image/png", "image/jpeg", "image/webp", "image/gif"];

function readAsBase64(file: File): Promise<string> {
  return new Promise((resolve, reject) => {
    const reader = new FileReader();
    reader.onerror = () => reject(new Error("The file could not be read"));
    reader.onload = () => {
      const text = typeof reader.result === "string" ? reader.result : "";
      resolve(text.slice(text.indexOf(",") + 1));
    };
    reader.readAsDataURL(file);
  });
}

function Swatches({ swatches }: { swatches: Swatch[] }) {
  return (
    <div className="swatches">
      {swatches.map((s, i) => {
        const hex = safeHex(s.hex);
        return (
          <div className="swatch" key={`${s.hex}-${i}`}>
            <div className="swatch-chip" style={{ background: hex ?? "transparent" }} />
            <code>{s.hex}</code>
            <span className="muted">{percent(s.share, 1)}</span>
          </div>
        );
      })}
    </div>
  );
}

function ValueBar({ value }: { value: ReferenceAnalysis["value"] }) {
  const peak = Math.max(...value.histogram, 0.0001);
  const marker = (l: number) => `${Math.max(0, Math.min(1, l)) * 100}%`;
  return (
    <div>
      <div className="value-bar" aria-label="Lightness histogram (OKLab L, dark to light)">
        {value.histogram.map((share, i) => (
          <div key={i} className="value-bin" title={`L ${(i / value.histogram.length).toFixed(2)}-${((i + 1) / value.histogram.length).toFixed(2)}: ${percent(share, 1)}`}>
            <div style={{ height: `${(share / peak) * 100}%`, background: greyForLightness((i + 0.5) / value.histogram.length) }} />
          </div>
        ))}
        <div className="value-marker" style={{ left: marker(value.p10) }} title="p10" />
        <div className="value-marker median" style={{ left: marker(value.median) }} title="median" />
        <div className="value-marker" style={{ left: marker(value.p90) }} title="p90" />
      </div>
      <p className="muted" style={{ margin: "0.3rem 0 0" }}>
        Key <strong>{value.key}</strong>, median L {num(value.median)} (p10 {num(value.p10)}, p90 {num(value.p90)}), near black {percent(value.near_black)}, near
        white {percent(value.near_white)}
      </p>
    </div>
  );
}

function AnalysisView({ result, upload }: { result: AnalyseResult; upload: UploadDto }) {
  const a = result.analysis;
  const sil = a.silhouette;
  const mask = safeApiUrl(result.maskUrl);
  const rows: Array<[string, string]> = [
    ["Height / width", num(sil.height_over_width)],
    ["Area of the frame", percent(sil.area_share)],
    ["Fill of its box", percent(sil.fill)],
    ["Elongation", num(sil.elongation)],
    ["Main axis", sil.main_axis_deg === undefined ? "-" : `${num(sil.main_axis_deg, 0)} deg`],
    ["Upper-half mass", percent(sil.upper_mass_share)],
    ["Separate parts", String(sil.subject_blobs ?? "-")],
    ["Touches the frame", sil.touches && sil.touches.length > 0 ? sil.touches.join(", ") : "no"],
  ];
  return (
    <div className="stack">
      <div className="image-pair">
        <figure>
          <img src={safeApiUrl(upload.imageUrl) ?? undefined} alt="Uploaded reference" />
          <figcaption className="muted">Reference ({upload.width} x {upload.height})</figcaption>
        </figure>
        {mask && (
          <figure>
            <img src={mask} alt="Subject mask" className="mask" />
            <figcaption className="muted">Subject mask ({sil.method})</figcaption>
          </figure>
        )}
      </div>

      <h4>Palette</h4>
      <Swatches swatches={a.palette} />
      {a.subject_palette && a.subject_palette.length > 0 && (
        <>
          <h4>Subject palette (inside the silhouette)</h4>
          <Swatches swatches={a.subject_palette} />
        </>
      )}

      <h4>Value key</h4>
      <ValueBar value={a.value} />

      <h4>Saturation and temperature</h4>
      <p className="muted" style={{ margin: 0 }}>
        {a.saturation.colourfulness}, chroma median {num(a.saturation.chroma_median, 3)} (p90 {num(a.saturation.chroma_p90, 3)}); warm {percent(a.temperature.warm_share)}, cool{" "}
        {percent(a.temperature.cool_share)}
        {a.temperature.dominant_hues.length > 0 && `; dominant hues ${a.temperature.dominant_hues.map((h) => `${h.name} ${percent(h.weight)}`).join(", ")}`}
      </p>

      <h4>
        Silhouette <span className={`badge reliability-${sil.reliability === "good" ? "good" : sil.reliability === "fair" ? "fair" : "poor"}`}>{sil.reliability}</span>{" "}
        <span className="muted">confidence {num(sil.confidence)}</span>
      </h4>
      <table className="compact">
        <tbody>
          {rows.map(([label, value]) => (
            <tr key={label}>
              <th>{label}</th>
              <td>{value}</td>
            </tr>
          ))}
        </tbody>
      </table>
      <p className="muted" style={{ margin: 0 }}>
        Ratios are measured on the subject mask; their confidence is the silhouette's. Per-field confidences appear in the draft below.
      </p>
    </div>
  );
}

interface Props {
  meta: DesignMeta | null;
  upload: UploadDto | null;
  onSelectUpload: (upload: UploadDto) => void;
}

export default function ReferencePanel({ meta, upload, onSelectUpload }: Props) {
  const [uploads, setUploads] = useState<UploadDto[]>([]);
  const [uploading, setUploading] = useState(false);
  const [uploadError, setUploadError] = useState<string | null>(null);
  const [dragOver, setDragOver] = useState(false);
  const fileInput = useRef<HTMLInputElement>(null);
  const analysis = useJob<AnalyseResult>();

  async function loadUploads() {
    try {
      setUploads((await api.design.listUploads()).uploads);
    } catch {
      // the list is a convenience; uploading still works
    }
  }

  useEffect(() => {
    void loadUploads();
  }, []);

  useEffect(() => {
    if (upload) void analysis.run(() => api.design.analyse(upload.id));
    else analysis.reset();
  }, [upload?.id]);

  async function handleFile(file: File | undefined) {
    if (!file) return;
    setUploadError(null);
    const maxBytes = meta?.limits.maxUploadBytes ?? 15 * 1024 * 1024;
    if (file.size > maxBytes) {
      setUploadError(`The image is larger than ${Math.round(maxBytes / (1024 * 1024))} MB.`);
      return;
    }
    if (file.type && !ACCEPTED_TYPES.includes(file.type)) {
      setUploadError("Only PNG, JPEG, WebP and GIF images are accepted.");
      return;
    }
    setUploading(true);
    try {
      const { upload: stored } = await api.design.upload(file.name, await readAsBase64(file));
      onSelectUpload(stored);
      await loadUploads();
    } catch (err) {
      setUploadError(err instanceof ApiError || err instanceof Error ? err.message : "Upload failed");
    } finally {
      setUploading(false);
      if (fileInput.current) fileInput.current.value = "";
    }
  }

  return (
    <div className="two-col">
      <div className="panel stack">
        <h3 className="section-title">1. Reference image</h3>
        <div
          className={`dropzone${dragOver ? " over" : ""}`}
          onDragOver={(e) => {
            e.preventDefault();
            setDragOver(true);
          }}
          onDragLeave={() => setDragOver(false)}
          onDrop={(e) => {
            e.preventDefault();
            setDragOver(false);
            void handleFile(e.dataTransfer.files[0]);
          }}
        >
          <p style={{ margin: "0 0 0.5rem" }}>Drop an image here, or</p>
          <button className="primary" type="button" disabled={uploading || meta?.engineAvailable === false} onClick={() => fileInput.current?.click()}>
            {uploading ? "Uploading..." : "Choose an image"}
          </button>
          <input
            ref={fileInput}
            type="file"
            accept={ACCEPTED_TYPES.join(",")}
            hidden
            onChange={(e) => void handleFile(e.target.files?.[0])}
          />
          <p className="muted" style={{ margin: "0.5rem 0 0" }}>
            PNG, JPEG, WebP or GIF; at most {Math.round((meta?.limits.maxUploadBytes ?? 15728640) / (1024 * 1024))} MB and {meta?.limits.maxImageSide ?? 8000} px per side.
          </p>
        </div>
        {uploadError && <p className="error-text">{uploadError}</p>}

        {uploads.length > 0 && (
          <>
            <h4>Recent uploads</h4>
            <div className="thumb-strip">
              {uploads.map((u) => (
                <button
                  key={u.id}
                  type="button"
                  className={`thumb${upload?.id === u.id ? " selected" : ""}`}
                  title={u.originalName || u.id}
                  onClick={() => onSelectUpload(u)}
                >
                  <img src={safeApiUrl(u.imageUrl) ?? undefined} alt={u.originalName || u.id} loading="lazy" />
                </button>
              ))}
            </div>
          </>
        )}
        {upload && (
          <p className="muted" style={{ margin: 0 }}>
            Selected: <strong>{upload.originalName || upload.id}</strong> ({upload.format}, {upload.width} x {upload.height}, {Math.round(upload.bytes / 1024)} KB)
          </p>
        )}
      </div>

      <div className="panel stack">
        <div className="toolbar" style={{ marginBottom: 0 }}>
          <h3 className="section-title">2. What the engine measures</h3>
          {upload && (
            <button className="secondary" type="button" disabled={analysis.busy} onClick={() => void analysis.run(() => api.design.analyse(upload.id))}>
              Analyse again
            </button>
          )}
        </div>
        {!upload && <p className="muted">Upload or pick an image to see its palette, value key and silhouette.</p>}
        {analysis.busy && <p className="muted">Analysing... {duration(analysis.elapsedSeconds)}</p>}
        {analysis.error && <p className="error-text">{analysis.error}</p>}
        {upload && analysis.result && analysis.result.uploadId === upload.id && <AnalysisView result={analysis.result} upload={upload} />}
      </div>
    </div>
  );
}
