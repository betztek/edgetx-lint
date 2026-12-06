// Run the same commands on a native backend and on the WebAssembly backend in
// headless Chromium, and compare exit code + stdout byte for byte.
// usage: node wasm/compare-native.js URL NATIVE_EXE < cases
//   URL     wasm/index.html served over http, next to the web build's .js/.wasm
//   cases   one JSON array of backend arguments per line; arguments that are
//           absolute paths of existing files are copied into the page's
//           in-memory file system under the same path. See docs/WASM.md.
const { chromium } = require('playwright');
const { spawnSync } = require('child_process');
const fs = require('fs');
const [url, nat] = process.argv.slice(2);
const cases = fs.readFileSync(0, 'utf8').trim().split('\n').map(JSON.parse);
(async () => {
  const browser = await chromium.launch();
  const page = await browser.newPage();
  page.on('console', (m) => { if (m.type() === 'error') console.log('console:', m.text()); });
  await page.goto(url);
  await page.waitForFunction('window.ready');
  const t0 = Date.now();
  await page.evaluate(async (name) => { window.be = await loadBackend('./' + name + '.js'); }, require('path').basename(nat));
  console.log(`load+compile ${Date.now() - t0} ms`);
  let same = 0, diff = 0;
  for (const args of cases) {
    const files = {};
    for (const a of args) if (a.startsWith('/') && fs.existsSync(a)) files[a] = Array.from(fs.readFileSync(a));
    const n = spawnSync(nat, args, { encoding: 'utf8' });
    const t = Date.now();
    const w = await page.evaluate(async ([args, files]) => {
      const f = {}; for (const [k, v] of Object.entries(files)) f[k] = new Uint8Array(v);
      return await window.be.run(args, f);
    }, [args, files]);
    const ms = Date.now() - t;
    if (n.status === w.rc && n.stdout === w.stdout) same++;
    else { diff++; console.log(`DIFF rc ${n.status}/${w.rc} ${args.join(' ')}\n  native: ${n.stdout.slice(0, 200)}\n  wasm: ${w.stdout.slice(0, 200)}\n  wasm stderr: ${w.stderr.slice(0, 300)}`); }
    if (args[0] !== 'check' && args[0] !== 'roundtrip') console.log(`${args[0]} ${ms} ms`);
  }
  console.log(`same=${same} diff=${diff}`);
  await browser.close();
})().catch((e) => { console.error(e); process.exit(1); });
