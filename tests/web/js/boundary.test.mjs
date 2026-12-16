import assert from 'node:assert/strict';
import vm from 'node:vm';
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {readFileSync} from 'node:fs';
const dir=new URL('../../../web/js/',import.meta.url);
const vocab=readFileSync(new URL('style-vocab.js',dir),'utf8');
const expected=JSON.parse(vocab.match(/var LokaWebStyle = (.*);/)[1]).wire;
// Keep the C++ side of the handshake independent of a mutated JS output.
const header=readFileSync(new URL('../../../web/src/WebStyleWire.hpp',import.meta.url),'utf8');
const fingerprint=Number(header.match(/Fingerprint = (0x[\da-f]+)UL/)[1]);
const logs=[];
let rawWidth=7.25, rawAscent=10.2, rawDescent=2.3, lost=false;
const ctx={isContextLost:()=>lost,font:'',fontKerning:'',letterSpacing:'',wordSpacing:'',fontVariantCaps:'',fontStretch:'',
  textRendering:'',direction:'',lang:'',measureText:text=>({width:rawWidth*text.length,fontBoundingBoxAscent:rawAscent,fontBoundingBoxDescent:rawDescent})};
let imports;
const heap=new ArrayBuffer(512);
const context=vm.createContext({TextDecoder,console:{error:s=>logs.push(s)},
  document:{documentElement:{lang:'en'},createElement:()=>({getContext:()=>ctx})},
  navigator:{language:'en'},CSS:{supports:()=>true},
  addToLibrary:lib=>imports=lib, Module:{web:{_complete:()=>{}}},HEAP32:new Int32Array(heap,0,32),HEAPU8:new Uint8Array(heap)});
