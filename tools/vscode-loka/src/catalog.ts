/** Completed catalog facts; array order is the producer's default preference. */
export type App = Readonly<{id: string; name: string; target: string; exportName: string; sourceDir: string; js: string; source?: string}>;
export type Diagnostic = Readonly<{kind: 'missing' | 'malformed' | 'unsupported' | 'empty' | 'unreadable' | 'selection'; message: string}>;
export type Catalog = Readonly<{kind: 'catalog'; version: 1 | 2; skins?: readonly string[]; apps: readonly App[]}>;

const previewFilename = /^[A-Za-z0-9_]+[.]cpp$/;

/** Cost: preparation once; scan each path's components, with the producer's lexical bases. */
function relativePath(value: string): boolean {
  return !value.startsWith('/') && !value.startsWith('~')
    && !/^[A-Za-z]:/.test(value) && !value.includes('\\') && !value.includes('$<')
    && !value.split('/').includes('..');
}
/** Cost: one input; one diagnostic value, no retained state. */
function invalid(kind: Diagnostic['kind']): Diagnostic {
  return {kind, message: kind === 'selection' ? 'Selected example is absent; use Select Example'
    : 'Web catalog ' + kind + '; run Configure'};
}
/** Pure synchronous decoder. Cost: one JSON file per admitted preparation, linear in bytes and rows. */
export function decodeCatalog(text: string): Catalog | Diagnostic {
  let value: unknown;
  try { value = JSON.parse(text); } catch { return invalid('malformed'); }
  if (!value || typeof value !== 'object' || Array.isArray(value)) return invalid('malformed');
  const doc = value as Record<string, unknown>;
  if (typeof doc.version !== 'number') return invalid('malformed');
  if (doc.version !== 1 && doc.version !== 2) return invalid('unsupported');
  if (!Array.isArray(doc.apps)) return invalid('malformed');
  const skins = doc.skins;
  if (skins !== undefined && (!Array.isArray(skins) || skins[0] !== 'web'
      || !skins.every(name => typeof name === 'string') || new Set(skins).size !== skins.length)) {
    return invalid('malformed');
  }
  const apps: App[] = [], seen = new Set<string>(), sources = new Set<string>();
  for (const raw of doc.apps) {
    if (!raw || typeof raw !== 'object' || Array.isArray(raw)) return invalid('malformed');
    const row = raw as Record<string, unknown>;
    if (!['id', 'name', 'target', 'exportName', 'sourceDir', 'js'].every(key => typeof row[key] === 'string')) return invalid('malformed');
    const app = row as App;
    if (app.target.length === 0 || /[^A-Za-z0-9_]/.test(app.target)) return invalid('malformed');
    if (!/^[A-Za-z_]/.test(app.exportName) || /[^A-Za-z0-9_]/.test(app.exportName)) return invalid('malformed');
    if (app.id !== app.target) return invalid('malformed');
    if (seen.has(app.id)) return invalid('malformed');
    if (!relativePath(app.sourceDir)) return invalid('malformed');
    if (doc.version === 1) {
      if (!app.sourceDir.startsWith('example/') || app.sourceDir.length <= 8) return invalid('malformed');
    } else if (app.sourceDir !== '.' && app.sourceDir.split('/').some(part => part === '' || part === '.')) {
      return invalid('malformed');
    }
    if (!relativePath(app.js) || !app.js.endsWith('.js')) return invalid('malformed');
    // The v2 producer gives each target its own directory; the webview is granted that directory.
    if (doc.version === 2 && app.js !== 'loka-web/' + app.target + '/' + app.exportName + '.js') return invalid('malformed');
    const source = row.source;
    if (source !== undefined) {
      const prefix = previewPrefix(app.sourceDir);
      if (typeof source !== 'string' || !relativePath(source) || !source.startsWith(prefix)
          || !previewFilename.test(source.slice(prefix.length)) || sources.has(source)) return invalid('malformed');
      sources.add(source);
    }
    seen.add(app.id);
    apps.push(Object.freeze({id: app.id, name: app.name, target: app.target,
      exportName: app.exportName, sourceDir: app.sourceDir, js: app.js, ...(source === undefined ? {} : {source})}));
  }
  return apps.length ? Object.freeze({kind: 'catalog' as const, version: doc.version, apps: Object.freeze(apps),
    ...(skins === undefined ? {} : {skins: Object.freeze(skins)})}) : invalid('empty');
}
/** Expected filesystem failures never enter an owner's mailbox. Caller admits trust first.
 * Cost: preparation once; one synchronous read then one decode, no cache. */
export function readCatalog(file: string, read: (file: string) => string): Catalog | Diagnostic {
  let text: string;
  try { text = read(file); } catch (error) {
    return invalid(error && typeof error === 'object' && 'code' in error && error.code === 'ENOENT' ? 'missing' : 'unreadable');
  }
  return decodeCatalog(text);
}
/** Cost: Build/replacement once; scan this completed catalog only, preserving its order. */
export function currentExample(catalog: Catalog, identity: string | undefined): App | Diagnostic {
  if (!catalog.apps.length) return invalid('empty');
  if (!identity) return catalog.apps[0];
  return catalog.apps.find(app => app.id === identity) ?? invalid('selection');
}

function previewPrefix(owner: string): string {
  return owner === '.' ? 'previews/' : owner + '/previews/';
}

const repositoryFile = /^(example(?:\/[^/]+)+)\/(src|previews)\/([^/]*)\.(h|hpp|cpp)$/;
const outsideFile = /^(?:(.+)\/)?(src|previews)\/([^/]*)\.(h|hpp|cpp)$/s;

/** Cost: one admitted editor command; match the normalized workspace-relative path
 * and scan this catalog's rows once. Disk existence belongs to the caller. */
export function previewForFile(catalog: Catalog, file: string) {
  const match = (catalog.version === 1 ? repositoryFile : outsideFile).exec(file);
  if (!match) return {kind: 'unrelated'} as const;
  const [, sourceDir = '.', directory, stem, extension] = match;
  if (directory === 'previews' && extension !== 'cpp') return {kind: 'unrelated'} as const;
  const filename = stem + '.cpp';
  if (!previewFilename.test(filename)) return {kind: 'invalidName'} as const;
  const expected = previewPrefix(sourceDir) + filename;
  const app = catalog.apps.find(row => row.sourceDir === sourceDir && row.source === expected);
  return app ? {kind: 'found', app} as const : {kind: 'unregistered', expected} as const;
}
