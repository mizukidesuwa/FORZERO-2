import { openTestBrowser } from '../scripts/browser-runner.mjs';
import { setTimeout as sleep } from 'node:timers/promises';
import { writeFile, mkdir } from 'node:fs/promises';
import { pathToFileURL } from 'node:url';
import { resolve } from 'node:path';
import assert from 'node:assert/strict';
export async function open() {
  const {rpc,close}=await openTestBrowser({hardwarePreferred:process.env.FORZERO_BROWSER_GPU!=='software',timeoutMs:80000,launchArgs:['--enable-precise-memory-info']});
  const {browserContextId}=await rpc('Target.createBrowserContext',{disposeOnDetach:true});
  const {targetId}=await rpc('Target.createTarget',{url:'about:blank',browserContextId});
  const {sessionId}=await rpc('Target.attachToTarget',{targetId,flatten:true});
  const call=(method,params={})=>rpc(method,params,sessionId);
  const evaluate=async expression=>{
    const r=await call('Runtime.evaluate',{expression,awaitPromise:true,returnByValue:true});
    if(r.exceptionDetails)throw Error(r.exceptionDetails.exception?.description??r.exceptionDetails.text);
    return r.result.value;
  };
  await call('Page.enable');
  await call('Page.addScriptToEvaluateOnNewDocument',{source:`
    window.issues=[];window.fail=e=>issues.push(String(e?.stack??e));
    addEventListener('error',e=>fail(e.error??e.message));
    addEventListener('unhandledrejection',e=>fail(e.reason));
    const report=console.error;
    console.error=(...args)=>{fail(args.join(' '));report(...args)};
  `});
  const resize=async (width=1280,height=720,mobile=false)=>{
    await call('Emulation.setDeviceMetricsOverride',{width,height,mobile,deviceScaleFactor:1});
    await call('Emulation.setTouchEmulationEnabled',{enabled:mobile,maxTouchPoints:5});
  };
  const wait=async (expr,timeout=18000)=>{
    const end=Date.now()+timeout;
    while(Date.now()<end) {
      // A dashboard click or F2 can replace the document during this read.
      // Retry only the readiness probe, never replay the input.
      const {ok,error}=await evaluate('({ok:Boolean('+expr+'),error:globalThis.issues?.[0]})').catch(err=>{
        if(!/^(Inspected target navigated or closed|Execution context was destroyed\.?|Cannot find context with specified id)$/.test(err.message))throw err;
        return {ok:false};
      });
      if(error)throw Error(error);
      if(ok)return;
      await sleep(80);
    }
    throw Error('Timeout '+expr+' '+await evaluate('document.body.innerText.slice(0,350)'));
  };
  const navigate=async (url,ready='globalThis.__SIX_READY__')=>{
    const {errorText}=await call('Page.navigate',{url});
    if(errorText)throw Error(url+' '+errorText);
    await wait('location.href==='+JSON.stringify(new URL(url).href)+' && ('+ready+')',40000);
    await sleep(400);
    await wait('document.readyState==="complete"');
  };
  const shot=async path=>{
    const {data}=await call('Page.captureScreenshot',{format:'png'});
    await writeFile(path,Buffer.from(data,'base64'));
  };
  await resize();
  return {call,evaluate,wait,navigate,resize,shot,close};
}

export async function smoke(query='?weather=day',name='day',url) {
  const browser=await open();
  const {evaluate,shot,navigate,call,wait}=browser;
  const dir='dist-v2/six/drive';
  await mkdir(dir,{recursive:true});
  try {
    await navigate(url??pathToFileURL(resolve('dist-v2/six/native/index.html')).href+query);
    await shot(dir+'/'+name+'.png');
    const stats=()=>evaluate(`(()=>{const f=__FORZERO__,r=f.race.rider;return {campus:f.activeCampus,vehicle:r.vehicle,p:r.position,speed:r.speed,heading:r.heading,first:__SIX_READY__,frame:window.__SIX_FRAME__,phase:f.race.phase,gl:f.canvas.getContext('webgl2').getError(),issues:issues.slice(0,1)}})()`);
    const start=await stats();
    const key=(type,key)=>call('Input.dispatchKeyEvent',{type,code:'Key'+key.toUpperCase(),key,windowsVirtualKeyCode:key.toUpperCase().charCodeAt(0)});
    await key('keyDown','w');
    await wait('__FORZERO__.race.rider.speed>1.5',6000);
    await sleep(650);
    const moving=await stats();
    await key('keyDown','a');
    await sleep(280);
    await key('keyUp','a');await key('keyUp','w');
    await shot(dir+'/'+name+'-turn.png');
    const turn=await stats();
    await key('keyDown','s');await sleep(700);await key('keyUp','s');
    const brake=await stats();
    await writeFile(dir+'/'+name+'.json',JSON.stringify({start,moving,turn,brake},null,2));
    for(const row of [start,moving,turn,brake]) {
      assert.deepEqual(row.issues,[]);
      assert.equal(row.gl,0);
      assert.ok(row.p.every(Number.isFinite));
    }
    assert.ok(Math.abs(moving.heading-turn.heading)>.001,'Steering');
    assert.ok(brake.speed<turn.speed,'Brake');
    console.log({start,speeds:[moving.speed,turn.speed,brake.speed]});
  } catch(error) {
    await shot(dir+'/'+name+'-failure.png').catch(()=>{});
    throw error;
  } finally {await browser.close();}
}
if(pathToFileURL(resolve(process.argv[1])).href===import.meta.url) await smoke(process.argv[2],process.argv[3]);