for(const file of ['style-vocab.js','text.js','library.js']) vm.runInContext(readFileSync(new URL(file,dir),'utf8'),context);
context.WebDOM=imports.$WebDOM;
assert.equal(imports.web_text_admit(fingerprint,expected.count),true,'matching generated sides admit');
assert(context.WebDOM.text);
const style={},el={style:{setProperty:(k,v)=>style[k]=v},setAttribute:()=>{}};
context.WebDOM.resources.set(1,{element:el});
imports.web_set_projected(1,0);
assert.equal(el.style.visibility,'hidden');
imports.web_set_projected(1,1);
assert.equal(el.style.visibility,'visible');
context.HEAP32.set([2,9,1,11,-1,-1,0,-1,0],1);
assert.equal(imports.web_set_text_style(1,4,9),true);
assert.equal(style.font,'10px system-ui');
const before=JSON.stringify(style);
for(const [ptr,count] of [[4,8],[4,10],[3,9],[124,9]]) {
  assert.equal(imports.web_set_text_style(1,ptr,count),false);
  assert.equal(JSON.stringify(style),before);
}
const status=context.LokaWebStyle.webMeasureStatus;
context.HEAPU8.set([97,0,98],160);
const out=100, ascent=104, descent=108;
assert.equal(imports.web_measure(4,160,3,out),status.OK);
assert.equal(context.HEAP32[out/4],22,'exact length includes embedded NUL');
context.HEAPU8.set([0xef,0xbb,0xbf,97],160);
imports.web_set_text(1,160,4);
assert.equal(el.textContent,'\uFEFFa','publication preserves leading U+FEFF');
assert.equal(imports.web_measure(4,160,4,out),status.OK);
assert.equal(context.HEAP32[out/4],15,'standalone range preserves leading U+FEFF');
assert.equal(imports.web_metrics(4,ascent,descent),status.OK);
assert.equal(context.HEAP32[ascent/4],11); assert.equal(context.HEAP32[descent/4],3);
for(const width of [NaN,Infinity,-1,2147483647.1]) {
  rawWidth=width; context.HEAP32[out/4]=123;
  assert.equal(imports.web_measure(4,160,1,out),status.REFUSED);
  assert.equal(context.HEAP32[out/4],123);
}
rawWidth=2147483647;
assert.equal(imports.web_measure(4,160,1,out),status.OK);
assert.equal(context.HEAP32[out/4],2147483647);
lost=true;
context.HEAP32[ascent/4]=123; context.HEAP32[descent/4]=456;
assert.equal(imports.web_metrics(4,ascent,descent),status.REFUSED);
assert.equal(context.HEAP32[ascent/4],123); assert.equal(context.HEAP32[descent/4],456);
assert.equal(imports.web_measure(4,160,1,out),status.REFUSED);
lost=false;
context.HEAP32[1]=1;
assert.equal(imports.web_measure(4,160,1,out),status.PROTOCOL);
assert.equal(imports.web_metrics(4,ascent,descent),status.PROTOCOL);
context.HEAP32[1]=2;
for(const [a,d] of [[-1,2],[0,0],[Infinity,1],[32767,0.1],[NaN,1]]) {
  rawAscent=a; rawDescent=d;
  // Fresh service ensures the metric probe is not a cached successful key.
  context.WebDOM.text=context.LokaWebText.admit(fingerprint,expected.count,
    context.document,context.navigator,context.CSS,()=>{});
  if(context.WebDOM.text) {
    assert.equal(imports.web_metrics(4,ascent,descent),status.REFUSED);
    assert.equal(context.HEAP32[ascent/4],123); assert.equal(context.HEAP32[descent/4],456);
  }
}
rawAscent=10; rawDescent=2;
assert.equal(imports.web_text_admit(fingerprint,expected.count),true);
context.WebDOM.resources.clear();
imports.web_set_projected(1,0);
imports.web_set_projected(1,1);
assert.equal(el.style.visibility,'visible','released token is a no-op');
assert.equal(context.WebDOM.resources.size,0);
assert.equal(imports.web_set_text_style(1,4,9),true,'a released token is a no-op, not a protocol refusal');
imports.web_completed(); assert.equal(context.WebDOM.text,null);
assert.equal(imports.web_text_admit(fingerprint^1,expected.count),false);
assert.equal(context.WebDOM.text,null);
assert.deepEqual(logs,['[web-text] refused: wire']);
console.log('boundary JS: admission, projection refusal, completion release passed (mock DOM; not browser evidence)');
// Deterministic DOM seam: native read-back differs from the requested origin.
const scrollStyle={},contentStyle={};
let sx=0,sy=0,box=true,writes=0,nativeEnd=19.8;
const scrollElement={style:scrollStyle,scrollHeight:101,clientHeight:80,getClientRects:()=>box?[{}]:[],
  get scrollLeft(){return sx},set scrollLeft(value){++writes;sx=Math.min(value,9.8)},
  get scrollTop(){return sy},set scrollTop(value){++writes;sy=Math.min(value,nativeEnd)}};
