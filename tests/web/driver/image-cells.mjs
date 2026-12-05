import assert from 'node:assert/strict';

// Observe both sides of the completion in one script so a frame cannot run between samples.
async function change(client, action) {
  return client.evaluate(`(() => {
    if (!fixture._fixture_image_command(${action})) throw Error('fixture refused action ${action}');
    const before=revoked.slice();
    fixture._fixture_image_flush();
    return [before,revoked.slice()];
  })()`);
}

async function settle(client,index) {
  return client.evaluate(`(async()=>{
    const img=document.images[${index}];
    try { await img.decode(); } catch {}
    await new Promise(requestAnimationFrame);
    const r=img.getBoundingClientRect(),s=getComputedStyle(img);
    return {natural:[img.naturalWidth,img.naturalHeight],size:[r.width,r.height],
      source:img.getAttribute('src'),opacity:s.opacity,display:s.display,visibility:s.visibility,
      fit:s.objectFit,orientation:s.imageOrientation,alt:img.alt,draggable:img.draggable,
      x:r.left,y:r.top};
  })()`);
}

// Read the composited pixel, including CSS visibility and the broken-image fallback.
async function pixel(client,r) {
  const clip={x:r.x,y:r.y,width:1,height:1,scale:1};
  const shot=await client.send('Page.captureScreenshot',{format:'png',clip});
  return client.evaluate(`(async()=>{
    const sample=new Image(); sample.src='data:image/png;base64,${shot.data}'; await sample.decode();
    const ctx=document.createElement('canvas').getContext('2d'); ctx.drawImage(sample,0,0);
    return [...ctx.getImageData(0,0,1,1).data];
  })()`);
}

export async function runImageCells(client,navigate) {
  await navigate('index.html');
  assert.equal(await client.evaluate(`(()=>{
    window.revoked=[]; window.liveAtRevoke=[];
    const revoke=URL.revokeObjectURL.bind(URL);
    URL.revokeObjectURL=url=>{
      revoked.push(url); liveAtRevoke.push([...document.images].some(e=>e.getAttribute('src')===url)); revoke(url);
    };
    fixture._fixture_configure(-900,0); return web.start();
  })()`),0);
  assert.deepEqual(await change(client,0),[[],[]]);
  const good=await settle(client,0),shared=await settle(client,1);
  assert.deepEqual(good.natural,[3,2]); assert.deepEqual(good.size,good.natural);
  assert.deepEqual(shared.size,[30,20]); assert.equal(shared.y,good.y+2);
  assert.equal(shared.source,good.source); assert.match(good.source,/^blob:/);
  assert.equal(good.opacity,'1'); assert.equal(good.visibility,'visible');
  assert.equal(good.alt,''); assert.equal(good.draggable,false); assert.equal(good.orientation,'none');
  assert.equal(shared.fit,'fill'); assert.deepEqual(await pixel(client,shared),[255,0,0,255]);

  assert.deepEqual(await change(client,3),[[],[]]);
  assert.equal((await settle(client,1)).display,'none');
  await client.evaluate("document.images[0].parentElement.style.backgroundColor='rgb(12,34,56)'");
  assert.deepEqual(await change(client,1),[[],[]]);
  const corrupt=await settle(client,0);
  assert.notEqual(corrupt.source,good.source); assert.deepEqual(corrupt.size,[3,2]);
  assert.deepEqual(await pixel(client,corrupt),[12,34,56,255]);
  assert.equal(corrupt.opacity,'0'); assert.deepEqual(corrupt.natural,[0,0]);
  assert.deepEqual(await change(client,6),[[],[corrupt.source]]);
  const replacement=await settle(client,0);
  assert.deepEqual(await pixel(client,replacement),[255,0,0,255]);
  assert.deepEqual(await change(client,2),[[corrupt.source],[corrupt.source,replacement.source]]);
  const blank=await settle(client,0);
  assert.deepEqual(blank.size,[0,0]); assert.equal(blank.source,null);
  await change(client,4);
  const revealed=await settle(client,1);
  assert.equal(revealed.source,good.source); assert.deepEqual(await pixel(client,revealed),[255,0,0,255]);
  const previous=[corrupt.source,replacement.source];
  assert.deepEqual(await change(client,5),[previous,[...previous,good.source]]);
  assert.equal(await client.evaluate('document.images.length'),1);
  await change(client,6);
  const last=await settle(client,0);
  assert.deepEqual(await change(client,7),[[...previous,good.source],[...previous,good.source,last.source]]);
  const oriented=await settle(client,0);
  assert.deepEqual(oriented.size,[16,8],JSON.stringify(oriented));
  const left=await pixel(client,{x:oriented.x+2,y:oriented.y+3});
  const right=await pixel(client,{x:oriented.x+13,y:oriented.y+3});
  assert(left[0]<16 && right[0]>239,JSON.stringify({oriented,left,right}));
  await client.evaluate('web.dispose();web.completed.then(()=>true)');
  assert.deepEqual(await client.evaluate('revoked'),[...previous,good.source,last.source,oriented.source]);
  assert.deepEqual(await client.evaluate('liveAtRevoke'),[false,false,false,false,false]);
  assert.equal(await client.evaluate('document.images.length'),0);
  console.log('ImageView shared source, painted pixels, corrupt replacement, park, retirement and shutdown passed');
}
