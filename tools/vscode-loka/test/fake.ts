import assert from 'node:assert/strict';
import type {App} from '../src/catalog.ts';
import type * as vscode from 'vscode';
import {mkdtempSync, mkdirSync, readFileSync, writeFileSync, rmSync} from 'node:fs';
import {pathToFileURL} from 'node:url';
import {tmpdir} from 'node:os';
import {join, sep} from 'node:path';

/** Refuse unmodelled API reads and writes, including accidental native calls. */
export function strict<T extends object>(value: T): T {
  return new Proxy(value, {
    get(target, key, receiver) {
      assert.ok(Reflect.has(target, key), 'unknown API read: ' + String(key));
      return Reflect.get(target, key, receiver);
    },
    set(target, key, next, receiver) {
      assert.ok(Reflect.has(target, key), 'unknown API write: ' + String(key));
      return Reflect.set(target, key, next, receiver);
    },
  });
}
export function fakeHost(memento: 'explicit' | 'eager' = 'explicit', preferences = new Map<string, unknown>()) {
  const root = mkdtempSync(join(tmpdir(), 'loka-wire-'));
  mkdirSync(join(root, 'module'));
  for (const ext of ['js', 'wasm']) writeFileSync(join(root, 'module', 'Demo.' + ext), 'fixture');
  const subscriptions: {label: string; attempts: number; active: boolean}[] = [];
  const hooks = {
    options: (_panel: FakePanel) => {}, html: (_panel: FakePanel) => {},
    disposeRegistration: (_panel: FakePanel) => {}, messageRegistration: (_panel: FakePanel) => {},
    release: (_label: string) => {}, nativeDispose: (_panel: FakePanel) => {},
    status: (_text: string) => {}, output: (_text: string) => {},
    postMessage: (): PromiseLike<boolean> => Promise.resolve(true),
    execute: () => {}, error: () => Promise.resolve(undefined),
  };
  const subscription = (label: string) => {
    const row = {label, attempts: 0, active: true}; subscriptions.push(row);
    return strict({dispose() { ++row.attempts; row.active = false; hooks.release(label); }});
  };
  const commands = new Map<string, () => void | Promise<void>>();
  const statuses: string[] = [], output: string[] = [];
  const panels: FakePanel[] = [], tasks: unknown[] = [];
  const processListeners: ((e: {execution: object; exitCode?: number}) => void)[] = [];
  const taskListeners: ((e: {execution: object}) => void)[] = [];
  let trusted = true;
  let resolveTask!: (execution: object) => void;
  let rejectTask!: (error: unknown) => void;
  class Disposable {
    private action: (() => void) | undefined;
    constructor(action: () => void) { this.action = action; }
    dispose() { const action = this.action; action?.(); this.action = undefined; }
  }
  const uri = (file: string) => strict({scheme: 'file', fsPath: file, toString: () => pathToFileURL(file).href});
  const folder = strict({uri: uri(root), name: 'fixture', index: 0});
  let saveListener: ((doc: {uri: ReturnType<typeof uri>}) => void) | undefined;
  const settings = {buildOnSave: true, buildDirectory: '.', configureCommand: 'configure fixture'};
  const picks: {items: {label: string; description: string; id: string}[]; resolve(value: unknown): void; reject(error: unknown): void}[] = [];
  const errors: string[] = [];
  const apps = [
    {id: 'TargetA', target: 'TargetA', name: 'Label A', exportName: 'FactoryA', sourceDir: 'example/Label A', js: 'module/Demo.js'},
    {id: 'TargetB', target: 'TargetB', name: 'Label B', exportName: 'FactoryB', sourceDir: 'example/Label B', js: 'other/Payload.js'},
  ];
  mkdirSync(join(root, 'other'));
  for (const ext of ['js', 'wasm']) writeFileSync(join(root, 'other', 'Payload.' + ext), 'fixture');
  const catalog = (rows: readonly App[] = apps, directory = root, version = 1, skins?: readonly string[]) => {
    mkdirSync(directory, {recursive: true});
    writeFileSync(join(directory, 'loka-web-apps.json'), JSON.stringify({version, skins, apps: rows}));
  };
  catalog();
  const use = (label: string) => assert.ok(subscriptions.find(s => s.label === label)?.active, label + ' use after disposal');
  const api = strict({
    __esModule: false, // CommonJS __importStar probes this marker before copying exports.
    Disposable, TaskRevealKind: strict({Never: 3}), Uri: strict({file: uri}), ViewColumn: strict({Beside: 2}), StatusBarAlignment: strict({Left: 1}),
    workspace: strict({get isTrusted() { return trusted; }, workspaceFolders: [folder],
      getWorkspaceFolder(document: ReturnType<typeof uri>): typeof folder | undefined {
        let owner: typeof folder | undefined;
        for (const candidate of this.workspaceFolders) {
          const path = candidate.uri.fsPath;
          if (document.scheme === candidate.uri.scheme &&
              (document.fsPath === path || document.fsPath.startsWith(join(path, sep))) &&
              (!owner || path.length > owner.uri.fsPath.length)) owner = candidate;
        }
        return owner;
      },
      /** Cost: activation once; install one fixture-owned document listener. */
      onDidSaveTextDocument(callback: NonNullable<typeof saveListener>) {
        saveListener = callback;
        const sub = subscription('save');
        return {dispose() { saveListener = undefined; sub.dispose(); }};
      },
      getConfiguration(section: string, scope: ReturnType<typeof uri>): {get(name: string): string | boolean} {
        assert.equal(section, 'loka.preview'); assert.equal(scope.toString(), api.workspace.workspaceFolders[0]?.uri.toString());
        return strict({get(name: string) {
          assert.ok(name in settings, 'unknown setting'); return settings[name as keyof typeof settings];
        }});
      },
    }),
    window: strict({
      activeTextEditor: undefined as {document: {uri: ReturnType<typeof uri>}} | undefined,
      createOutputChannel(name: string) { assert.equal(name, 'Loka Preview'); return strict({
        ...subscription('output'), appendLine(text: string) { use('output'); hooks.output(text); output.push(text); },
      }); },
      createStatusBarItem(alignment: number) { assert.equal(alignment, 1); return strict({
        ...subscription('status'), show() {}, set text(text: string) { use('status'); hooks.status(text); statuses.push(text); },
      }); },
      showErrorMessage(message: string) { errors.push(message); return hooks.error(); },
      showQuickPick(items: typeof picks[0]['items']) { return new Promise((resolve, reject) => picks.push({items, resolve, reject})); },
      createWebviewPanel(type: string, title: string, column: number, options: unknown) {
        assert.equal(type, 'loka.preview'); assert.equal(title, 'Loka Preview'); assert.equal(column, 2);
        const p = new FakePanel(options, subscription, hooks); panels.push(p); return p.native;
      },
    }),
    commands: strict({registerCommand(name: string, callback: () => void | Promise<void>) {
      assert.equal(commands.has(name), false); commands.set(name, callback); return subscription(name);
    }}),
    ShellExecution: class { command: string; options: unknown;
      constructor(command: string, options: unknown) { this.command = command; this.options = options; } },
    ProcessExecution: class { process: string; args: string[]; options: unknown;
      constructor(process: string, args: string[], options: unknown) { this.process = process; this.args = args; this.options = options; } },
    Task: class { definition: unknown; scope: unknown; name: string; source: string; execution: unknown;
      constructor(definition: unknown, scope: unknown, name: string, source: string, execution: unknown) {
        this.definition = definition; this.scope = scope; this.name = name; this.source = source; this.execution = execution;
      } },
    tasks: strict({
      executeTask(task: unknown) { tasks.push(task); hooks.execute();
        return new Promise<object>((yes, no) => { resolveTask = yes; rejectTask = no; }); },
      onDidEndTaskProcess(callback: (e: {execution: object; exitCode?: number}) => void) {
        processListeners.push(callback); return subscription('process');
      },
      onDidEndTask(callback: (e: {execution: object}) => void) { taskListeners.push(callback); return subscription('task'); },
    }),
  });
  const catalogReads: string[] = [];
  const eagerValues = new Map<string, unknown>();
  const writes: {key: string; value: unknown; commit(): void; resolve(): void; reject(error: unknown): void}[] = [];
  const context = strict({subscriptions: [] as vscode.Disposable[], workspaceState: strict({
    get(key: string) { return eagerValues.has(key) ? eagerValues.get(key) : preferences.get(key); },
    update(key: string, value: unknown) {
      if (memento === 'eager') eagerValues.set(key, value);
      const commit = () => {
        if (memento === 'explicit') { preferences.set(key, value); return; }
        // Untouched keys already have their persisted values; undefined is omitted on disk.
        for (const [k, v] of eagerValues) {
          if (v === undefined) preferences.delete(k); else preferences.set(k, v);
        }
      };
      return new Promise<void>((resolve, reject) => writes.push({key, value, commit,
        resolve() { if (memento === 'eager') commit(); resolve(); }, reject}));
    },
  })}) as unknown as vscode.ExtensionContext;
  return {api: api as unknown as typeof vscode, context, root, folder, hooks, subscriptions, panels, tasks, commands,
    catalogReads, readText(file: string) { catalogReads.push(file); return readFileSync(file, 'utf8'); },
    settings, apps, catalog, picks, writes, preferences, errors,
    /** Cost: fixture once per emitted document, calls its one active listener. */
    save(path: string, scheme = 'file') { saveListener?.({uri: {...uri(path), scheme}}); },
    edit(path: string, scheme = 'file') { api.window.activeTextEditor = {document: {uri: {...uri(path), scheme}}}; },
    folders(values: typeof folder[]) { api.workspace.workspaceFolders = values; },
    statuses, output, trust(value: boolean) { trusted = value; },
    command(name: string) { const command = commands.get('loka.preview.' + name); assert.ok(command); return command(); },
    resolve(execution: object) { resolveTask(execution); }, reject(error: unknown) { rejectTask(error); },
    ended(execution: object, exitCode = 0) { processListeners.forEach(f => f({execution, exitCode})); },
    taskEnded(execution: object) { taskListeners.forEach(f => f({execution})); },
    cleanup() { rmSync(root, {recursive: true, force: true}); },
  };
}
type Hooks = ReturnType<typeof fakeHost>['hooks'];
export class FakePanel {
  native: vscode.WebviewPanel;
  creation: unknown;
  options: unknown;
  html = '';
  optionsWrites = 0;
  htmlWrites = 0;
  disposeAttempts = 0;
  reveals = 0;
  disposed = false;
  posts: unknown[] = [];
  conversions: string[] = [];
  closes: (() => void)[] = [];
  messages: ((raw: unknown) => void)[] = [];
  constructor(creation: unknown, subscription: (label: string) => {dispose(): void}, hooks: Hooks) {
    this.creation = creation;
    const use = () => assert.equal(this.disposed, false, 'native use after disposal');
    const self = this;
    this.native = strict({
      dispose() { ++self.disposeAttempts; hooks.nativeDispose(self); self.destroy(); },
      reveal(column: number) { use(); assert.equal(column, 2); ++self.reveals; },
      onDidDispose(callback: () => void) {
        use(); self.closes.push(callback); hooks.disposeRegistration(self); return subscription('panel-close');
      },
      webview: strict({
        get cspSource() { use(); return "'self' https://*.vscode-cdn.net"; },
        asWebviewUri(file: {fsPath: string; toString(): string}) {
          use(); self.conversions.push(file.toString());
          return {toString: () => 'https://resource.invalid' + file.fsPath};
        },
        set options(value: unknown) { use(); ++self.optionsWrites; self.options = value; hooks.options(self); },
        set html(value: string) { use(); ++self.htmlWrites; self.html = value; hooks.html(self); },
        postMessage(raw: unknown) { use(); self.posts.push(raw); return hooks.postMessage(); },
        onDidReceiveMessage(callback: (raw: unknown) => void) {
          use(); self.messages.push(callback); hooks.messageRegistration(self); return subscription('panel-message');
        },
      }),
    }) as unknown as vscode.WebviewPanel;
  }
  destroy() { this.disposed = true; this.closes.forEach(f => f()); }
  receive(type: string, fields = {}) {
    const id = /const id = "([^"]+)"/.exec(this.html)?.[1];
    this.messages.forEach(f => f({id, type, ...fields}));
  }
}

/** Cost: command-only fixtures, no eligible scope or timer rows. */
export const noSaves = {saveScope: () => undefined, after: () => assert.fail('unexpected save timer')};