context.WebDOM.resources.set(3,{kind:3,element:scrollElement,content:{style:contentStyle}});
assert.equal(imports.web_commit_scroll(3,5,6,100,80,1,200,300,12,22,0,0,100,104),0);
assert.equal(context.HEAP32[25],10);assert.equal(context.HEAP32[26],20);
assert.equal(scrollStyle.left,'5px');assert.equal(contentStyle.height,'300px');
const oldWrites=writes;
assert.equal(imports.web_commit_scroll(3,5,6,100,80,1,200,300,10,20,0,0,100,104),0);
assert.equal(writes,oldWrites,'rounded read-back converges without another native assignment');
scrollElement.scrollHeight=100;
sy=19.6;
assert.equal(imports.web_commit_scroll(3,5,6,100,80,1,200,300,10,0,1,0,100,104),0);
assert.equal(sy,19.8,'End sets the native value within the final rounded bin');
scrollElement.scrollHeight=101;
sy=0;
assert.equal(imports.web_commit_scroll(3,5,6,100,80,1,200,300,10,0,1,0,100,104),0);
assert.equal(sy,19.8);
assert.equal(context.HEAP32[26],20,'End reports the rounded setter readback');
// CSSOM dimensions are integers. At fractional zoom the native edge can
// lie past their difference, even in the next rounded bin.
scrollElement.scrollHeight=100;
context._web_reported_scroll_y=rounded=>rounded;
for(nativeEnd of [20.4,20.7]) {
  sy=0;
  scrollElement.scrollTop=scrollElement.scrollHeight;
  const physicalEnd=sy;
  sy=0;
  assert.equal(imports.web_commit_scroll(3,5,6,100,80,1,200,300,10,0,1,0,100,104),0);
  assert.equal(sy,physicalEnd,'End reaches the same physical position as native saturation');
  const reported=Math.round(physicalEnd);
  assert.equal(context.HEAP32[26],reported);
  assert.equal(imports.web_commit_scroll(3,5,6,100,80,1,200,300,10,reported,0,1,100,104),0);
  assert.equal(sy,physicalEnd,'ordinary replay preserves the physical bottom');
}
assert.equal(imports.web_commit_scroll(3,5,6,100,80,1,200,300,10,20,0,0,100,104),0);
const explicitOrigin=sy;
scrollElement.scrollHeight=80;
nativeEnd=0.7;
scrollElement.scrollTop=scrollElement.scrollHeight;
assert.equal(imports.web_commit_scroll(3,5,6,100,80,1,200,300,10,0,0,0,100,104),0);
assert.deepEqual([explicitOrigin,sy],[20,0],'explicit Origin and Top move off their fractional edges');
nativeEnd=32768;
sy=nativeEnd;
context._web_reported_scroll_y=rounded=>{assert.equal(rounded,32768);return 32767};
assert.equal(imports.web_commit_scroll(3,0,0,100,0,0,100,32767,10,32767,0,1,100,104),0);
assert.equal(sy,32768,'replay preserves the native position that reports the requested Y');
assert.equal(imports.web_commit_scroll(3,0,0,100,0,0,100,32767,10,32767,0,0,100,104),0);
assert.equal(sy,32767,'explicit Origin compares the rounded native position');
box=false;
const styles=JSON.stringify([scrollStyle,contentStyle]);
context.HEAP32[25]=123;context.HEAP32[26]=456;
assert.equal(imports.web_commit_scroll(3,0,0,0,0,0,0,0,0,0,0,0,100,104),1);
assert.equal(JSON.stringify([scrollStyle,contentStyle]),styles);
assert.deepEqual(Array.from(context.HEAP32.slice(25,27)),[123,456]);
assert.equal(imports.web_commit_scroll(999,0,0,0,0,0,0,0,0,0,0,0,100,104),2);
box=true;sy=NaN;
assert.equal(imports.web_commit_scroll(3,0,0,0,0,0,0,0,0,NaN,0,0,100,104),2);
assert.deepEqual(Array.from(context.HEAP32.slice(25,27)),[123,456]);
assert.equal(scrollStyle.width,'0px','invalid readback follows geometry writes');
// Exercise the actual creation listener, not a reimplementation of its sampling.
const elements=[]; const events=[];
context.document.createElement=()=>{
  const e={style:{setProperty(){}},dataset:{},children:[],scrollLeft:0,scrollTop:0,
    appendChild(child){this.children.push(child);child.parent=this},
    addEventListener(name,listener,options){this.listener=listener;this.event=name;assert.equal(options.passive,true)},
    removeEventListener(){this.listener=null},remove(){this.removed=true}};
  elements.push(e);return e;
};
context.Module._web_scroll=(...args)=>events.push(args);
const parent={appendChild(){}};
context.WebDOM.resources.set(4,{kind:0,element:parent});
assert.equal(imports.web_create(3,5,4,100,104),1);
const scroller=context.WebDOM.resources.get(5);
assert.equal(context.WebDOM.parent(5),scroller.content);
scroller.element.scrollLeft=2.6;scroller.element.scrollTop=7.2;scroller.listener();
scroller.element.scrollTop=31.7;scroller.listener();
assert.deepEqual(events,[[5,3,7],[5,3,32]],'listener samples current offsets for every delivery');
assert(scroller.content.style.cssText.includes('overflow:clip'));
imports.web_release(5);assert.equal(scroller.element.listener,null);assert.equal(scroller.element.removed,true);
console.log('scroll adapter: applied read-back, BOXLESS no-write, protocol out preservation, live sampling passed');
for(const parentFirst of [true,false]) {
  context.WebDOM.resources.set(40,{kind:0,element:{appendChild(){}}});
  assert.equal(imports.web_create(3,41,40,100,104),1);
  assert.equal(imports.web_create(1,42,41,100,104),1);
  const scrollRow=context.WebDOM.resources.get(41),child=context.WebDOM.resources.get(42);
  const order=parentFirst?[41,42]:[42,41];
  assert.equal(imports.web_release(order[0]),0);
  assert(context.WebDOM.resources.has(order[1]),'other token retains its independent obligation');
  assert.equal(imports.web_release(order[1]),0);
  assert(scrollRow.element.removed && child.element.removed);
  context.WebDOM.resources.delete(40);
}
console.log('scroll adapter: parent-first and child-first release passed');

