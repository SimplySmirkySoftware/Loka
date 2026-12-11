import type * as vscode from 'vscode';
import {existsSync, readFileSync} from 'node:fs';
import {basename, dirname, isAbsolute, relative, resolve, sep} from 'node:path';
import {randomUUID} from 'node:crypto';
import {createPreview} from './preview.ts';
import type {PreviewDoors, PreviewPanel} from './preview.ts';
import {readCatalog, currentExample, previewForFile} from './catalog.ts';
import {currentSkin} from './skin.ts';
import {legacySkinNames} from './skins.ts';
import type {FilePreview, SaveScope} from './build.ts';
import {createSelection} from './selection.ts';
import {createBuild} from './build.ts';

type PanelAdapter = PreviewPanel & Readonly<{
  connect(doors: PreviewDoors): void;
  reveal(): void;
  asWebviewUri(file: string): string;
  cspSource: string;
}>;
type Slot = Readonly<{panel: object; doors: PreviewDoors; adapter: PanelAdapter}>;

/** Cost: one adapter or activation subscription; one contained release attempt. */
function release(subscription: vscode.Disposable, fault: (error: unknown) => void): void {
  try { subscription.dispose(); } catch (error) { fault(error); }
}

/** Internal native resource owner, also used directly by the adapter contract tests.
 * Cost: one per panel; owns only its capability and two native subscriptions. */
export function createPanelAdapter(api: typeof vscode, panel: vscode.WebviewPanel,
  slot: {get(): Slot | undefined; set(value: Slot | undefined): void},
  fault: (error: unknown) => void): PanelAdapter {
  let live: {panel: vscode.WebviewPanel; subscriptions: vscode.Disposable[]} | undefined = {
    panel, subscriptions: [],
  };
  /** Cost: native close or fault once; detach before releasing this adapter's two rows. */
  const take = (): boolean => {
    if (!live) return false;
    const outgoing = live;
    live = undefined;
    if (slot.get()?.adapter === adapter) slot.set(undefined);
    const subscriptions = outgoing.subscriptions.splice(0);
    for (const subscription of subscriptions) release(subscription, fault);
    return true;
  };
  /** Cost: connect twice at most; append one own subscription or release a late return. */
  const keep = (subscription: vscode.Disposable): void => {
    if (live) live.subscriptions.push(subscription); else release(subscription, fault);
  };
  const adapter: PanelAdapter = {
    /** Cost: INITIAL_INSTALL once; publish one slot and register at most two listeners. */
    connect(doors) {
      slot.set({panel: {}, doors, adapter});
      if (!live) return;
      keep(live.panel.onDidDispose(() => { if (take()) doors.close(); }));
      if (!live) return;
      keep(live.panel.webview.onDidReceiveMessage(raw => doors.receive(raw)));
    },
    /** Cost: Preview replacement once; map its zero/one root and perform at most two writes. */
    install(prepared) {
      if (!live) return 'closed';
      live.panel.webview.options = {enableScripts: prepared.options.enableScripts,
        localResourceRoots: prepared.options.localResourceRoots.map(file => api.Uri.file(file))};
      if (!live) return 'closed';
      live.panel.webview.html = prepared.html;
      return live ? 'installed' : 'closed';
    },
    /** Cost: Preview reload once; one post and one rejection handler, no rows. */
    postDispose(id) {
      if (!live) return 'closed';
      void Promise.resolve(live.panel.webview.postMessage({id, type: 'dispose'})).catch(fault);
      return 'posted';
    },
    /** Cost: mailbox fault or activation shutdown once; take own subscriptions and attempt one native disposal. */
    retire() {
      const native = live?.panel;
      if (take()) {
        try { native!.dispose(); } catch (error) { fault(error); }
      }
    },
    /** Cost: Open with an occupied slot; one native reveal, no rows. */
    reveal() { live?.panel.reveal(api.ViewColumn.Beside); },
    /** Cost: replacement twice; one native URI conversion, no rows. */
    asWebviewUri(file) { return live ? live.panel.webview.asWebviewUri(api.Uri.file(file)).toString() : ''; },
    /** Cost: Preview construction once; one native source read, no rows. */
    get cspSource() { return live ? live.panel.webview.cspSource : ''; },
  };
  return adapter;
}

/** Activation owns Selection, Build, the optional Preview and its UI subscriptions.
 * Cost: activation once; fixed twelve subscriptions, no task or workspace scans. */
