import test from 'node:test';
import assert from 'node:assert/strict';
import vm from 'node:vm';
import {mkdir, mkdtemp, readFile, rm, writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {checkWorkspaceFacts, workspaceArgs, recommendationExpression, cancelInstallExpression,
  normalStatus, markedStatus, recommendations, recommendationDiagnostic} from './workspace.mjs';

test('workspace launches isolate trust and use an ordinary installed driver', () => {
  for (const shared of [undefined, '/cell/fresh-shared']) {
    const args = workspaceArgs('/cell', '/cell/ws', shared);
    assert.ok(args.includes('--shared-data-dir=' + (shared || '/cell/shared')));
    assert.ok(args.includes('--extensions-dir=/cell/ext'));
    assert.ok(args.includes('--user-data-dir=/cell/user'));
    assert.equal(args.at(-1), '/cell/ws');
    assert.ok(!args.some(arg => arg.includes('extensionDevelopmentPath') || arg.includes('extensionTestsPath')));
  }
  assert.notEqual(markedStatus, normalStatus);
});
test('workspace assertions discriminate activation, exact placement, trust and absence', () => {
  const workspace = '/cell/ws';
  const facts = {trusted: true, defined: true, active: true,
    folders: [workspace], extensionPath: workspace + '/.vscode/extensions/loka-preview'};
  const expected = {trusted: true, defined: true, active: true};
  checkWorkspaceFacts(facts, workspace, expected);
  for (const patch of [{trusted: false}, {defined: false}, {active: false},
    {extensionPath: '/source/extension'}, {folders: []}]) {
    assert.throws(() => checkWorkspaceFacts({...facts, ...patch}, workspace, expected));
  }
  checkWorkspaceFacts({...facts, trusted: false, defined: false, active: false, extensionPath: null}, workspace,
    {trusted: false, defined: false});
});
test('recommendation row must belong to the Workspace Recommendations pane', () => {
  const action = {innerText: 'Install Workspace Extension', classList: {contains: () => false}};
  const row = {textContent: 'Loka Preview', querySelectorAll: () => [action]};
  let title = 'Other Recommendations', rows = [row];
  const pane = {querySelector: () => ({textContent: title}), querySelectorAll: () => rows};
  const document = {querySelectorAll: () => [pane]};
  assert.equal(vm.runInNewContext(recommendationExpression, {document}), false);
  title = 'Workspace Recommendations'; rows = [];
  assert.equal(vm.runInNewContext(recommendationExpression, {document}), false);
  rows = [row]; assert.equal(vm.runInNewContext(recommendationExpression, {document}), true);
  row.offsetParent = null; assert.equal(vm.runInNewContext(recommendationExpression, {document}), false);
  delete row.offsetParent; action.offsetParent = null;
  assert.equal(vm.runInNewContext(recommendationExpression, {document}), false);
});
const manifestPath = '.vscode/extensions/loka-preview/package.json';
const configPath = '.vscode/extensions.json';
const timeoutPrefix = 'Workspace Recommendations Loka Preview row timed out; view=';

async function timeoutEvidence(t, {appears = false, broken = false} = {}) {
  const workspace = await mkdtemp(join(tmpdir(), 'loka-recommendations-'));
  t.after(() => rm(workspace, {recursive: true, force: true}));
  await mkdir(join(workspace, '.vscode/extensions/loka-preview'), {recursive: true});
  const manifest = {name: 'observed', publisher: 'on-disk', version: '2.4.6'};
  if (appears || broken) await writeFile(join(workspace, manifestPath), broken ? '{bad' : JSON.stringify(manifest));
  if (appears) await writeFile(join(workspace, configPath), '{"recommendations":["test.extension"]}');

  const searches = [], budgets = [], snapshots = [];
  const command = (...args) => {
    searches.push(args);
    if (broken && searches.length === 2) throw new Error('search failed');
  };
  const cdp = {evaluate(expression) {
    if (expression === recommendationDiagnostic) {
      snapshots.push(searches.length);
      if (broken) throw new Error('pane unavailable');
      return JSON.stringify({panes: [searches.length]});
    }
    assert.equal(expression, recommendationExpression);
    return searches.length === 2 && appears;
  }};
  const owner = {async wait(read, deadline, label) {
    budgets.push(deadline - Date.now());
    if (await read()) return true;
    throw new Error(label + ' timed out');
  }};
  const facts = () => {
    if (broken) throw new Error('driver unavailable');
    return {trusted: true, defined: false, active: false};
  };
  let evidence, firstView;
  await assert.rejects(recommendations(owner, cdp, command, facts, workspace), error => {
    assert.ok(error.message.startsWith(timeoutPrefix), error.message);
    const [first, rest] = error.message.slice(timeoutPrefix.length).split('; diagnostics=');
    firstView = JSON.parse(first);
    evidence = JSON.parse(rest);
    return true;
  });
  assert.deepEqual(searches, Array(2).fill(['workbench.extensions.search', ['@recommended ']]));
  assert.deepEqual(snapshots, [1, 2]);
  const limits = broken ? [90000] : [90000, 15000];
  assert.equal(budgets.length, limits.length);
  budgets.forEach((ms, i) => assert.ok(ms <= limits[i] && ms >= limits[i] - 1000));
  if (broken) {
    assert.match(firstView, /pane unavailable/);
    assert.match(evidence.requeryView, /pane unavailable/);
  } else {
    assert.deepEqual(firstView, {panes: [1]});
    assert.deepEqual(evidence.requeryView, {panes: [2]});
    assert.deepEqual(evidence.facts, facts());
    assert.deepEqual(evidence[manifestPath], appears ? {exists: true, ...manifest} : {exists: false});
    assert.deepEqual(evidence[configPath], appears ? {exists: true, recommendations: ['test.extension']} : {exists: false});
  }
  return evidence;
}
for (const appears of [true, false]) {
  test('recommendation timeout still fails with requery=' + appears, async t => {
    assert.equal((await timeoutEvidence(t, {appears})).requery, appears);
  });
}
test('independent diagnostic failures preserve the initial recommendation timeout', async t => {
  const evidence = await timeoutEvidence(t, {broken: true});
  assert.match(evidence.facts, /driver unavailable/);
  assert.equal(evidence[manifestPath].exists, true);
  assert.match(evidence[manifestPath].error, /diagnostic failed/);
  assert.deepEqual(evidence[configPath], {exists: false});
  assert.equal(evidence.requery, false);
  assert.match(evidence.requeryError, /search failed/);
});
test('restricted installer cancels only the matching trust modal', () => {
  let clicked = 0, textContent = 'Unrelated action';
  const cancel = {textContent: 'Cancel', click: () => clicked++};
  const dialog = {querySelectorAll: () => [{textContent}, cancel]};
  const document = {querySelectorAll: () => [dialog]};
  assert.equal(vm.runInNewContext(cancelInstallExpression, {document}), false);
  assert.equal(clicked, 0);
  textContent = 'Trust Workspace & Install';
  assert.equal(vm.runInNewContext(cancelInstallExpression, {document}), true);
  assert.equal(clicked, 1);
});
test('ordinary driver acknowledges non-awaited install and reports settlement after Cancel', async () => {
  const source = await readFile(new URL('./workspace-driver.cjs', import.meta.url), 'utf8');
  const files = new Map(), subscriptions = [];
  let tick, cancel, disposed = false;
  const fs = {readdirSync: () => [...files.keys()].map(key => key.slice('/box/'.length)),
    existsSync: file => files.has(file), readFileSync: file => files.get(file),
    writeFileSync: (file, value) => files.set(file, value),
    renameSync: (from, to) => { files.set(to, files.get(from)); files.delete(from); }};
  const vscode = {commands: {executeCommand: () => new Promise((_, reject) => { cancel = reject; })}};
  const context = {exports: {}, process: {env: {LOKA_WORKSPACE_MAILBOX: '/box'}},
    require: id => id === 'vscode' ? vscode : id === 'node:fs' ? fs : {join: (...args) => args.join('/')},
    setInterval: callback => { tick = callback; return 17; },
    clearInterval: timer => { assert.equal(timer, 17); disposed = true; }};
  vm.runInNewContext(source, context); context.exports.activate({subscriptions});
  files.set('/box/cmd-0001.json', JSON.stringify({command: 'install', nowait: true}));
  await tick();
  assert.deepEqual(JSON.parse(files.get('/box/res-0001.json')), {ok: true, value: 'started'});
  assert.ok(!files.has('/box/settled-0001.json'));
  cancel(new Error('Canceled'));
  await new Promise(resolve => setImmediate(resolve));
  assert.deepEqual(JSON.parse(files.get('/box/settled-0001.json')), {ok: false, error: 'Canceled'});
  subscriptions[0].dispose(); assert.equal(disposed, true);
});