for (const [name, index] of [[undefined,0],['web',0],['win32',1],['macos',2],['classic',3],
  ['Web',0],['Win32',0],['MACOS',0],['CLASSIC',0],['unknown',0],['constructor',0],['toString',0],['__proto__',0],['',0],
  [1,0],[null,0],[{},0],[['macos'],0],[true,0]]) {
  context.Module.lokaSkin=name;
  assert.equal(imports.web_skin(),index,'skin resolved at pull: '+String(name));
}
console.log('skins: names, fallback and pull-time option passed');

// Pull stores only module state: even reading document is forbidden here.
const savedDocument=context.document;
context.document=new Proxy({}, {get(){throw Error('skin pull touched document')}});
for(const [name,index] of [['macos',2],['classic',3],['web',0]]) {
  context.Module.lokaSkin=name;
  assert.equal(imports.web_skin(),index);
  assert.equal(context.WebDOM.skin,index);
}
context.document=savedDocument;
assert.deepEqual(Array.from(imports.web_skin__deps),['$WebDOM']);
// Discriminating paint values; no browser defaults can mask a missing write.
context.Module.lokaSkin='macos';imports.web_skin();
const own=new Map(), sibling=new Map([['--loka-text','unrelated']]);
const element={style:{setProperty:(k,v)=>own.set(k,v),removeProperty:k=>own.delete(k)}};
context.WebDOM.resources.set(80,{element,kind:4});
context.WebDOM.resources.set(81,{element:{style:sibling},kind:2});
for(let repeat=0;repeat<2;++repeat) {
  imports.web_set_enabled(80,0);
  assert.equal(element.disabled,true);
  assert.equal(own.get('--loka-text'),'#a9a9a9');
}
for(let repeat=0;repeat<2;++repeat) {
  imports.web_set_enabled(80,1);
  assert.equal(element.disabled,false);
  assert.equal(own.has('--loka-text'),false);
}
assert.deepEqual([...sibling],[['--loka-text','unrelated']]);
imports.web_set_enabled(999,0);
console.log('skin pull has no document access; disabled variable is own-element and idempotent');

