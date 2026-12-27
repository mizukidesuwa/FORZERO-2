// Open the local gallery in an isolated browser context. No reference writes.
import {openTestBrowser} from '../map-kit/scripts/browser-runner.mjs';
import {mkdir,writeFile} from 'node:fs/promises';
import {resolve,join} from 'node:path';
import {pathToFileURL} from 'node:url';
import {setTimeout as delay} from 'node:timers/promises';

const root=resolve(import.meta.dirname,'../..');
const scenes=resolve(root,process.argv[2]??'build/native-scenes');
const evidence=join(scenes,'gallery-check');
const page=pathToFileURL(join(scenes,'index.html')).href;
await mkdir(evidence,{recursive:true});
const browser=await openTestBrowser({timeoutMs:120000});
try {
    const rpc=browser.rpc;
    const {browserContextId}=await rpc('Target.createBrowserContext',{disposeOnDetach:true});
    const {targetId}=await rpc('Target.createTarget',{url:'about:blank',browserContextId});
    const {sessionId}=await rpc('Target.attachToTarget',{targetId,flatten:true});
    const call=(method,params={})=>rpc(method,params,sessionId);
    async function evaluate(fn){
        const result=await call('Runtime.evaluate',{
            expression:'('+fn+')()',awaitPromise:true,returnByValue:true
        });
        if(result.exceptionDetails)
            throw Error(result.exceptionDetails.exception?.description||result.exceptionDetails.text);
        return result.result.value;
    }
    async function size(width,height){
        await call('Emulation.setDeviceMetricsOverride',{width,height,mobile:false,deviceScaleFactor:1});
    }
    async function capture(name){
        await delay(150);
        const {data}=await call('Page.captureScreenshot',{format:'png'});
        await writeFile(join(evidence,name+'.png'),Buffer.from(data,'base64'));
    }
    await size(1380,930);
    await call('Page.enable');
    await call('Page.navigate',{url:page});
    for(let i=0;i<90 && !(await evaluate(()=>!!document.querySelector('#maps button')));i++) await delay(100);
    await evaluate(()=>Promise.all([...document.images].map(i=>i.decode())));
    await capture('desktop');
    const photos=await evaluate(async()=>{
        let count=0;
        for(const map of document.querySelectorAll('#maps button')){
            map.click();
            for(const weather of document.querySelectorAll('#weather button')){
                weather.click();
                for(const time of document.querySelectorAll('#time button')){
                    time.click();
                    const pair=[...document.querySelectorAll('.viewer img')];
                    await Promise.all(pair.map(i=>i.decode()));
                    if(pair.length!==2||pair[0].naturalWidth!==pair[1].naturalWidth||
                       pair[0].naturalHeight!==pair[1].naturalHeight) throw Error('Mismatched image pair');
                    count+=pair.length;
                }
            }
        }
        if(!count) throw Error('No image pairs displayed');
        return count;
    });
    await evaluate(()=>{
        document.querySelector('#layout button+button').click();
        document.querySelector('#device button+button')?.click();
        const metric=document.getElementById('metric');
        metric.value='p95';
        metric.dispatchEvent(new Event('change'));
    });
    await capture('side-by-side');
    const film=await evaluate(async()=>{
        if(document.getElementById('film').hidden) return null;
        const p=document.querySelector('video');
        p.muted=true;
        p.scrollIntoView({block:'center',behavior:'instant'});
        if(p.readyState<1) await new Promise((ok,bad)=>{
            const timer=setTimeout(()=>bad(Error('Missing video metadata')),10000);
            p.addEventListener('loadedmetadata',()=>{clearTimeout(timer);ok()},{once:true});
            p.addEventListener('error',()=>bad(Error('Video decode failed')),{once:true});
        });
        const chapters=document.querySelectorAll('#chapters button');
        for(const b of chapters){
            await new Promise((ok,bad)=>{
                const timer=setTimeout(()=>bad(Error('Cannot seek to '+b.textContent)),5000);
                p.addEventListener('seeked',()=>{clearTimeout(timer);ok()},{once:true});
                b.click();
            });
            p.pause();
            if(!b.classList.contains('on')) throw Error('Wrong chapter '+b.textContent);
        }
        return {width:p.videoWidth,height:p.videoHeight,seconds:p.duration,chapters:chapters.length};
    });
    if(film) await capture('playback');
    await size(390,844);
    await evaluate(()=>{
        document.querySelector('#layout button').click();
        window.scrollTo({left:0,top:0,behavior:'instant'});
    });
    await capture('phone');
    if(film){
        await evaluate(()=>document.querySelector('video').scrollIntoView({block:'center',behavior:'instant'}));
        await capture('phone-playback');
    }
    console.log('Decoded',photos,'images',film||'No movie requested',evidence);
    await rpc('Target.disposeBrowserContext',{browserContextId});
} finally {
    await browser.close();
}
