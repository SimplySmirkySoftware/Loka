import assert from 'node:assert/strict';
import {basename} from 'node:path';

export async function runComponentPreviewCells(client, navigate, previews, wait) {
  for (const [id, selector, text] of [
    ['LokaTutorialPreview_Step1Node', 'span[data-loka-token]', 'Step 1'],
    ['LokaTutorialPreview_Step2Node', 'button', 'Increment'],
    ['LokaTutorialPreview_Step3Node', 'button', 'Toggle details'],
    ['LokaTutorialPreview_Step4Node', 'span[data-loka-token]', 'Step 4'],
    ['LokaTutorialPreview_Step5Node', 'span[data-loka-token]', 'Step 5'],
    ['LokaTutorialPreview_Step6Node', 'span[data-loka-token]', 'Step 6'],
    ['LokaMinePreview_MineCell', 'button', '.'],
  ]) {
    const row = previews.find(row => row.id === id);
    assert.ok(row, id);
    const named = await client.send('Page.addScriptToEvaluateOnNewDocument', {source:
      'window.lokaFixtureRow=' + JSON.stringify({js: basename(row.js), exportName: row.exportName})});
    await navigate('index.html');
    await client.send('Page.removeScriptToEvaluateOnNewDocument', {identifier: named.identifier});
    assert.equal(await client.evaluate('window.loadError ?? null'), null, id);
    assert.equal(await client.evaluate('web.start()'), 0, id);
    const element = `document.querySelector(${JSON.stringify(selector)})`;
    assert.equal(await client.evaluate(element + '.innerText'), text);
    assert.ok(await client.evaluate(element + '.checkVisibility()'));
    if (text === '.') {
      await client.evaluate(element + '.click()');
      await wait(element + '.innerText', '2');
    }
    await client.evaluate('web.dispose(); web.completed.then(() => true)');
    assert.deepEqual(client.errors, []);
    console.log(id + ': component preview passed');
  }
}
