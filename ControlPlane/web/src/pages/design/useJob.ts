import { useEffect, useRef, useState } from "react";
import { api, ApiError, type JobDto } from "../../api";

export interface JobOutcome<T> {
  job: JobDto<T> | null;
  /** Set when the request that starts the job is refused (validation, 409 conflicts, 429...). */
  requestError: ApiError | null;
}

const sleep = (ms: number) => new Promise<void>((resolve) => setTimeout(resolve, ms));

/**
 * Starts a design job and polls GET /api/design/jobs/:id until it finishes. A new `run` (or
 * unmounting) stops polling the previous job; the job itself keeps running on the server.
 */
export function useJob<T>(pollMs = 1000) {
  const [job, setJob] = useState<JobDto<T> | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [now, setNow] = useState(() => Date.now());
  const generation = useRef(0);

  useEffect(
    () => () => {
      generation.current++;
    },
    [],
  );

  async function run(start: () => Promise<{ job: JobDto<T> }>): Promise<JobOutcome<T>> {
    const mine = ++generation.current;
    setError(null);
    setJob(null);
    try {
      let current = (await start()).job;
      while (mine === generation.current) {
        setJob(current);
        setNow(Date.now());
        if (current.status === "succeeded" || current.status === "failed") break;
        await sleep(pollMs);
        if (mine !== generation.current) break;
        current = (await api.design.job<T>(current.id)).job;
      }
      if (mine === generation.current && current.status === "failed") setError(current.error?.message ?? "The job failed");
      return { job: current, requestError: null };
    } catch (err) {
      const apiError = err instanceof ApiError ? err : new ApiError(0, "Request failed");
      if (mine === generation.current) setError(apiError.message);
      return { job: null, requestError: apiError };
    }
  }

  function reset(): void {
    generation.current++;
    setJob(null);
    setError(null);
  }

  const busy = job !== null && (job.status === "queued" || job.status === "running");
  const elapsedSeconds = job?.startedAt ? Math.max(0, Math.round(((job.finishedAt ? Date.parse(job.finishedAt) : now) - Date.parse(job.startedAt)) / 1000)) : 0;
  const result = job?.status === "succeeded" ? job.result : null;
  return { job, result, error, busy, elapsedSeconds, run, reset, setError };
}
