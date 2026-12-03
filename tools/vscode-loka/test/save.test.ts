import test, {type TestContext} from 'node:test';
import assert from 'node:assert/strict';
import {cpSync, mkdirSync} from 'node:fs';
import {join} from 'node:path';
import {fakeHost} from './fake.ts';
import {wire} from '../src/wire.ts';

/** Cost: a trace drains promise callbacks once per controlled settlement; no rows. */
const settle = () => new Promise<void>(done => setImmediate(done));

/** Cost: each trace creates one host with a two-row build tree and one mock clock. */
function fixture(t: TestContext) {
  t.mock.timers.enable({apis: ['setTimeout']});
  const f = fakeHost('eager');
  const directory = join(f.root, 'build');
  mkdirSync(directory);
  for (const dir of ['module', 'other']) cpSync(join(f.root, dir), join(directory, dir), {recursive: true});
  f.settings.buildDirectory = 'build';
  const sourceDir = 'example/Tutorial';
  f.catalog([f.apps[0], {...f.apps[1], sourceDir, source: sourceDir + '/previews/Step.cpp'}], directory);
  f.edit(join(f.root, sourceDir, 'src/Step.hpp'));
  const activation = wire(f.api, f.context, f.readText);
  t.after(() => { activation.dispose(); f.cleanup(); });
  /** Cost: each simulated eligible arrival emits one document, independent of the active editor. */
  const save = () => f.save(join(f.root, 'build-old', 'input.cpp'));
  /** Cost: each assertion projects the tasks captured by this fixture. */
  const tasks = () => f.tasks.map(row => {
    const task = row as {execution: {args?: string[]}; presentationOptions?: unknown};
    return [task.execution.args?.at(-1) ?? 'Configure', task.presentationOptions];
  });
  /** Cost: each simulated completion acquires and ends one task, no service scan. */
  const finish = async (exit = 0) => {
    const execution = {}; f.resolve(execution); await settle(); f.ended(execution, exit);
    return execution;
  };
  return {...f, activation, saveSource: save, tasksSeen: tasks, finish, advance: (ms = 200) => t.mock.timers.tick(ms)};
}
const manualA = ['TargetA', undefined], manualB = ['TargetB', undefined];
const quiet = {reveal: 3, focus: false}, saveA = ['TargetA', quiet], saveB = ['TargetB', quiet];

test('first idle save fixes the deadline and busy saves share one follow-up across completion', async t => {
  const f = fixture(t); f.command('open'); f.saveSource(); f.advance(190); f.saveSource();
  f.advance(9); assert.deepEqual(f.tasksSeen(), []); f.advance(1);
  assert.deepEqual(f.tasksSeen(), [saveA]);
  f.saveSource(); f.saveSource(); f.ended({}); f.taskEnded({});
  const first = await f.finish(); f.ended(first); f.taskEnded(first);
  assert.deepEqual(f.tasksSeen(), [saveA, saveA]);
  await f.finish(); f.advance(); assert.deepEqual(f.tasksSeen(), [saveA, saveA]);
  assert.equal(f.panels[0].posts.length, 1);
});

for (const end of ['reject', 'throw', 'task']) test('STARTING save survives ' + end, async t => {
  const f = fixture(t); f.command('open');
  f.hooks.execute = () => {
    f.hooks.execute = () => {}; f.saveSource();
    if (end === 'throw') throw Error('launch');
  };
  f.command('configure');
  if (end === 'reject') f.reject('acquisition');
  if (end === 'task') { const e = {}; f.taskEnded(e); f.resolve(e); }
  await settle(); assert.deepEqual(f.tasksSeen(), [['Configure', undefined], saveA]);
  await f.finish(); f.advance(); assert.equal(f.tasks.length, 2);
});

for (const winner of ['build', 'dispose']) test('outcome report queues ' + winner + ' ahead of WAKE', async t => {
  const f = fixture(t); f.command('open'); f.command('build'); f.saveSource();
  f.hooks.status = msg => {
    if (msg.includes('Build failed')) {
      if (winner === 'build') f.command('build'); else f.activation.dispose();
    }
  };
  await f.finish(1);
  const expected = winner === 'build' ? [manualA, manualA] : [manualA];
  assert.deepEqual(f.tasksSeen(), expected);
  if (winner === 'build') await f.finish();
  f.advance(); assert.deepEqual(f.tasksSeen(), expected);
  assert.ok(!f.statuses.includes('Loka: Build already active'));
});

