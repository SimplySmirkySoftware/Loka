import assert from 'node:assert/strict';
import {stat} from 'node:fs/promises';
import {join} from 'node:path';
import {buildOptionEnabled} from './build-option.mjs';

async function missingFieldGuidePrerequisite(build) {
  try {
    await stat(build);
    if (!await buildOptionEnabled(build, 'LOKA_FIELD_GUIDE', {allowMissing: true})) {
      return 'expected LOKA_FIELD_GUIDE=ON in ' + join(build, 'CMakeCache.txt');
    }
    for (const extension of ['js', 'wasm']) {
      const file = join(build, 'example/DocumentPage/LokaFieldGuideWeb.' + extension);
      if (!(await stat(file)).isFile()) return 'expected module file at ' + file;
    }
  } catch (error) {
    if (error.code !== 'ENOENT') throw error;
    return 'missing ' + error.path;
  }
  return null;
}

export async function fieldGuideEnabled(build) {
  const missing = await missingFieldGuidePrerequisite(build);
  if (!missing) return true;
  if (process.env.LOKA_REQUIRE_FIELD_GUIDE === '1') throw new Error('field guide: ' + missing);
  console.log('[skip] field guide: ' + missing);
  return false;
}

export async function runFieldGuideCells(client, navigate) {
  await navigate('field-guide.html');
  assert.equal(await client.evaluate('window.loadError ?? null'), null);
  // Remove the loose asset so only the packed map can satisfy the picture lookup.
  await client.evaluate("fixture.FS_unlink('/app/map.png')");
  const absent = await client.evaluate(`(() => {
    try { fixture.FS_unlink('/app/map.png'); }
    catch (error) {
      if (error.errno === 44) return true; // Emscripten ENOENT
      throw error;
    }
    return false;
  })()`);
  assert.ok(absent, 'loose map removed before startup');
  assert.equal(await client.evaluate('web.start()'), 0, 'field guide start');
  const result = await client.evaluate(`(async () => {
    const scroll = document.querySelector('body > div[data-loka-token]').firstElementChild;
    const leaves = [...scroll.querySelectorAll('[data-loka-token]')];
    const heading = leaves.find(el => el.textContent === 'Field guide');
    const paragraph = [...scroll.querySelectorAll('*')].findLast(
      el => el.textContent === 'Record the trail conditions.');
    const img = scroll.querySelector('img');
    let dimensions = null;
    if (img?.getAttribute('src')?.startsWith('blob:')) {
      await img.decode();
      dimensions = [img.naturalWidth, img.naturalHeight];
    }
    const before = scroll.scrollTop;
    const below = paragraph?.getBoundingClientRect().bottom >
      scroll.getBoundingClientRect().top + scroll.clientTop + scroll.clientHeight;
    scroll.scrollTop = scroll.scrollHeight;
    const box = paragraph?.getBoundingClientRect();
    const viewport = scroll.getBoundingClientRect();
    const top = viewport.top + scroll.clientTop, left = viewport.left + scroll.clientLeft;
    return {
      heading: !!heading && heading.checkVisibility(), dimensions, below,
      scrolled: scroll.scrollTop > before,
      atEnd: Math.abs(scroll.scrollTop - (scroll.scrollHeight - scroll.clientHeight)) <= 1,
      visible: !!box && box.width > 0 && box.height > 0 &&
        box.top >= Math.max(0, top) && box.bottom <= Math.min(innerHeight, top + scroll.clientHeight) + 1 &&
        box.left >= Math.max(0, left) && box.right <= Math.min(innerWidth, left + scroll.clientWidth) + 1
    };
  })()`);
  assert.ok(result.heading, 'field guide heading rendered');
  assert.deepEqual(result.dimensions, [480, 320], 'decoded packed map dimensions');
  assert.ok(result.below, 'last paragraph initially extends below the scroll viewport');
  assert.ok(result.scrolled, 'document scroll position advanced');
  assert.ok(result.atEnd, 'document scrolled to within one pixel of its end');
  assert.ok(result.visible, 'last paragraph within viewport at end of document');
  await client.evaluate('web.dispose(); web.completed.then(() => true)');
  assert.deepEqual(client.errors, []);
  console.log('field guide: heading, decoded map and last paragraph in viewport passed');
}
