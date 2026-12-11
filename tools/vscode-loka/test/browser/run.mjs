// Exercise the production document against modules from the supplied Web build.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {readFile} from 'node:fs/promises';
import {createServer} from 'node:http';
import {extname, isAbsolute, join} from 'node:path';
import {decodeCatalog} from '../../src/catalog.ts';
import {renderPreviewHtml} from '../../src/previewHtml.ts';
import {buildFileMap, modulePath, withBrowser} from './chromium.mjs';

const build = process.argv[2] || process.env.LOKA_WEB_BUILD;
if (!build) {
  if (process.env.LOKA_REQUIRE_SHELL_BROWSER === '1') throw new Error('Shell browser requires LOKA_WEB_BUILD');
  console.log('[skip] shell browser: no Web build supplied');
  process.exit(0);
}
assert.ok(isAbsolute(build), 'Supply an absolute Web build directory');
const chromium = process.env.CHROMIUM || ['chromium', 'chromium-browser', 'google-chrome']
  .find(name => spawnSync('which', [name], {stdio:'ignore'}).status === 0);
if (!chromium) {
  if (process.env.LOKA_REQUIRE_CHROMIUM === '1') throw new Error('Shell browser requires Chromium');
  console.log('[skip] shell browser: no chromium');
  process.exit(0);
}

async function readApps(root, version) {
  const catalog = decodeCatalog(await readFile(join(root, 'loka-web-apps.json'), 'utf8'));
  assert.equal(catalog.kind, 'catalog', root);
  assert.equal(catalog.version, version);
  return catalog.apps;
}
const apps = await readApps(build, 1);
const component = 'LokaTutorialPreview_Step3Node';
const files = await buildFileMap(apps, build);
const stage = process.env.LOKA_OUTSIDE_APP_STAGE;
const outsideApps = stage ? await readApps(stage, 2) : [];
const outsideFiles = stage ? await buildFileMap(outsideApps, stage) : new Map();

function shellPage(cell) {
  const id = cell === component ? component : cell === 'mine' ? 'LokaMineWeb' : 'LokaHelloWeb';
  const app = apps.find(row => row.id === id);
  assert.ok(app, id);
  if (id === component) assert.ok(app.source, id);
  let html = renderPreviewHtml({kind:'module', id:'preview-document', nonce:'preview-nonce',
    cspSource:"'self'", skin:'web', exportName:app.exportName, source:app.source,
    jsUri:cell === 'script-fail' ? '/missing-preview.js' : modulePath(app.js),
    wasmUri:cell === 'wasm-fail' ? '/missing-preview.wasm' : modulePath(app.js.slice(0,-3) + '.wasm')});
  if (cell?.startsWith('nonce-')) {
    let index = 0;
    html = html.replace(/<script nonce="preview-nonce"/g, match =>
      index++ === Number(cell.slice(6)) ? '<script' : match);
  }
  if (cell === 'wasm-csp') html = html.replace(' &#39;wasm-unsafe-eval&#39;', '');
  return html;
}