for (const timing of ['during FILE', 'after FILE']) for (const outcome of ['commit', 'reject'])
  test('save ' + timing + ' waits for FILE ' + outcome, async t => {
    const f = fixture(t); f.command('open'); f.command('thisFile');
    if (timing === 'during FILE') f.saveSource();
    await f.finish();
    if (timing === 'after FILE') f.saveSource();
    f.advance(); assert.deepEqual(f.tasksSeen(), [manualB]);
    if (outcome === 'commit') f.writes[0].resolve(); else f.writes[0].reject('disk');
    await settle();
    const expected = [manualB, outcome === 'commit' ? saveB : saveA];
    assert.deepEqual(f.tasksSeen(), expected);
    await f.finish(); f.advance(); assert.deepEqual(f.tasksSeen(), expected);
  });

for (const next of ['manual BUILD', 'second FILE', 'skipped FILE write', 'failed FILE', 'dispose'])
  test(next + ' while FILE selection is settling', async t => {
    const f = fixture(t); f.command('open'); f.command('thisFile'); f.saveSource();
    await f.finish(); const expected: ReturnType<typeof f.tasksSeen> = [manualB];
    if (next === 'dispose') {
      f.activation.dispose();
      const reads = f.catalogReads.length, reports = f.statuses.length;
      f.writes[0].resolve(); await settle(); f.advance();
      assert.equal(f.catalogReads.length, reads); assert.equal(f.statuses.length, reports);
      assert.deepEqual(f.tasksSeen(), expected); return;
    }
    if (next === 'manual BUILD') { f.command('build'); expected.push(manualA); }
    else { f.command('thisFile'); expected.push(manualB); }
    if (next === 'skipped FILE write') f.trust(false);
    await f.finish(next === 'failed FILE' ? 1 : 0);
    f.trust(true); f.saveSource(); await settle(); f.advance();
    assert.deepEqual(f.tasksSeen(), expected);
    f.writes[0].resolve(); await settle();
    if (next === 'second FILE') {
      assert.deepEqual(f.tasksSeen(), expected); f.writes[1].resolve(); await settle();
    }
    expected.push(saveB); assert.deepEqual(f.tasksSeen(), expected);
    await f.finish(); f.advance(); assert.deepEqual(f.tasksSeen(), expected);
  });

test('refused FILE preserves the idle save deadline', async t => {
  const f = fixture(t); f.command('open'); f.saveSource(); f.advance(150);
  f.edit(join(f.root, 'unrelated.cpp')); f.command('thisFile');
  f.advance(50); assert.deepEqual(f.tasksSeen(), [saveA]);
  await f.finish(); f.advance(); assert.deepEqual(f.tasksSeen(), [saveA]);
});

test('reopened panel gets a fresh save window', async t => {
  const f = fixture(t); f.command('open'); f.saveSource(); f.advance(100);
  f.panels[0].destroy(); f.command('open'); f.saveSource(); f.advance(100);
  assert.deepEqual(f.tasksSeen(), []); f.advance(100); assert.deepEqual(f.tasksSeen(), [saveA]);
  await f.finish(); f.advance(); assert.deepEqual(f.tasksSeen(), [saveA]);
});

for (const invalid of ['trust', 'setting', 'directory', 'folder', 'panel'])
  test('admission drops changed ' + invalid + ' without catalog IO', t => {
    const f = fixture(t); f.command('open'); f.saveSource();
    if (invalid === 'trust') f.trust(false);
    if (invalid === 'setting') f.settings.buildOnSave = false;
    if (invalid === 'directory') f.settings.buildDirectory = 'another';
    if (invalid === 'folder') f.settings.buildDirectory = join(f.root, 'build');
    if (invalid === 'folder') f.folders([{...f.folder, uri: f.api.Uri.file(join(f.root, 'another'))}]);
    if (invalid === 'panel') { f.panels[0].destroy(); f.command('open'); }
    const reads = f.catalogReads.length, reports = f.statuses.length;
    f.advance(); f.advance(); assert.deepEqual(f.tasksSeen(), []);
    assert.equal(f.catalogReads.length, reads); assert.equal(f.statuses.length, reports);
  });

