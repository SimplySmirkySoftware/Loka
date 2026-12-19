import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {join} from 'node:path';

export async function buildOptionEnabled(build, name, {allowMissing = false} = {}) {
  const cache = await readFile(join(build, 'CMakeCache.txt'), 'utf8');
  const entry = new RegExp('^' + name + ':BOOL=(.*)$', 'm').exec(cache);
  if (!entry && allowMissing) return false;
  assert.ok(entry, 'Missing ' + name + ' in ' + build + ' cache');
  // CMake BOOL cache entries preserve the spelling supplied on the command line.
  return !/^(?:0|OFF|NO|FALSE|N|IGNORE|NOTFOUND)?$/i.test(entry[1]) && !entry[1].endsWith('-NOTFOUND');
}
