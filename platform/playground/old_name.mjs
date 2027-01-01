// Copies what the playground saved under the project's old name, wasmicc, once. Remove it when no visitor needs it any more.
const DONE = "wasmcc-old-data-copied";

async function copyFolder(from, to) {
    for await (const [name, handle] of from.entries()) {
        if (handle.kind === "directory") {
            await copyFolder(handle, await to.getDirectoryHandle(name, { create: true }));
        } else {
            const out = await (await to.getFileHandle(name, { create: true })).createWritable();
            await out.write(await handle.getFile());
            await out.close();
        }
    }
}

async function copyOldData() {
    const root = await navigator.storage?.getDirectory?.();
    for (const suffix of root ? ["_project", "_project_cpp"] : []) {
        const old = await root.getDirectoryHandle(`wasmicc${suffix}`).catch((e) => { if (e.name === "NotFoundError") return null; throw e; });
        if (old) await copyFolder(old, await root.getDirectoryHandle(`wasmcc${suffix}`, { create: true }));
    }
    for (const key of Object.keys(localStorage)) {
        if (!/^wasmicc(-playground$|-theme$|_kv:)/.test(key)) continue;
        const now = key.replace("wasmicc", "wasmcc");
        if (localStorage.getItem(now) === null) localStorage.setItem(now, localStorage.getItem(key));
    }
    localStorage.setItem(DONE, "1");
}

let isDone = true;
try { isDone = localStorage.getItem(DONE) !== null; } catch { /* storage blocked: nothing was saved */ }
if (!isDone) await copyOldData().catch((e) => console.error("wasmcc: the projects saved under the old name could not be copied:", e));
