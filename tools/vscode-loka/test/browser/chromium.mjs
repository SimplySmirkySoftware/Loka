import {spawn} from 'node:child_process';
import {mkdtemp, realpath, rm, stat} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {isAbsolute, join, relative, resolve, sep} from 'node:path';

// Twin of the contained catalog file map in tests/web/driver/capture.mjs.
function containedPath(root, file) {
  const tail = relative(root, file);
  return tail !== '' && tail !== '..' && !tail.startsWith('..' + sep) && !isAbsolute(tail);
}

export async function buildFileMap(apps, root) {
  const build = await realpath(root);
  const files = new Map();
  for (const app of apps) {
    for (const path of [app.js, app.js.slice(0, -3) + '.wasm']) {
      try {
        const file = await realpath(resolve(build, path));
        if (!containedPath(build, file) || !(await stat(file)).isFile()) throw new Error('Refused file');
        files.set(modulePath(path), file);
      } catch (error) {
        throw new Error('Invalid browser module for ' + app.id + ': ' + error.message);
      }
    }
  }
  return files;
}

export function modulePath(path) {
  return '/' + path.split('/').map(encodeURIComponent).join('/');
}

// Twin of the CDP client and diagnostic filter in tests/web/driver/run.mjs.
const isEducationalDiagnostic=message=>message.params.args.length===1
  && typeof message.params.args[0].value==='string'
  && message.params.args[0].value.startsWith('[scene-update] committed StateBase ');
/** Minimal raw CDP client. Every request has a bounded response deadline. */
class CDP {
  constructor(socket) {
    this.socket=socket; this.next=1; this.pending=new Map(); this.errors=[];
    socket.onmessage=({data})=>{
      const message=JSON.parse(data);
      if(message.id) {
        const pending=this.pending.get(message.id); if(!pending) return;
        clearTimeout(pending.timer); this.pending.delete(message.id);
        if(message.error) pending.reject(new Error(JSON.stringify(message.error)));
        else pending.resolve(message.result);
      } else if(message.method==='Runtime.exceptionThrown'
          || (message.method==='Runtime.consoleAPICalled' && message.params.type==='error'
              && !isEducationalDiagnostic(message)))
        this.errors.push(message);
    };
  }
  static async connect(url) {
    const socket=new WebSocket(url);
    await new Promise((resolve,reject)=>{socket.onopen=resolve;socket.onerror=reject;});
    return new CDP(socket);
  }
  send(method,params={}) {
    const id=this.next++;
    return new Promise((resolve,reject)=>{
      const timer=setTimeout(()=>{this.pending.delete(id);reject(new Error('CDP timeout: '+method));},10000);
      this.pending.set(id,{resolve,reject,timer}); this.socket.send(JSON.stringify({id,method,params}));
    });
  }
  async evaluate(expression) {
    const result=await this.send('Runtime.evaluate',{expression,awaitPromise:true,returnByValue:true});
    if(result.exceptionDetails) throw new Error(JSON.stringify(result.exceptionDetails));
    return result.result.value;
  }
}

// Twin of the headless browser runner in tests/web/driver/run.mjs.
export async function withBrowser(chromium, run) {
  const profile = await mkdtemp(join(tmpdir(), 'loka-shell-chrome-'));
  const child = spawn(chromium, ['--headless', '--no-sandbox', '--disable-gpu', '--remote-debugging-port=0',
    '--user-data-dir=' + profile, 'about:blank'], {stdio: ['ignore', 'ignore', 'pipe']});
  const closed = new Promise(resolve => child.once('close', resolve));
  let client;
  try {
    const browserURL = await new Promise((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error('Chromium startup timeout')), 10000);
      let stderr = '';
      child.stderr.on('data', data => {
        stderr += data;
        const match = stderr.match(/DevTools listening on (ws:\/\/\S+)/);
        if (match) { clearTimeout(timer); resolve(match[1]); }
      });
      child.once('error', reject);
      closed.then(() => { clearTimeout(timer); reject(new Error('Chromium closed')); });
    });
    const origin = browserURL.replace(/^ws:/, 'http:').replace(/\/devtools\/.*$/, '');
    const pages = await (await fetch(origin + '/json/list')).json();
    client = await CDP.connect(pages.find(page => page.type === 'page').webSocketDebuggerUrl);
    await client.send('Runtime.enable');
    await client.send('Page.enable');
    await client.send('Emulation.setDeviceMetricsOverride', {width:800, height:600, deviceScaleFactor:1, mobile:false});
    await run(client);
  } finally {
    client?.socket.close();
    child.kill();
    await closed;
    await rm(profile, {recursive:true, force:true, maxRetries:3});
  }
}
