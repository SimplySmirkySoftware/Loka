import assert from 'node:assert/strict';
import {stat} from 'node:fs/promises';
import {join} from 'node:path';
import {buildOptionEnabled} from './build-option.mjs';

export async function packedPictureFixtureEnabled(build) {
  if (!await buildOptionEnabled(build, 'LOKA_WEB_PICTURE_FIXTURE')) {
    assert.notEqual(process.env.LOKA_REQUIRE_PICTURE_FIXTURE, '1', 'LOKA_REQUIRE_PICTURE_FIXTURE=1 requires LOKA_WEB_PICTURE_FIXTURE=ON');
    return false;
  }
  for (const name of ['LokaPackedPictures', 'LokaPackedPreview_Pictures']) {
    const file = join(build, 'tests/web/PackedPictures', name + '.js');
    assert.ok((await stat(file)).isFile(), 'Expected built packed picture module at ' + file);
  }
  return true;
}
