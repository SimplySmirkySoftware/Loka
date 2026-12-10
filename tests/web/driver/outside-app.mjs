// Run against the catalog and modules staged by WebOutsideAppTest.sh.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtemp, readFile, rm} from 'node:fs/promises';
import {createServer} from 'node:http';
import {tmpdir} from 'node:os';
import {extname, join} from 'node:path';
import {decodeCatalog} from '../../../tools/vscode-loka/src/catalog.ts';
import {renderPreviewHtml} from '../../../tools/vscode-loka/src/previewHtml.ts';
import {buildFileMap, runBrowser} from './capture.mjs';

const chromium = process.env.CHROMIUM || ['chromium', 'chromium-browser', 'google-chrome']
  .find(name => spawnSync('which', [name], {stdio: 'ignore'}).status === 0);
if (!chromium) {
  if (process.env.LOKA_REQUIRE_CHROMIUM === '1') throw new Error('Outside app driver requires Chromium');
  console.log('[skip] outside app driver: no chromium');
  process.exit(0);
}
const build = process.argv[2];
if (!build) throw new Error('Usage: node tests/web/driver/outside-app.mjs <staged build>');
const catalog = decodeCatalog(await readFile(join(build, 'loka-web-apps.json'), 'utf8'));
assert.equal(catalog.kind, 'catalog');
assert.equal(catalog.version, 2);
const files = await buildFileMap(catalog.apps, build);
const pages = new Map();
for (const app of catalog.apps) {
  const html = renderPreviewHtml({kind: 'module', id: app.id, nonce: 'outside', cspSource: "'self'",
    skin: 'web', exportName: app.exportName, source: app.source, jsUri: app.js,
    wasmUri: app.js.slice(0, -3) + '.wasm'});
  // Observe the mounted DOM at the shell's real start notification.
  const observe = app.source
    ? `const img = document.querySelector('img');
       await img.decode();
       const box = img.getBoundingClientRect();
       if (img.checkVisibility({visibilityProperty: true, opacityProperty: true}) && box.width > 0 && box.height > 0)
         document.body.dataset.observed = img.naturalWidth + 'x' + img.naturalHeight;`
    : `const pane = document.querySelector('body > div[data-loka-token]');
       if (pane.checkVisibility({visibilityProperty: true, opacityProperty: true})) document.body.dataset.observed = pane.innerText.trim();`;
  const host = `<script nonce="outside">
    window.acquireVsCodeApi = () => ({async postMessage(message) {
      if (message.type === 'started' && message.status === 0) { ${observe} }
    }});
  </script>`;
  pages.set('/' + app.id + '.html', html.replace('<body>', '<body>' + host));
}
const server = createServer(async (req, res) => {
  const path = new URL(req.url, 'http://localhost').pathname;
  try {
    const file = files.get(path);
    if (file) {
      const data = await readFile(file);
      res.setHeader('Content-Type', extname(file) === '.js' ? 'application/javascript' : 'application/wasm');
      res.end(data);
    } else if (pages.has(path)) {
      res.setHeader('Content-Type', 'text/html');
      res.end(pages.get(path));
    } else { res.writeHead(404); res.end(); }
  } catch { res.writeHead(500); res.end(); }
});

const profile = await mkdtemp(join(tmpdir(), 'loka-outside-chrome-'));
try {
  await new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(0, '127.0.0.1', resolve);
  });
  for (const [target, expected] of [['OutsideWeb', 'Outside app'], ['OutsidePreview_Picture', '4x4']]) {
    const url = 'http://127.0.0.1:' + server.address().port + '/' + target + '.html';
    const dom = await runBrowser(chromium, ['--headless', '--no-sandbox', '--disable-gpu',
      '--user-data-dir=' + profile, '--virtual-time-budget=5000', '--dump-dom', url], new AbortController().signal);
    assert.equal(dom.match(/<body\b[^>]*\bdata-observed="([^"]*)"/)?.[1], expected, target);
    console.log('[pass] ' + target + ' displayed ' + expected);
  }
} finally {
  server.closeAllConnections();
  await new Promise(resolve => server.close(resolve));
  await rm(profile, {recursive: true, force: true, maxRetries: 3});
}
