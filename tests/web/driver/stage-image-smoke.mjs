// Stage the browser fixture as the selected module for the VS Code T2 smoke.
// Cost: one test launch, copy one generated JS/Wasm pair into a fresh directory.
import {appendFile,copyFile,mkdtemp,writeFile} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

const source=process.argv[2] ?? 'build/wasm/testing/web';
const directory=await mkdtemp(join(tmpdir(),'loka-image-smoke-'));
for (const ext of ['js','wasm'])
  await copyFile(join(source,'LokaWebCounter.'+ext),join(directory,'LokaImageSmoke.'+ext));
await appendFile(join(directory,'LokaImageSmoke.js'),`
async function LokaImageSmoke(options) {
  const m=await LokaWebCounter(options);
  m._fixture_configure(-900,0);
  return {web:{...m.web,start() {
    const status=m.web.start();
    if (status===0) {
      if (!m._fixture_image_command(0)) throw Error('Image fixture refused');
      m._fixture_image_flush();
    }
    return status;
  }}};
}
`);
const id='LokaImageSmoke';
await writeFile(join(directory,'loka-web-apps.json'),JSON.stringify({version:1,apps:[
  {id,target:id,exportName:id,name:'ImageView smoke',sourceDir:'example/ImageSmoke',js:id+'.js'}
]}));
console.log(directory);
