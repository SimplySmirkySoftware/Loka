import test from 'node:test';
import assert from 'node:assert/strict';
import {decodeCatalog, readCatalog, currentExample, previewForFile} from '../src/catalog.ts';
import type {App} from '../src/catalog.ts';

const app: App = {id: 'Target', target: 'Target', name: 'Display 名; label', exportName: 'Factory',
  sourceDir: 'example/Display 名; label', js: 'nested/Payload.js'};
const decode = (apps: unknown = [app], version: unknown = 1) => decodeCatalog(JSON.stringify({version, apps}));
const v2 = <T extends {target: string; exportName: string}>(row: T) =>
  ({...row, js: 'loka-web/' + row.target + '/' + row.exportName + '.js'});
test('current example table preserves producer order and explicit identity', () => {
  const other = {...app, id: 'Second', target: 'Second'};
  const c = decode([app, other]); assert.equal(c.kind, 'catalog'); if (c.kind !== 'catalog') return;
  assert.equal(currentExample(c, undefined), c.apps[0]);
  assert.equal(currentExample(c, ''), c.apps[0]);
  assert.equal(currentExample(c, 'Second'), c.apps[1]);
  assert.equal('message' in currentExample(c, 'removed'), true);
  assert.deepEqual(currentExample({kind: 'catalog', version: 1, apps: []}, ''), {kind: 'empty', message: 'Web catalog empty; run Configure'});
  const reversed = {kind: 'catalog' as const, version: 1 as const, apps: [other, app]};
  assert.equal(currentExample(reversed, ''), other);
  assert.equal(currentExample(reversed, 'Target'), app);
});
for (const version of [1, 2]) {
  const withSkins = (skins?: unknown) => decodeCatalog(JSON.stringify({version, skins, apps: [v2(app)]}));
  test(`catalog v${version} preserves optional skin names in producer order`, () => {
    const legacy = withSkins();
    assert.ok(legacy.kind === 'catalog' && !('skins' in legacy));
    const names = ['web', 'other"</script>;[]', '', 'classic'];
    const catalog = withSkins(names);
    assert.ok(catalog.kind === 'catalog');
    assert.deepEqual(catalog.skins, names);
    assert.ok(Object.isFrozen(catalog.skins));
  });
  for (const [reason, skins] of Object.entries({duplicate: ['web', 'new', 'new'],
    first: ['classic', 'web'], empty: [], scalar: 'web', null: null, object: {}, numeric: ['web', 1]})) {
    test(`catalog v${version} refuses skin list: ${reason}`, () => assert.equal(withSkins(skins).kind, 'malformed'));
  }
}
test('catalog diagnostics distinguish missing unreadable malformed unsupported and empty', () => {
  assert.equal(readCatalog('catalog', () => { throw {code: 'ENOENT'}; }).kind, 'missing');
  for (const error of [{code: 'EACCES'}, {code: 'EISDIR'}, null]) {
    assert.equal(readCatalog('catalog', () => { throw error; }).kind, 'unreadable');
  }
  assert.equal(readCatalog('catalog', () => '{').kind, 'malformed');
  assert.equal(decode([], 3).kind, 'unsupported');
  assert.equal(decode([]).kind, 'empty');
  for (const value of ['null', '[]', '{}', '1', '{"version":"1","apps":[]}', '{"version":1,"apps":{}}']) {
    assert.equal(decodeCatalog(value).kind, 'malformed', value);
  }
});
for (const field of ['id', 'name', 'target', 'exportName', 'sourceDir', 'js']) {
  test('catalog field type ' + field, () => {
    for (const value of [null, 1, {}, []]) assert.equal(decode([{...app, [field]: value}]).kind, 'malformed');
  });
}
for (const [name, rows] of Object.entries({
  'row object': [null], 'row array': [[]],
  'target name': [{...app, id: 'bad-target', target: 'bad-target'}],
  'target trailing newline': [{...app, id: 'Target\n', target: 'Target\n'}],
  'target empty': [{...app, id: '', target: ''}],
  'export trailing newline': [{...app, exportName: 'Factory\n'}],
  'export name': [{...app, exportName: '1Factory'}],
  'identity equality': [{...app, id: 'Other'}],
  'identity uniqueness': [app, app],
  'source base': [{...app, sourceDir: 'elsewhere/Label'}],
  'source child': [{...app, sourceDir: 'example/'}],
  'js suffix': [{...app, js: 'Payload.wasm'}],
})) test('catalog guard ' + name, () => assert.equal(decode(rows).kind, 'malformed'));
for (const field of ['sourceDir', 'js']) {
  for (const path of ['', '/absolute.js', '~home/file.js', 'C:relative.js', 'C:/absolute.js',
    'example/../Payload.js', 'example/..', '../Payload.js', 'example\\Payload.js', 'example/$<CONFIG>/Payload.js']) {
    test(`catalog path ${field} ${JSON.stringify(path)}`, () => assert.equal(decode([{...app, [field]: path}]).kind, 'malformed'));
  }
}
test('catalog accepts lexical dot components, whitespace, Unicode and semicolons without sorting', () => {
  assert.equal(decode([{...app, sourceDir: 'example/\nlabel', js: './nested//名 ;/Payload.js'}]).kind, 'catalog');
});

