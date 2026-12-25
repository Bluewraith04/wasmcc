// Shared helpers for running many test programs at once.
import os from "node:os";
import { spawn } from "node:child_process";

/** Programs to run at once when each one may start zig cc: half the CPUs, at most 6. */
export const COMPILE_JOBS = Math.max(2, Math.min(6, Math.floor(os.cpus().length / 2)));

/** Runs a command asynchronously and resolves with status/stdout/stderr. */
export function run(cmd, args, opts = {}) {
    return new Promise((resolve) => {
        const p = spawn(cmd, args, { ...opts, windowsHide: true });
        let stdout = "";
        let stderr = "";
        p.stdout.on("data", (d) => { stdout += d; });
        p.stderr.on("data", (d) => { stderr += d; });
        p.on("close", (status) => resolve({ status, stdout, stderr }));
        p.on("error", (err) => resolve({ status: -1, stdout, stderr: String(err) }));
    });
}

/** Maps items through an async fn with bounded concurrency; results keep the input order. */
export async function pool(items, limit, fn) {
    const results = new Array(items.length);
    let next = 0;
    const workers = Array.from({ length: Math.min(limit, items.length) }, async () => {
        while (next < items.length) {
            const i = next++;
            results[i] = await fn(items[i], i);
        }
    });
    await Promise.all(workers);
    return results;
}
