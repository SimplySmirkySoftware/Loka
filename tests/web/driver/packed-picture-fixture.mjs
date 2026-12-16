import assert from 'node:assert/strict';
import {readFile, stat} from 'node:fs/promises';
import {join} from 'node:path';

export async function packedPictureFixtureEnabled(build) {
  const cache = await readFile(join(build, 'CMakeCache.txt'), 'utf8');
  const option = /^LOKA_WEB_PICTURE_FIXTURE:BOOL=(.*)$/m.exec(cache);
  assert.ok(option, 'Missing LOKA_WEB_PICTURE_FIXTURE in testing build cache');
  // CMake BOOL cache entries preserve the spelling supplied on the command line.
  const disabled = /^(?:0|OFF|NO|FALSE|N|IGNORE|NOTFOUND)?$/i.test(option[1]) || option[1].endsWith('-NOTFOUND');
  if (disabled) {
    assert.notEqual(process.env.LOKA_REQUIRE_PICTURE_FIXTURE, '1', 'LOKA_REQUIRE_PICTURE_FIXTURE=1 requires LOKA_WEB_PICTURE_FIXTURE=ON');
    return false;
  }
  for (const name of ['LokaPackedPictures', 'LokaPackedPreview_Pictures']) {
    const file = join(build, 'tests/web/PackedPictures', name + '.js');
    assert.ok((await stat(file)).isFile(), 'Expected built packed picture module at ' + file);
  }
  return true;
}