test('unknown fields cannot masquerade as a diagnostic in a completed row', () => {
  const c = decode([{...app, message: 'injected', kind: 'selection'}]);
  assert.equal(c.kind, 'catalog');
  if (c.kind === 'catalog') assert.deepEqual(currentExample(c, 'Target'), app);
});

const source = app.sourceDir + '/previews/Cell_2.cpp';
test('preview retains its source on the frozen row', () => {
  const row = {...app, source};
  const c = decode([row]);
  assert.equal(c.kind, 'catalog');
  if (c.kind === 'catalog') {
    assert.deepEqual(c.apps[0], row);
    assert.ok(Object.isFrozen(c.apps[0]));
  }
});
for (const invalidSource of [null, 1, '', '/' + source, '../' + source, 'example/Other/previews/X.cpp',
  app.sourceDir + '/Cell_2.cpp', app.sourceDir + '/src/Cell_2.cpp', ...[
    'sub/X.cpp', '../X.cpp', 'X.hpp', 'X.preview.cpp', '.cpp', 'Bad-Name.cpp', 'X.cpp\n',
  ].map(file => app.sourceDir + '/previews/' + file)]) {
  test('reject preview source ' + JSON.stringify(invalidSource), () =>
    assert.equal(decode([{...app, source: invalidSource}]).kind, 'malformed'));
}
test('distinct preview targets cannot share a source', () => {
  assert.equal(decode([{...app, source}, {...app, id: 'Other', target: 'Other', source}]).kind, 'malformed');
});

test('file preview lookup compares complete case-sensitive paths and exact stems', () => {
  const source = 'example/Tutorial/previews/Step3Node.cpp';
  const preview = {...app, sourceDir: 'example/Tutorial', source};
  const catalog = {kind: 'catalog', version: 1, apps: [app, preview]} as const;
  for (const file of [source, ...['hpp', 'h', 'cpp'].map(ext => 'example/Tutorial/src/Step3Node.' + ext)])
    assert.deepEqual(previewForFile(catalog, file), {kind: 'found', app: preview}, file);
  for (const [file, expected] of [
    ['example/Other/src/Step3Node.hpp', 'example/Other/previews/Step3Node.cpp'],
    ['example/tutorial/src/Step3Node.cpp', 'example/tutorial/previews/Step3Node.cpp'],
    ['example/Tutorial/src/step3Node.h', 'example/Tutorial/previews/step3Node.cpp'],
    ['example/Tutorial/src/Step3.hpp', 'example/Tutorial/previews/Step3.cpp'],
    ['example/Other/previews/Step3Node.cpp', 'example/Other/previews/Step3Node.cpp'],
  ]) assert.deepEqual(previewForFile(catalog, file), {kind: 'unregistered', expected}, file);
  for (const file of ['Step3Node.cpp', 'example/Tutorial/src/sub/Step3Node.hpp',
    'example/Tutorial/src/Step3Node.hxx', 'example/Tutorial/previews/assets/Step3Node.cpp'])
    assert.deepEqual(previewForFile(catalog, file), {kind: 'unrelated'}, file);
});

