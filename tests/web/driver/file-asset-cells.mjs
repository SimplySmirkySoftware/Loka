import {startCatalogRow} from './component-preview-cells.mjs';
import assert from 'node:assert/strict';

async function picture(client, index) {
  return client.evaluate(`(async () => {
    const img = document.images[${index}];
    const src = img.getAttribute('src');
    if (src) await img.decode();
    const rect = img.getBoundingClientRect();
    return {src, natural: [img.naturalWidth, img.naturalHeight], size: [rect.width, rect.height]};
  })()`);
}

export async function runFileAssetCells(client, navigate) {
  for (const mode of ['app', 'preview']) {
    await navigate('file-assets.html?cell=' + mode);
    assert.equal(await client.evaluate('window.loadError ?? null'), null);
    assert.equal(await client.evaluate('fixture._fixture_packaged_text()'), 0, 'read-only packaged text');
    assert.equal(await client.evaluate('web.start()'), 0);
    assert.equal(await client.evaluate('document.images.length'), 7);
    // Rows 4 to 6 are document images: natural size, authored size, missing file.
    const sizes = [[3, 2], [5, 4], null, mode === 'preview' ? [7, 6] : null, [3, 2], [5, 4, 10, 8], null];
    for (const [index, expected] of sizes.entries()) {
      const {src, natural, size} = await picture(client, index);
      if (expected) assert.match(src, /^blob:/);
      else assert.equal(src, null);
      assert.deepEqual(natural, expected ? expected.slice(0, 2) : [0, 0]);
      assert.deepEqual(size, expected ? expected.slice(-2) : [0, 0]);
    }

    await client.evaluate('window.retained = document.images[0]');
    const click = i => client.evaluate(`web.click(+document.querySelectorAll('button')[${i}].dataset.lokaToken)`);
    assert.equal(await click(0), 0);
    const beforeMiss = await picture(client, 0);
    assert.deepEqual(beforeMiss.natural, [5, 4], 'successful retained replacement');
    assert.equal(await click(1), 0);
    assert.deepEqual(await picture(client, 0), beforeMiss);
    assert.equal(await client.evaluate('document.images[0] === retained'), true);
    await client.evaluate('web.dispose(); web.completed.then(() => true)');
    assert.deepEqual(client.errors, []);
    console.log(mode + ' file assets, retained replacement and read-only text passed');
  }
}

export async function runPackedPictureCells(client, navigate, rows) {
  if (!rows.length) {
    console.log('[skip] packed pictures require LOKA_WEB_PICTURE_FIXTURE');
    return;
  }
  assert.deepEqual(rows.map(row => Boolean(row.source)), [false, true],
    'packed application and preview in testing catalog');
  for (const row of rows) {
    await startCatalogRow(client, navigate, row);
    assert.equal(await client.evaluate('document.images.length'), 2, row.id);
    const listed = await picture(client, 0);
    assert.match(listed.src, /^blob:/);
    assert.deepEqual(listed.natural, [3, 2]);
    assert.deepEqual(listed.size, [3, 2]);
    const loose = await picture(client, 1);
    if (row.source) {
      assert.match(loose.src, /^blob:/);
      assert.deepEqual(loose.natural, [5, 4]);
      assert.deepEqual(loose.size, [5, 4]);
    } else {
      assert.deepEqual(loose, {src: null, natural: [0, 0], size: [0, 0]});
    }
    await client.evaluate('web.dispose(); web.completed.then(() => true)');
    assert.deepEqual(client.errors, []);
    console.log(row.id + ': document picture lookup passed');
  }
}