// Build real mapping-skewed schemas using the generator; admission must refuse
// before canvas/service or resource creation, even though the text fields agree.
for (const mutation of ['reorder','rename']) {
  const generated=spawnSync('python3',['-c',`
import importlib.util, json
from pathlib import Path
root=Path.cwd()
spec=importlib.util.spec_from_file_location('g',root/'tools/ci/gen_style_vocab.py')
g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
v=json.loads((root/'tools/style-vocab.json').read_text())
if '${mutation}' == 'reorder': v['webSkins'][1:3]=reversed(v['webSkins'][1:3])
else: v['webSkins'][1]['name']='renamed'
print(g.generate_web(v))
`],{cwd:fileURLToPath(new URL('../../../',import.meta.url)),encoding:'utf8'});
  assert.equal(generated.status,0,generated.stderr);
  vm.runInContext(generated.stdout,context);
  context.WebDOM.resources.clear();context.WebDOM.text=null;
  assert.equal(imports.web_text_admit(fingerprint,expected.count),false,'skin '+mutation+' skew refuses');
  assert.equal(context.WebDOM.text,null);
  assert.equal(context.WebDOM.resources.size,0);
}
console.log('skins: generated reorder/rename skew refused before resources');

// Restore canonical vocabulary after the skew-admission controls.
vm.runInContext(vocab,context);
vm.runInContext(readFileSync(new URL('text.js',dir),'utf8'),context);
context.document.body={appendChild(){}};
context.ResizeObserver=class {observe(){} disconnect(){}};
context.WebDOM.contentBox=()=>[220,240];
context.document.createElement=tag=>{
  const properties=new Map();
  const style={setProperty:(k,v)=>properties.set(k,v),removeProperty:k=>properties.delete(k),
    getPropertyValue:k=>properties.get(k)??''};
  Object.defineProperty(style,'cssText',{set(){properties.clear()}});
  return {tag,style,properties,dataset:{},appendChild(){},addEventListener(){},removeEventListener(){},remove(){}};
};
for(const [skin,index] of [['web',0],['win32',1],['macos',2],['classic',3]]) {
  context.Module.lokaSkin=skin;imports.web_skin();
  const look=context.LokaWebStyle.skinLook[index];
  for(const [kind,paint] of [[0,look.root],[2,look.button],[4,look.cell],[5,look.button]]) {
    const token=100+kind;
    assert.equal(imports.web_create(kind,token,100,100,104),1);
    const row=context.WebDOM.row(token);
    assert.equal(row.element.tag,kind===0?'div':kind===5?'select':'button');
    for(const [key,value] of Object.entries(paint)) assert.equal(row.element.properties.get(key),value);
    if(kind===0) assert.equal(row.element.properties.has('color-scheme'),skin!=='web');
    else {
      for(const enabled of [0,0,1,1]) {
        imports.web_set_enabled(token,enabled);
        assert.equal(row.element.style.getPropertyValue('--loka-text'),enabled?'':look.disabledText);
        for(const [key,value] of Object.entries(paint)) assert.equal(row.element.properties.get(key),value);
      }
    }
  }
}
console.log('all skins: root/Button/Cell creation paints after cssText; repeated enabled projection preserves paint');
context.WebDOM.text={environment:()=>({applyToElement(){}})};
context.HEAP32.set([2,9,1,12,0,0,0,0,0],1);
for(const [color,css] of [[0,'var(--loka-text)'],[1,'var(--loka-text)'],[2,'var(--loka-secondary)'],[3,'black']]) {
  context.HEAP32[1+expected.fields.color]=color;
  assert.equal(imports.web_set_text_style(104,4,9),true);
  assert.equal(context.WebDOM.row(104).element.style.color,css);
}
// Changing the factory option after pull cannot repaint later-created roots.
context.Module.lokaSkin='macos';imports.web_skin();context.Module.lokaSkin='classic';
assert.equal(imports.web_create(0,200,0,100,104),1);
assert.equal(context.WebDOM.row(200).element.style.getPropertyValue('background'),'#ececec');

// Popup helpers own only one select's options; failures are never caught here.
const popup={options:[],selectedIndex:0,
  appendChild(option){this.options.push(option);},remove(index){this.options.splice(index,1);}};
