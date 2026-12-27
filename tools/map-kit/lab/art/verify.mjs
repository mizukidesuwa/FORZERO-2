// @ts-check
import assert from 'node:assert/strict';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { open } from '../browser.mjs';

const source=join(import.meta.dirname,'dist');
const output=resolve(import.meta.dirname,'../../dist-v2/geometry/art');
const doc=JSON.parse(await readFile(join(source,'courtyard.gltf'),'utf8'));
const browser=await open();
const {call,evaluate,wait,shot,resize}=browser;
const selector='document.querySelector("#stage")';
const label='document.querySelector("#status").textContent';
const caption='document.querySelector("#badge").textContent';
/** @param {string} target */
const click=target=>evaluate('document.querySelector('+JSON.stringify(target)+').click()');
/** @param {string} name */
const capture=async name=>{
  const state=await evaluate('({issues,errors:document.querySelector("canvas").getContext("webgl2").getError(),overflow:document.body.scrollWidth>innerWidth, network:performance.getEntriesByType("resource").filter(r=>r.name.startsWith("http")).length})');
  assert.deepEqual(state,{issues:[],errors:0,overflow:false,network:0});
  await shot(join(output,name+'.png'));
};
try {
  await mkdir(output,{recursive:true});
  await browser.navigate(pathToFileURL(join(source,'index.html')).href,selector+'?.dataset.ready');
  assert.deepEqual(await evaluate('Array.from(document.querySelectorAll("em"),e=>e.textContent)'),['144 面','1068 面','376 面']);
  await capture('compare');
  await call('Runtime.evaluate',{expression:'document.documentElement.requestFullscreen()',userGesture:true,awaitPromise:true});
  await wait('document.fullscreenElement');
  await capture('fullscreen');
  await evaluate('document.exitFullscreen()');
  await click('[data-mode="focus"]');
  await click('#light');
  await capture('evening');
  await click('#wire');await click('#back');await click('#reset');
  await click('[data-mode="row"]');
  await capture('instances');
  const close=await evaluate(caption);
  await call('Input.dispatchMouseEvent',{type:'mouseWheel',x:500,y:360,deltaX:0,deltaY:500});
  await wait(caption+' !== '+JSON.stringify(close));
  const far=await evaluate(caption);
  assert.match(far,/远景 9 把/);
  await resize(390,844,true);
  await click('[data-index="1"]');
  await wait(selector+'.dataset.mode==="focus"');
  await call('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[{x:150,y:270}]});
  await call('Input.dispatchTouchEvent',{type:'touchMove',touchPoints:[{x:208,y:292}]});
  await call('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]});
  await capture('portrait');
  await resize(844,390,true);
  await capture('landscape');

  const {root}=await call('DOM.getDocument');
  const {nodeId}=await call('DOM.querySelector',{nodeId:root.nodeId,selector:'#file'});
  await call('DOM.setFileInputFiles',{nodeId,files:[join(source,'courtyard.glb')]});
  await wait(label+'.startsWith("C") && '+label+'.includes("1068 面")');
  // A real embedded texture, then a rejected remote URI. Never fetch an external resource.
  await evaluate(`globalThis.sendModel=(uri)=>{
    const g=${JSON.stringify(doc)};
    g.images=[{uri}]; g.textures=[{source:0}]; g.materials[0].pbrMetallicRoughness.baseColorTexture={index:0};
    const list=new DataTransfer();
    list.items.add(new File([JSON.stringify(g)],'test.gltf',{type:'model/gltf+json'}));
    const input=document.querySelector('#file');
    input.files=list.files;
    input.dispatchEvent(new Event('change'));
  };
  const tile=document.createElement('canvas');tile.width=tile.height=2;
  const brush=tile.getContext('2d');brush.fillStyle='white';brush.fillRect(0,0,2,2);
  sendModel(tile.toDataURL('image/png'))`);
  await wait(label+'.includes("1 贴图")');
  await evaluate('sendModel("https://example.org/untrusted.png")');
  await wait(label+'.includes("未替换")');
  await click('[data-index="2"]');
  assert.match(await evaluate(label),/1 贴图/);
  await capture('restored');
  await writeFile(join(output,'results.json'),JSON.stringify({close,far,imported:await evaluate(label),network:0,issues:[]},null,2));
  console.log('Art checks passed for three local assets, LOD, touch layouts, offline import and failed replacement.');
} catch(error) {
  await shot(join(output,'failure.png')).catch(()=>{});
  throw error;
} finally {
  await browser.close();
}
