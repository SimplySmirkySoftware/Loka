import assert from 'node:assert/strict';
import {stat} from 'node:fs/promises';
import {join} from 'node:path';
import {buildOptionEnabled} from './build-option.mjs';

export async function fieldGuideEnabled(build) {
  const tree = await stat(build).catch(error => {
    if (error.code !== 'ENOENT') throw error;
    return null;
  });
  if (!tree || !await buildOptionEnabled(build, 'LOKA_FIELD_GUIDE')) {
    assert.notEqual(process.env.LOKA_REQUIRE_FIELD_GUIDE, '1',
      'LOKA_REQUIRE_FIELD_GUIDE=1 requires the web-documents build with LOKA_FIELD_GUIDE=ON');
    console.log('[skip] field guide requires the web-documents build with LOKA_FIELD_GUIDE=ON');
    return false;
  }
  for (const extension of ['js', 'wasm']) {
    const file = join(build, 'example/DocumentPage/LokaFieldGuideWeb.' + extension);
    assert.ok((await stat(file)).isFile(), 'Expected built field guide module at ' + file);
  }
  return true;
}

export async function runFieldGuideCells(client, navigate) {
  await navigate('field-guide.html');
  assert.equal(await client.evaluate('window.loadError ?? null'), null);
  assert.equal(await client.evaluate('web.start()'), 0, 'field guide start');
  const result = await client.evaluate(`(async () => {
    const scroll = document.querySelector('body > div[data-loka-token]').firstElementChild;
    const leaves = [...scroll.querySelectorAll('[data-loka-token]')];
    const heading = leaves.find(el => el.textContent === 'Field guide');
    const paragraph = leaves.find(el => el.textContent === 'Record the trail conditions.');
    const img = scroll.querySelector('img');
    let decoded = false;
    if (img?.getAttribute('src')?.startsWith('blob:')) {
      await img.decode();
      decoded = img.naturalWidth > 0 && img.naturalHeight > 0;
    }
    const before = scroll.scrollTop;
    scroll.scrollTop = scroll.scrollHeight;
    const box = paragraph?.getBoundingClientRect();
    const viewport = scroll.getBoundingClientRect();
    const top = viewport.top + scroll.clientTop, left = viewport.left + scroll.clientLeft;
    return {
      heading: !!heading && heading.checkVisibility(), decoded,
      scrolled: scroll.scrollTop > before,
      visible: !!box && box.width > 0 && box.height > 0 &&
        box.top >= Math.max(0, top) && box.bottom <= Math.min(innerHeight, top + scroll.clientHeight) + 1 &&
        box.left >= Math.max(0, left) && box.right <= Math.min(innerWidth, left + scroll.clientWidth) + 1
    };
  })()`);
  assert.ok(result.heading, 'field guide heading rendered');
  assert.ok(result.decoded, 'embedded map must decode to non-zero natural dimensions');
  assert.ok(result.scrolled, 'document scroll position advanced');
  assert.ok(result.visible, 'last paragraph within viewport at end of document');
  await client.evaluate('web.dispose(); web.completed.then(() => true)');
  assert.deepEqual(client.errors, []);
  console.log('field guide: heading, decoded map and last paragraph in viewport passed');
}