const make=context.document.createElement;
context.document.createElement=()=>({textContent:'',disabled:false});
context.WebDOM.resources.set(300,{kind:5,element:popup});
imports.web_set_option_count(300,3);
const options=popup.options.slice();
context.HEAPU8.set(new TextEncoder().encode('<b>'),160);
imports.web_set_option(300,1,160,3);
assert.equal(popup.options[1].textContent,'<b>');
imports.web_clear_option(300,1);
assert.equal(popup.options[1].textContent,'');assert(popup.options[1].disabled);
imports.web_set_option(300,1,160,3);
assert.equal(popup.options[1].disabled,false);
imports.web_set_option_count(300,3);
assert(options.every((o,i)=>o===popup.options[i]));
imports.web_set_selected(300,1,2);assert.equal(popup.selectedIndex,2);
imports.web_set_selected(300,0,0);assert.equal(popup.selectedIndex,2);
assert.equal(context.WebDOM.row(300).selected,undefined);
for(const token of [999,104]) {
  imports.web_set_option_count(token,2);imports.web_set_option(token,0,160,3);
  imports.web_clear_option(token,0);imports.web_set_selected(token,1,0);
}
for(const index of [-2,3,40000,0.5]) {
  imports.web_set_option(300,index,160,3);imports.web_clear_option(300,index);
  imports.web_set_selected(300,1,index);
}
imports.web_set_option(300,1,512,1);
assert.equal(popup.options[1].textContent,'<b>');assert.equal(popup.selectedIndex,2);
for(const count of [-1,32768,0.5]) imports.web_set_option_count(300,count);
assert.equal(popup.options.length,3);
imports.web_set_option_count(300,1);assert.equal(popup.options[0],options[0]);
context.document.createElement=()=>{throw Error('allocation');};
assert.throws(()=>imports.web_set_option_count(300,2),/allocation/);
context.document.createElement=make;
imports.web_set_selected(300,1,-1);assert.equal(popup.selectedIndex,-1);
console.log('Popup helpers: count/identity, literal label, clear/recover, seat transitions, invalid no-ops, fatal exception passed');

// Exercise the production listener, including all three listener teardown paths.
let listener,removed=[];
const create=context.document.createElement;
context.document.createElement=tag=>{
  const element=create(tag);
  element.addEventListener=(event,fn)=>{listener=fn;};
  element.removeEventListener=(event)=>removed.push(event);
  return element;
};
assert.equal(imports.web_create(5,301,200,100,104),1);
const popupRow=context.WebDOM.row(301);
assert.equal(popupRow.event,'change');assert.equal(popupRow.element.style.appearance,undefined);
popupRow.element.options=[{},{}];
imports.web_set_selected(301,1,0);
let delivered;
context.Module.web.select=(token,candidate)=>{delivered=[token,candidate,popupRow.element.selectedIndex];};
popupRow.element.selectedIndex=1;listener();assert.deepEqual(delivered,[301,1,0]);
imports.web_set_selected(301,0,0);
popupRow.element.selectedIndex=1;listener();assert.deepEqual(delivered,[301,1,1]);
imports.web_revoke(301);assert.deepEqual(removed,['change']);
assert.equal(imports.web_create(5,302,200,100,104),1);
imports.web_release(302);assert.deepEqual(removed,['change','change']);
context.WebDOM.hidden=()=>{throw Error('creation failure');};
assert.equal(imports.web_create(5,303,200,100,104),0);
assert.deepEqual(removed,['change','change','change']);
console.log('Popup listener: candidate capture, controlled restore, uncontrolled native value and teardown paths passed');

const apiModule={_web_select:(token,index)=>[token,index],_web_dispose(){}};
vm.runInNewContext(readFileSync(new URL('api.js',dir),'utf8'),{Module:apiModule});
assert.deepEqual(apiModule.web.select(-1,65536),[4294967295,65536]);
apiModule.web.dispose();assert.equal(apiModule.web.select(1,0),4);
console.log('Popup API: unsigned token, full integer payload and closed refusal passed');
