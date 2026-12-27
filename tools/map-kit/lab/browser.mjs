import { openTestBrowser } from '../scripts/browser-runner.mjs';
import { setTimeout as sleep } from 'node:timers/promises';
import { writeFile } from 'node:fs/promises';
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
      // A navigation can replace the document during this read.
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
  const navigate=async (url,ready='document.readyState==="complete"')=>{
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