function observedScript(data, factoryName) {
  // Twin of the resource-count probe in tests/web/driver/run.mjs.
  const api = /Module\[['"]web['"]\]\s*=/g;
  assert.equal([...data.matchAll(api)].length, 1, 'one module API assignment');
  return data.replace(api, match => "Module['resourceCount']=()=>WebDOM.resources.size;\n" + match) + `
    { const factory = ${factoryName};
      ${factoryName} = options => {
        const cell = new URL(location.href).searchParams.get('cell');
        if (cell === 'throw') throw new Error('driver factory throw');
        return factory(options).then(async module => {
          window.observedModule = module;
          window.startCalls = 0;
          const start = module.web.start;
          module.web.start = () => { ++window.startCalls; return start(); };
          module.web.completed.then(() => { window.railSettled = true; });
          if (cell === 'pending') await new Promise(resolve => setTimeout(resolve, 100));
          return module;
        });
      };
    }`;
}

const pages = new Map();
for (const app of outsideApps) {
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

// Twin of the loopback static server in tests/web/driver/run.mjs.
const observed = new Map(apps.filter(app => ['LokaHelloWeb','LokaMineWeb'].includes(app.id))
  .map(app => [modulePath(app.js), app.exportName]));
const server = createServer(async (req, res) => {
  try {
    const {pathname, searchParams} = new URL(req.url, 'http://localhost');
    if (pathname === '/preview.html' || pages.has(pathname)) {
      const html = pages.get(pathname) ?? shellPage(searchParams.get('cell'));
      res.writeHead(200, {'Content-Type':'text/html'});
      res.end(html);
      return;
    }
    const file = files.get(pathname) ?? outsideFiles.get(pathname);
    if (!file) {
      if (pathname === '/missing-preview.js') await new Promise(resolve => setTimeout(resolve, 100));
      res.writeHead(404); res.end(); return;
    }
    const data = observed.has(pathname)
      ? observedScript(await readFile(file, 'utf8'), observed.get(pathname))
      : await readFile(file);
    res.writeHead(200, {'Content-Type':extname(file) === '.js' ? 'application/javascript' : 'application/wasm'});
    res.end(data);
  } catch (error) {
    console.error(error);
    res.writeHead(500); res.end();
  }
});

async function runCells(client) {
  const injection = await client.send('Page.addScriptToEvaluateOnNewDocument', {source: `
    window.messages = [];
    window.railSettled = false;
    window.acquireVsCodeApi = () => {
      const cell = new URL(location.href).searchParams.get('cell');
      if(['pending','script-fail','throw'].includes(cell)) queueMicrotask(() =>
        dispatchEvent(new MessageEvent('message', {data:{id:'preview-document',type:'dispose'}})));
      return {postMessage: message => messages.push({...message, settled:railSettled})};
    };
  `});
  async function previewWait(expression, expected = true) {
    for(let i=0; i<100; ++i) {
      if(await client.evaluate(expression) === expected) return;
      await new Promise(resolve => setTimeout(resolve, 20));
    }
    assert.equal(await client.evaluate(expression), expected, expression);
  }
  const disposePreview = () => client.evaluate(`dispatchEvent(new MessageEvent('message',
    {data:{id:'preview-document',type:'dispose'}}))`);
  for(const cell of ['normal','mine','pending','wasm-fail','script-fail','throw',
      'nonce-0','nonce-1','nonce-2','wasm-csp']) {
    client.errors.length = 0;
    await client.send('Page.navigate', {url:'http://127.0.0.1:'+server.address().port+'/preview.html?cell='+cell});
    await previewWait(`location.search === '?cell=${cell}' && Array.isArray(window.messages)`);
    if(cell.startsWith('nonce-') || cell === 'wasm-csp') {
      await new Promise(resolve => setTimeout(resolve, 1000));
      assert.equal(await client.evaluate(`messages.filter(m=>m.type==='started').length`), 0);
    } else if(['wasm-fail','script-fail','throw'].includes(cell)) {
      await previewWait(`messages.some(m=>m.type==='error')`);
      if(cell === 'wasm-fail') await disposePreview();
      await previewWait(`messages.filter(m=>m.type==='absent').length === 1`);
      await disposePreview();
      assert.equal(await client.evaluate(`messages.filter(m=>m.type==='absent').length`), 1);
      assert.equal(await client.evaluate(`messages.filter(m=>m.type==='completed').length`), 0);
    } else {
      if(cell === 'normal' || cell === 'mine') {
        await previewWait(`messages.some(m=>m.type==='started' && m.status===0)`);
        assert.equal(await client.evaluate(`messages.filter(m=>m.type==='completed').length`), 0);
        assert.equal(await client.evaluate('railSettled'), false);
        if(cell === 'mine') {
          assert.equal(await client.evaluate("document.querySelectorAll('button').length"), 65);
          assert.equal(await client.evaluate('observedModule.resourceCount() > 0'), true);
          await client.evaluate("[...document.querySelectorAll('button')].find(e=>e.textContent==='New Game').click()");
          assert.equal(await client.evaluate("document.querySelectorAll('button').length"), 65);
        } else {
          assert.equal(await client.evaluate("document.body.textContent.includes('clicks: 0')"), true);
          await client.evaluate("[...document.querySelectorAll('button')].find(e=>e.textContent==='Probe Button').click()");
          await previewWait("document.body.textContent.includes('clicks: 1')");
        }
        await disposePreview();
      }
      await previewWait(`messages.filter(m=>m.type==='completed').length === 1`);
      assert.equal(await client.evaluate('startCalls'), ['normal', 'mine'].includes(cell) ? 1 : 0);
      assert.equal(await client.evaluate('observedModule.resourceCount()'), 0);
      assert.deepEqual(client.errors, [], 'preview shell runtime errors');
      assert.equal(await client.evaluate(`messages.filter(m=>m.type==='completed' && !m.settled).length`), 0);
      await disposePreview();
      assert.equal(await client.evaluate(`messages.filter(m=>m.type==='completed').length`), 1);
    }
    console.log('preview shell '+cell+': passed');
  }
  client.errors.length = 0;
  const origin = 'http://127.0.0.1:' + server.address().port;
  await client.send('Page.navigate', {url:origin + '/preview.html?cell=' + component});
  await previewWait(`location.search === '?cell=${component}' && window.messages?.some(m=>m.type==='started' && m.status===0)`);
  assert.equal(await client.evaluate("document.querySelector('button').innerText"), 'Toggle details');
  assert.ok(await client.evaluate("document.querySelector('button').checkVisibility()"));
  await disposePreview();
  await previewWait("messages.some(m=>m.type==='completed')");
  assert.deepEqual(client.errors, []);
  console.log('preview shell ' + component + ': passed');

  await client.send('Page.removeScriptToEvaluateOnNewDocument', {identifier:injection.identifier});
  if (!stage) console.log('[skip] outside shell cells: no LOKA_OUTSIDE_APP_STAGE');
  else for (const [target, expected] of [['OutsideWeb', 'Outside app'], ['OutsidePreview_Picture', '4x4']]) {
    const path = '/' + target + '.html';
    await client.send('Page.navigate', {url:origin + path});
    await previewWait(`location.pathname === '${path}' && document.body?.dataset.observed`, expected);
    console.log('[pass] ' + target + ' displayed ' + expected);
  }
}

try {
  await new Promise((resolve, reject) => {
    server.once('error', reject);
    server.listen(0, '127.0.0.1', resolve);
  });
  await withBrowser(chromium, runCells);
} finally {
  server.closeAllConnections();
  await new Promise(resolve => server.close(resolve));
}
