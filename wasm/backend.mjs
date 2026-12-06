// Run an edgetx-lint backend (WebAssembly, LINT_WASM_ENV=web) in a browser or
// worker. Experimental, see docs/WASM.md.
//
//   import { loadBackend } from './backend.mjs';
//   const be = await loadBackend('./edgetx-lint-tx16s-v2.12.5.js');
//   const r = await be.run(['describe', '/sd/RADIO/radio.yml', '/sd/MODELS/model01.yml'],
//                          { '/sd/RADIO/radio.yml': bytes, '/sd/MODELS/model01.yml': bytes });
//   // r = { rc, stdout, stderr }
//
// Each run gets a fresh instance (the C++ side keeps global state and exits),
// sharing one compiled WebAssembly.Module, so only the first run compiles.

export async function loadBackend(jsUrl) {
  const factory = (await import(jsUrl)).default;
  const wasmUrl = new URL(jsUrl.replace(/\.js$/, '.wasm'), import.meta.url);
  const module = await WebAssembly.compileStreaming(fetch(wasmUrl));

  async function run(args, files = {}) {
    const out = [], err = [];
    let rc = null;
    const inst = await factory({
      print: (s) => out.push(s),
      printErr: (s) => err.push(s),
      onExit: (code) => { rc = code; },
      instantiateWasm(imports, done) {
        WebAssembly.instantiate(module, imports).then((i) => done(i, module));
        return {};
      },
    });
    for (const [path, data] of Object.entries(files)) {
      inst.FS.mkdirTree(path.slice(0, path.lastIndexOf('/')) || '/');
      inst.FS.writeFile(path, data);
    }
    try {
      const r = inst.callMain(args);
      if (rc === null && typeof r === 'number') rc = r;
    } catch (e) {
      if (e && e.name === 'ExitStatus') rc = e.status;
      else { err.push(String(e && e.stack || e)); rc = 2; }
    }
    const text = (a) => (a.length ? a.join('\n') + '\n' : '');
    return { rc, stdout: text(out), stderr: text(err) };
  }
  return { run };
}
