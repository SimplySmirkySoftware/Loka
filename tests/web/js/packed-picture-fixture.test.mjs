import assert from 'node:assert/strict';
import {mkdtemp, mkdir, rm, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {packedPictureFixtureEnabled} from '../driver/packed-picture-fixture.mjs';

const build = await mkdtemp(join(tmpdir(), 'packed-pictures-'));
try {
  const dir = join(build, 'tests/web/PackedPictures');
  await mkdir(dir, {recursive: true});
  const setOption = value => writeFile(join(build, 'CMakeCache.txt'), 'LOKA_WEB_PICTURE_FIXTURE:BOOL=' + value + '\n');
  const app = join(dir, 'LokaPackedPictures.js');
  const preview = join(dir, 'LokaPackedPreview_Pictures.js');
  await setOption('ON');
  await assert.rejects(packedPictureFixtureEnabled(build), /LokaPackedPictures\.js/);
  await writeFile(app, '');
  await assert.rejects(packedPictureFixtureEnabled(build), /LokaPackedPreview_Pictures\.js/);
  await writeFile(preview, '');
  assert.equal(await packedPictureFixtureEnabled(build), true);
  await setOption('OFF');
  delete process.env.LOKA_REQUIRE_PICTURE_FIXTURE;
  assert.equal(await packedPictureFixtureEnabled(build), false, 'ignore stale modules');
  process.env.LOKA_REQUIRE_PICTURE_FIXTURE = '1';
  await assert.rejects(packedPictureFixtureEnabled(build), /LOKA_REQUIRE_PICTURE_FIXTURE/);
  await setOption('ON');
  await rm(app);
  await assert.rejects(packedPictureFixtureEnabled(build), /LokaPackedPictures\.js/);
} finally {
  await rm(build, {recursive: true, force: true});
}
