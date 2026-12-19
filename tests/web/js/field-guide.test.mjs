import assert from 'node:assert/strict';
import {mkdir, mkdtemp, rm, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import test from 'node:test';
import {fieldGuideEnabled} from '../driver/field-guide-cells.mjs';

test('field guide prerequisites in optional and required runs', async t => {
  const root = await mkdtemp(join(tmpdir(), 'field-guide-'));
  t.after(() => rm(root, {recursive: true, force: true}));
  const build = join(root, 'web-documents');
  const cache = join(build, 'CMakeCache.txt');
  const dir = join(build, 'example/DocumentPage');
  const module = join(dir, 'LokaFieldGuideWeb');
  const log = t.mock.method(console, 'log', () => {});

  async function check(missing) {
    log.mock.resetCalls();
    delete process.env.LOKA_REQUIRE_FIELD_GUIDE;
    assert.equal(await fieldGuideEnabled(build), !missing);
    const messages = log.mock.calls.map(call => call.arguments[0]);
    process.env.LOKA_REQUIRE_FIELD_GUIDE = '1';
    if (missing) {
      assert.equal(messages.length, 1);
      assert.ok(messages[0].startsWith('[skip] field guide: '));
      const reason = messages[0].slice('[skip] field guide: '.length);
      assert.ok(reason.includes(missing), reason);
      await assert.rejects(fieldGuideEnabled(build), error => error.message.includes(reason));
    } else {
      assert.deepEqual(messages, []);
      assert.equal(await fieldGuideEnabled(build), true);
    }
    assert.equal(log.mock.callCount(), messages.length);
  }

  await check(build);
  await mkdir(build);
  await check(cache);
  await writeFile(cache, '');
  await check('LOKA_FIELD_GUIDE');
  await writeFile(cache, 'LOKA_FIELD_GUIDE:BOOL=OFF\n');
  await check('LOKA_FIELD_GUIDE');
  await writeFile(cache, 'LOKA_FIELD_GUIDE:BOOL=ON\n');
  await check(module + '.js');
  await mkdir(dir, {recursive: true});
  await writeFile(module + '.js', '');
  await check(module + '.wasm');
  await writeFile(module + '.wasm', '');
  await check();
});