test('nested project matches its own sibling and reports its full missing row path', () => {
  const sourceDir = 'example/group/demo', source = sourceDir + '/previews/Card.cpp';
  const preview = {...app, sourceDir, source};
  for (const file of [source, sourceDir + '/src/Card.hpp']) {
    assert.deepEqual(previewForFile({kind: 'catalog', version: 1, apps: [app, preview]}, file), {kind: 'found', app: preview});
    assert.deepEqual(previewForFile({kind: 'catalog', version: 1, apps: [app]}, file), {kind: 'unregistered', expected: source});
  }
});

test('an unregistrable stem has a distinct lookup outcome', () => {
  for (const file of ['src/My-Card.hpp', 'previews/My-Card.cpp', 'src/.hpp'])
    assert.deepEqual(previewForFile({kind: 'catalog', version: 1, apps: [app]}, 'example/Tutorial/' + file), {kind: 'invalidName'});
});

test('v2 source directories and preview paths have one spelling', () => {
  for (const sourceDir of ['', './', './demo', 'demo/.', 'demo//sub', 'demo/', '..', 'a/../b',
    '~app', '/demo', 'C:/demo', 'a\\b', '$<CONFIG>']) {
    assert.equal(decode([v2({...app, sourceDir})], 2).kind, 'malformed', sourceDir);
  }
  for (const [sourceDir, source] of [['.', './previews/X.cpp'], ['.', 'previews/sub/X.cpp'],
    ['components/ui', 'previews/X.cpp'], ['components/ui', 'components/ui/previews/Bad-Name.cpp']]) {
    assert.equal(decode([v2({...app, sourceDir, source})], 2).kind, 'malformed', source);
  }
  assert.equal(decode([v2({...app, sourceDir: '.'})], 2).kind, 'catalog');
  for (const js of ['Factory.js', 'loka-web/Factory.js', 'loka-web/Other/Factory.js', 'loka-web/Target/Other.js',
    'loka-web/Target/sub/Factory.js', 'nested/Payload.js'])
    assert.equal(decode([{...app, sourceDir: '.', js}], 2).kind, 'malformed', js);
  assert.equal(decode([{...app, sourceDir: '.'}]).kind, 'malformed');
  assert.equal(decode([{...app, sourceDir: 'example/./nested//'}]).kind, 'catalog');
  assert.equal(decode([], 2).kind, 'empty');
});

test('v2 resolves the immediate src or previews owner, including an unregistered sibling', () => {
  const root = v2({...app, sourceDir: '.', source: 'previews/Card.cpp'});
  const nested = v2({...root, target: 'Nested', id: 'Nested', sourceDir: 'ui/名', source: 'ui/名/previews/Card.cpp'});
  const catalog = decode([root, nested], 2);
  assert.equal(catalog.kind, 'catalog');
  if (catalog.kind !== 'catalog') return;
  for (const [owner, row] of [['', root], ['ui/名/', nested]] as const) {
    for (const file of ['src/Card.h', 'src/Card.hpp', 'src/Card.cpp', 'previews/Card.cpp'])
      assert.deepEqual(previewForFile(catalog, owner + file), {kind: 'found', app: row});
    assert.deepEqual(previewForFile(catalog, owner + 'src/card.hpp'),
      {kind: 'unregistered', expected: owner + 'previews/card.cpp'});
    assert.deepEqual(previewForFile(catalog, owner + 'src/My-Card.hpp'), {kind: 'invalidName'});
    for (const file of ['Card.cpp', 'previews/assets/Card.cpp', 'src/sub/Card.hpp', 'previews/Card.h'])
      assert.deepEqual(previewForFile(catalog, owner + file), {kind: 'unrelated'});
  }
  assert.deepEqual(previewForFile(catalog, 'other/src/Card.cpp'),
    {kind: 'unregistered', expected: 'other/previews/Card.cpp'});
});
