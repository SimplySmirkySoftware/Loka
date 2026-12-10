import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import vm from 'node:vm';

let imports;
const heap=Uint8Array.of(99,1,2,3,99), created=[], revoked=[];
const context=vm.createContext({Blob,HEAPU8:heap,addToLibrary:lib=>imports=lib,URL:{
  createObjectURL(blob){ created.push(blob); return 'blob:'+created.length; },
  revokeObjectURL(url){ revoked.push(url); }
}});
vm.runInContext(readFileSync(new URL('../../../web/js/library.js',import.meta.url),'utf8'),context);
context.WebDOM=imports.$WebDOM;
context.WebPictures=imports.$WebPictures;
const first=imports.web_image_create(1,3,1),second=imports.web_image_create(0,1,2);
heap.fill(0);
assert.deepEqual([...new Uint8Array(await created[0].arrayBuffer())],[1,2,3]);
assert.deepEqual(created.map(b=>b.type),['image/png','image/gif']);
assert.notEqual(first,second);
const handlers=new Map();
const element={style:{},src:null,currentSrc:'',naturalWidth:0,complete:false,
  getAttribute(){return this.src;},removeAttribute(){this.src=null;},
  addEventListener(event,fn){assert(!handlers.has(event));handlers.set(event,fn);},
  removeEventListener(event,fn){assert.equal(handlers.get(event),fn);handlers.delete(event);}};
context.WebDOM.resources.set(17,{element});
imports.web_set_image(17,first,0);
assert.deepEqual([element.style.objectFit,element.style.objectPosition],['none','0 0']);
const late=handlers.get('load');
for (const [fit,name] of [[1,'contain'],[2,'cover'],[3,'fill']]) {
  imports.web_set_image(17,first,fit);
  assert.deepEqual([element.style.objectFit,element.style.objectPosition], [name,'center']);
  assert.equal(handlers.get('load'),late);
}
imports.web_set_image(17,second,2);
Object.assign(element,{complete:true,naturalWidth:3,currentSrc:element.src});
element.style.visibility='hidden';
late(); assert.equal(element.style.opacity,'0');
handlers.get('load')(); assert.equal(element.style.opacity,'1'); assert.equal(element.style.visibility,'hidden');
element.naturalWidth=0; handlers.get('error')(); assert.equal(element.style.opacity,'0');
imports.web_set_image(17,second,3); assert.equal(element.style.opacity,'0');
imports.web_set_image(17,0,3);
assert.equal(handlers.size,0); assert.equal(element.src,null); assert.deepEqual(revoked,[]);
imports.web_image_dispose(first); imports.web_image_dispose(second);
assert.equal(context.WebPictures.urls.size,0);
context.WebPictures.urls.set=()=>{throw Error('publication refused');};
assert.equal(imports.web_image_create(0,1,3),0);
assert.deepEqual(revoked,['blob:1','blob:2','blob:3']);
console.log('Picture byte snapshot, MIME, rollback, fit, listener identity, failed render and clear passed');
