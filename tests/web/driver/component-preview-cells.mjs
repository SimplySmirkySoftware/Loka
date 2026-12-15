import assert from 'node:assert/strict';
import {basename} from 'node:path';

export async function startCatalogRow(client, navigate, row) {
  const named = await client.send('Page.addScriptToEvaluateOnNewDocument', {source:
    'window.lokaFixtureRow=' + JSON.stringify({js: basename(row.js), exportName: row.exportName})});
  await navigate('index.html');
  await client.send('Page.removeScriptToEvaluateOnNewDocument', {identifier: named.identifier});
  assert.equal(await client.evaluate('window.loadError ?? null'), null, row.id);
  assert.equal(await client.evaluate('web.start()'), 0, row.id);
}

export async function runComponentPreviewCells(client, navigate, previews, wait) {
  for (const [id, text] of [
    ['LokaTutorialPreview_Step3Node', 'Toggle details'],
    ['LokaMinePreview_MineCell', '.'],
  ]) {
    const row = previews.find(row => row.id === id);
    assert.ok(row, id);
    await startCatalogRow(client, navigate, row);
    const button = "document.querySelector('button')";
    assert.equal(await client.evaluate(button + '.innerText'), text);
    assert.ok(await client.evaluate(button + '.checkVisibility()'));
    if (text === '.') {
      await client.evaluate(button + '.click()');
      await wait(button + '.innerText', '2');
    }
    await client.evaluate('web.dispose(); web.completed.then(() => true)');
    assert.deepEqual(client.errors, []);
    console.log(id + ': component preview passed');
  }
}