test('ineligible saved documents never read a catalog or replay on grant', t => {
  const f = fixture(t); f.saveSource(); f.command('open');
  const reads = f.catalogReads.length, reports = f.statuses.length;
  for (const path of ['build/generated.cpp', '../other.cpp', 'web/input.js', 'other.txt'])
    f.save(join(f.root, path));
  f.save(join(f.root, 'source.cpp'), 'untitled');
  f.trust(false); f.saveSource(); f.trust(true); f.settings.buildOnSave = false; f.saveSource();
  f.settings.buildOnSave = true;
  for (const directory of ['.', '..']) { f.settings.buildDirectory = directory; f.saveSource(); }
  f.settings.buildDirectory = 'build';
  f.advance(); f.advance(); assert.deepEqual(f.tasksSeen(), []);
  assert.equal(f.catalogReads.length, reads); assert.equal(f.statuses.length, reports);
});

test('save skips a nested workspace folder and builds its first-folder sibling', async t => {
  const f = fixture(t);
  const nested = join(f.root, 'nested');
  f.folders([f.folder, {uri: f.api.Uri.file(nested), name: 'nested', index: 1}]);
  f.command('open');
  const reads = f.catalogReads.length;
  f.save(join(nested, 'input.cpp')); f.advance();
  assert.deepEqual({tasks: f.tasks.length, reads: f.catalogReads.length - reads}, {tasks: 0, reads: 0});
  f.save(join(f.root, 'nested-sibling', 'input.cpp')); f.advance();
  assert.deepEqual(f.tasksSeen(), [saveA]);
  await f.finish();
});

test('all eligible source names trigger builds and a manual BUILD covers its window', async t => {
  const f = fixture(t); f.command('open');
  const expected: ReturnType<typeof f.tasksSeen> = [];
  for (const name of ['CMakeLists.txt', 'foo.cmake', 'foo.c', 'foo.cpp', 'foo.h', 'foo.hpp']) {
    f.save(join(f.root, name)); f.advance(); expected.push(saveA);
    assert.deepEqual(f.tasksSeen(), expected); await f.finish();
  }
  f.saveSource(); f.command('build'); expected.push(manualA);
  await f.finish(); f.advance(); assert.deepEqual(f.tasksSeen(), expected);
});

test('open deadline under CONFIGURE matures and waits for completion', async t => {
  const f = fixture(t); f.command('open'); f.saveSource(); f.command('configure');
  f.advance(); assert.deepEqual(f.tasksSeen(), [['Configure', undefined]]);
  await f.finish(); assert.deepEqual(f.tasksSeen(), [['Configure', undefined], saveA]);
  await f.finish(); f.advance(); assert.equal(f.tasks.length, 2);
});

test('save in a reopened panel waits for the earlier FILE preference', async t => {
  const f = fixture(t); f.command('open'); f.command('thisFile'); f.saveSource();
  await f.finish(); f.panels[0].destroy(); f.command('open'); f.saveSource();
  f.advance(); assert.deepEqual(f.tasksSeen(), [manualB]);
  f.writes[0].resolve(); await settle(); assert.deepEqual(f.tasksSeen(), [manualB, saveB]);
  await f.finish(); f.advance(); assert.equal(f.tasks.length, 2);
});

for (const problem of ['stale selection', 'empty catalog']) test('SAVE quietly consumes ' + problem, t => {
  const f = fixture(t);
  if (problem === 'stale selection') f.preferences.set('loka.preview.example:' + f.folder.uri.toString(), 'gone');
  else f.catalog([], join(f.root, 'build'));
  f.command('open');
  const reads = f.catalogReads.length, reports = f.statuses.length;
  f.saveSource(); f.advance(); f.advance();
  assert.deepEqual(f.tasksSeen(), []); assert.equal(f.catalogReads.length, reads + 1);
  assert.equal(f.statuses.length, reports);
});
