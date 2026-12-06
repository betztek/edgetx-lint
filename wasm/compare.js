// Run the same backend commands on a reference backend (native, or the Node
// WebAssembly flavour) and on the browser flavour in headless Chromium, and
// compare exit code + stdout byte for byte. Exit 1 on any difference.
//
// usage: node wasm/compare.js WEB_DIR REF_EXE < cases
//   WEB_DIR  dist-wasm/web (backend .js/.wasm + index.html + backend.mjs),
//            served by this script on a local port
//   REF_EXE  reference backend executable; the browser loads the backend of
//            the same name from WEB_DIR
//   cases    one JSON array of backend arguments per line (wasm/cases.py);
//            arguments that are absolute paths of existing files are copied
//            into the page's in-memory file system under the same path
// Env: CHROME_CHANNEL=chrome uses the installed Google Chrome instead of
// Playwright's own Chromium (CI). See docs/WASM.md.
const { chromium } = require('playwright');
const { spawnSync } = require('child_process');
const fs = require('fs');
const http = require('http');
const path = require('path');

const [webDir, ref] = process.argv.slice(2);
if (!webDir || !ref) { console.error('usage: node wasm/compare.js WEB_DIR REF_EXE < cases'); process.exit(2); }
const name = path.basename(ref);
const cases = fs.readFileSync(0, 'utf8').trim().split('\n').map(JSON.parse);
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.wasm': 'application/wasm' };

const server = http.createServer((req, res) => {
  const root = path.resolve(webDir);
  const f = path.resolve(root, '.' + path.posix.normalize('/' + decodeURIComponent(req.url.split('?')[0])));
  if (!f.startsWith(root + path.sep)) { res.writeHead(403); return res.end(); }
  fs.readFile(f, (e, data) => {
    if (e) { res.writeHead(404); return res.end(); }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(f)] || 'application/octet-stream' });
    res.end(data);
  });
});

(async () => {
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  const url = `http://127.0.0.1:${server.address().port}/index.html`;
  const browser = await chromium.launch(process.env.CHROME_CHANNEL ? { channel: process.env.CHROME_CHANNEL } : {});
  const page = await browser.newPage();
  page.on('console', (m) => { if (m.type() === 'error') console.log('console:', m.text()); });
  await page.goto(url);
  await page.waitForFunction('window.ready');
  const t0 = Date.now();
  await page.evaluate(async (name) => { window.be = await loadBackend('./' + name + '.js'); }, name);
  console.log(`${name}: load + compile ${Date.now() - t0} ms`);
  let same = 0, diff = 0;
  for (const args of cases) {
    const files = {};
    for (const a of args) if (a.startsWith('/') && fs.existsSync(a)) files[a] = Array.from(fs.readFileSync(a));
    const n = spawnSync(ref, args, { encoding: 'utf8' });
    const w = await page.evaluate(async ([args, files]) => {
      const f = {}; for (const [k, v] of Object.entries(files)) f[k] = new Uint8Array(v);
      return await window.be.run(args, f);
    }, [args, files]);
    if (n.status === w.rc && n.stdout === w.stdout) same++;
    else {
      diff++;
      console.log(`DIFF rc ${n.status}/${w.rc}: ${args.join(' ')}\n  reference: ${n.stdout.slice(0, 200)}\n  browser:   ${w.stdout.slice(0, 200)}\n  browser stderr: ${w.stderr.slice(0, 300)}`);
    }
  }
  console.log(`${name}: ${same} identical, ${diff} different`);
  await browser.close();
  server.close();
  process.exit(diff ? 1 : 0);
})().catch((e) => { console.error(e); process.exit(2); });
