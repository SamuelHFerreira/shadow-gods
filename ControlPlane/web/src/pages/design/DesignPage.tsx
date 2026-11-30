import { useEffect, useState } from "react";
import { api, ApiError, type DesignMeta, type UploadDto } from "../../api";
import LibraryPanel from "./LibraryPanel";
import ReferencePanel from "./ReferencePanel";
import SpecWorkbench from "./SpecWorkbench";

/**
 * Design Engine tab: try shadow-god-design-engine by hand. Upload a reference, see what the
 * engine measures and drafts from it, edit and preview-build the spec, then save it into the
 * engine, build it into the shared design output and request the Unreal import.
 */
export default function DesignPage() {
  const [meta, setMeta] = useState<DesignMeta | null>(null);
  const [metaError, setMetaError] = useState<string | null>(null);
  const [upload, setUpload] = useState<UploadDto | null>(null);
  const [specText, setSpecText] = useState("");
  const [saved, setSaved] = useState<{ path: string; text: string } | null>(null);
  const [libraryKey, setLibraryKey] = useState(0);

  useEffect(() => {
    api.design
      .meta()
      .then(setMeta)
      .catch((err) => setMetaError(err instanceof ApiError ? err.message : "Failed to reach the design engine"));
  }, []);

  function loadSpec(path: string, text: string) {
    setSpecText(text);
    setSaved({ path, text });
    window.scrollTo({ top: 0, behavior: "smooth" });
  }

  return (
    <div className="stack design-page">
      <div className="notice">
        Uploaded references are analysed for palette, proportions and silhouette only, and never copied into game assets. Drafts carry ratios and blueprint material
        families, not the reference's pixels; images showing the reference are for local review only.
      </div>
      {metaError && <p className="error-text">{metaError}</p>}
      {meta && !meta.engineAvailable && (
        <p className="error-text">{meta.engineMessage ?? "The design engine is not available to this server."} Uploads, analysis and builds are unavailable.</p>
      )}

      <ReferencePanel meta={meta} upload={upload} onSelectUpload={setUpload} />
      <SpecWorkbench
        meta={meta}
        upload={upload}
        specText={specText}
        onSpecText={setSpecText}
        saved={saved}
        onSaved={setSaved}
        onLibraryChanged={() => setLibraryKey((k) => k + 1)}
      />
      <LibraryPanel refreshKey={libraryKey} onLoadSpec={loadSpec} />
    </div>
  );
}