export function wire(api: typeof vscode, context: vscode.ExtensionContext,
  readText = (file: string) => readFileSync(file, 'utf8')): vscode.Disposable {
  let current: Slot | undefined;
  const output = api.window.createOutputChannel('Loka Preview');
  const status = api.window.createStatusBarItem(api.StatusBarAlignment.Left);
  status.show();
  /** Last-resort asynchronous diagnostic; even a broken diagnostic service cannot reject.
   * Cost: once per asynchronous fault or cleanup failure; one contained output attempt, no rows. */
  const fault = (error: unknown): void => {
    try { output.appendLine('Loka Preview fault: ' + String(error)); }
    catch { /* The fault sink must remain nonthrowing even when reporting is unavailable. */ }
  };
  /** Cost: Build START / Preview replacement once; read one current trust fact. */
  const admitted = (): boolean => api.workspace.isTrusted;
  /** Cost: each settings/task/preview preparation; select the first folder without scanning. */
  const folder = () => api.workspace.workspaceFolders?.[0];
  /** Cost: each task or replacement once; read one folder-scoped setting. */
  const setting = (name: 'buildDirectory' | 'configureCommand', scope = folder()?.uri): string =>
    api.workspace.getConfiguration('loka.preview', scope).get<string>(name)!;
  /** Cost: each owner status publication; one status item write. */
  const report = (message: string): void => { status.text = 'Loka: ' + message; };
  /** Cost: each skin read/write; one folder-qualified preference key. */
  const skinKey = (folderUri: string): string => 'loka.preview.skin:' + folderUri;
  /** Cost: scope check or catalog preparation once; read one folder setting, no rows. */
  const buildDirectory = (scope: vscode.Uri) => resolve(scope.fsPath, setting('buildDirectory', scope));
  /** Cost: FILE once or save arrival twice; compare lexical path components, no file or catalog IO. */
  const inside = (path: string): boolean => !!path && !isAbsolute(path) && path !== '..' && !path.startsWith('..' + sep);
  /** Cost: listener once per document, Build once per admission check; wiring's own slot and settings, no rows. */
  const saveScope = (uri?: vscode.Uri): SaveScope | undefined => {
    const workspace = folder()?.uri;
    if (!current || !admitted() || workspace?.scheme !== 'file') return;
    if (uri && (uri.scheme !== 'file' || api.workspace.getWorkspaceFolder(uri)?.uri.toString() !== workspace.toString())) return;
    if (!api.workspace.getConfiguration('loka.preview', workspace).get<boolean>('buildOnSave')) return;
    const directory = buildDirectory(workspace);
    if (uri) {
      if (!inside(relative(workspace.fsPath, uri.fsPath))) return;
      const fromBuild = relative(directory, uri.fsPath);
      if (!fromBuild || inside(fromBuild)) return;
      const name = basename(uri.fsPath);
      if (name !== 'CMakeLists.txt' && !/\.(cpp|hpp|h|c|cmake)$/.test(name)) return;
    }
    return {panel: current.panel, folder: workspace.toString(), directory};
  };
  /** Cost: each admitted Select/Build/replacement; one file, linear decoder, no retained descriptor. */
  const catalog = (scope = folder()!.uri) => {
    const directory = buildDirectory(scope);
    return {directory, value: readCatalog(resolve(directory, 'loka-web-apps.json'), readText)};
  };
  /** Cost: each admitted Build/replacement; one selection and one skin read, a skin-name scan and catalog scan. */
  const prepare = (display?: FilePreview) => {
    if (display) return {app: display.app, directory: display.directory,
      skin: currentSkin(context.workspaceState.get(skinKey(display.folderUri)), display.skins)};

    const {directory, value} = catalog();
    if (value.kind !== 'catalog') return value;
    const app = currentExample(value, selection.read(folder()!.uri.toString()));
    return 'message' in app ? app : {app, directory, skin: currentSkin(context.workspaceState.get(skinKey(folder()!.uri.toString())), value.skins)};
  };
  /** Cost: command/task/Select settlement; borrow the current slot once, never capture a panel. */
  const reload = (): void => { current?.doors.reload(); };
  const selection = createSelection({storage: context.workspaceState, fault,
    /** Cost: one committed selection borrows the current panel or opens one captured file. */
    committed(origin) {
      if (origin.kind === 'PICKER') current?.doors.reload('selection');
      else open(origin.destination);
    },
    /** Cost: one failed save or display attempts one window notification. */
    failed(origin, error) {
      const command = origin.kind === 'PICKER' ? 'Select Example' : 'Preview This File';
      try { void Promise.resolve(api.window.showErrorMessage(command + ' failed: ' + String(error))).catch(fault); }
      catch (error) { fault(error); }
    },
  });
  const build = createBuild<vscode.TaskExecution>({admitted, fault, report, saveScope,
    /** Cost: Build once per idle window; schedule one activation timer, no rows. */
    after(ms, callback) {
      const timer = setTimeout(callback, ms);
      return () => clearTimeout(timer);
    },
    fileAccepted: display => selection.admit(display),
    /** Cost: one successful build; file builds save one preference and open or reveal once. */
    reload(display) {
      if (!display) { reload(); return; }
      if (!admitted()) { report('Trust the workspace to preview'); return; }
      return selection.request(display.folderUri, display.app.id, {kind: 'FILE_BUILD', destination: display}).catch(fault);
    },
    /** Cost: admitted idle start once; Configure reads one setting, Build prepares one row. */
    prepare(start) {
      const {kind} = start;
      if (kind === 'FILE') {
        const {cwd, folderUri, path} = start;
        const {directory, value} = catalog(api.Uri.file(cwd));
        if (value.kind !== 'catalog') return value;
        const result = previewForFile(value, path);
        switch (result.kind) {
          case 'found': return {kind: 'BUILD', origin: 'COMMAND', cwd, directory, target: result.app.target,
            display: {app: result.app, directory, folderUri, skins: value.skins}};
          case 'unregistered': return {message: existsSync(resolve(cwd, result.expected))
            ? 'Preview absent from catalog; call loka_add_web_previews in the owning CMakeLists.txt, then run Configure'
            : 'No registered preview; add ' + result.expected
              + ', call loka_add_web_previews in the owning CMakeLists.txt, and run Configure'};
          case 'invalidName': return {message: 'A preview file name may contain only letters, digits and underscore. Use another file name and Select Example'};
          case 'unrelated': return {message: 'No preview for this file; use Select Example'};
        }
      }
      const workspace = folder();
      if (!workspace) return {message: 'Open a workspace folder'};
      const cwd = workspace.uri.fsPath;
      if (kind === 'CONFIGURE') return {kind, origin: 'COMMAND', cwd, command: setting('configureCommand')};
      const prepared = prepare();
      return 'message' in prepared ? prepared : {kind: 'BUILD', origin: kind === 'SAVE' ? 'SAVE' : 'COMMAND',
        cwd, directory: prepared.directory, target: prepared.app.target};
    },
    /** Cost: admitted task once; construct/execute one task from the completed operation. */
    execute(operation) {
      const task = new api.Task({type: 'loka'}, folder()!,
        operation.kind === 'CONFIGURE' ? 'Configure' : 'Build', 'Loka',
        operation.kind === 'CONFIGURE'
          ? new api.ShellExecution(operation.command, {cwd: operation.cwd})
          : new api.ProcessExecution('cmake', ['--build', operation.directory, '--target', operation.target], {cwd: operation.cwd}));
      if (operation.origin === 'SAVE') task.presentationOptions = {reveal: api.TaskRevealKind.Never, focus: false};
      return api.tasks.executeTask(task);
    },
  });
  /** Cost: Select once; one picker, one selection request and current-slot reload.
   * Like selectSkin below, the captured key belongs to the opening folder. Late success only borrows the slot,
   * which shutdown clears before releasing UI. Late failures use only the window service. */
  const select = async (): Promise<void> => {
    try {
      if (!admitted()) { await api.window.showErrorMessage('Trust the workspace to select an example'); return; }
      const workspace = folder();
      if (!workspace) { await api.window.showErrorMessage('Open a workspace folder'); return; }
      const key = workspace.uri.toString();
      const {value} = catalog();
      if (value.kind !== 'catalog') { await api.window.showErrorMessage(value.message); return; }
      const picked = await api.window.showQuickPick(value.apps.map(app => ({label: app.name, description: app.target, id: app.id})));
      if (!picked) return;
      await selection.request(key, picked.id, {kind: 'PICKER'});
    } catch (error) {
      try { await api.window.showErrorMessage('Select Example failed: ' + String(error)); }
      catch { /* Reporting failure must not escape the command's asynchronous continuation. */ }
    }
  };
  /** Cost: Select Skin once; one catalog read if trusted, one picker over available names, at most one save and reload.
   * Like select above, capture the folder key before awaiting; borrow only the current
   * slot after saving. Shutdown clears that slot before releasing UI. */
  const selectSkin = async (): Promise<void> => {
    try {
      const workspace = folder();
      if (!workspace) { await api.window.showErrorMessage('Open a workspace folder'); return; }
      const key = skinKey(workspace.uri.toString());
      const value = admitted() ? catalog(workspace.uri).value : undefined;
      const names = (value?.kind === 'catalog' && value.skins) || legacySkinNames;
      const requested = currentSkin(context.workspaceState.get(key), names);
      const picked = await api.window.showQuickPick(names.map(name => ({
        label: name, description: name === requested ? 'Requested' : '',
      })));
      if (!picked) return;
      await context.workspaceState.update(key, picked.label);
      reload();
    } catch (error) {
      try { await api.window.showErrorMessage('Select Skin failed: ' + String(error)); }
      catch { /* Reporting failure must not escape the command's asynchronous continuation. */ }
    }
  };
  /** Cost: Open or file-build success once; borrow one slot or create one panel. */
  function open(display?: FilePreview): void {
    if (current) {
      current.adapter.reveal();
      if (display) current?.doors.reload(display);
      return;
    }
    const adapter = createPanelAdapter(api,
      api.window.createWebviewPanel('loka.preview', 'Loka Preview', api.ViewColumn.Beside,
        {enableScripts: false, retainContextWhenHidden: true, localResourceRoots: []}),
      {get: () => current, set: value => { current = value; }}, fault);
    createPreview(adapter, {
      admitted, folder: () => folder()?.uri.fsPath, prepare, resolve, directory: dirname, existsSync,
      asWebviewUri: file => adapter.asWebviewUri(file), cspSource: adapter.cspSource,
      identity: randomUUID, clock: {after: (ms, callback) => setTimeout(callback, ms), cancel: clearTimeout},
      output: message => output.appendLine(message), status: report,
      error: message => { void Promise.resolve(api.window.showErrorMessage(message)).catch(fault); }, fault,
    }, doors => adapter.connect(doors), display);
  }
  /** Cost: once per command; admit one local path and post its folder and relative path. */
  const thisFile = (): void => {
    if (!admitted()) { report('Trust the workspace to preview'); return; }
    const workspace = folder();
    if (!workspace) { report('Open a workspace folder'); return; }
    const uri = api.window.activeTextEditor?.document.uri;
    if (uri?.scheme !== 'file' || workspace.uri.scheme !== 'file') { report('Open a local file to preview'); return; }
    const cwd = workspace.uri.fsPath;
    const path = relative(cwd, uri.fsPath);
    if (!inside(path)) {
      report('Open a file inside the first workspace folder'); return;
    }
    build.startFile(cwd, workspace.uri.toString(), path.split(sep).join('/'));
  };
  // Each native event forwards one owner event; each command reads the current slot once.
  // Preview fs ports perform two synchronous existence checks per replacement; path/UUID ports are constant work.
  // Clock ports schedule/cancel at most one Preview timer; message/output sinks write once per publication.
  /** Cost: host once per saved document; test one scope and post at most one event, no catalog rows. */
  const saves = api.workspace.onDidSaveTextDocument(doc => {
    const scope = saveScope(doc.uri);
    if (scope) build.saved(scope);
  });
  const subscriptions = [output, status,
    api.tasks.onDidEndTaskProcess(event => build.ended(event.execution, event.exitCode)),
    api.tasks.onDidEndTask(event => build.taskEnded(event.execution)),
    api.commands.registerCommand('loka.preview.open', () => open()),
    api.commands.registerCommand('loka.preview.build', () => build.start()),
    api.commands.registerCommand('loka.preview.reload', reload),
    api.commands.registerCommand('loka.preview.configure', () => build.start('CONFIGURE')),
    api.commands.registerCommand('loka.preview.selectExample', select),
    api.commands.registerCommand('loka.preview.selectSkin', selectSkin),
    api.commands.registerCommand('loka.preview.thisFile', thisFile),
  ];
  /** Cost: activation shutdown once; unregister saves, dispose the owners and release the remaining subscriptions. */
  return new api.Disposable(() => {
    release(saves, fault);
    selection.dispose();
    build.dispose();
    if (current) {
      const outgoing = current;
      outgoing.adapter.retire();
      try { outgoing.doors.close(); } catch (error) { fault(error); }
    }
    for (const subscription of subscriptions) release(subscription, fault);
  });
}
