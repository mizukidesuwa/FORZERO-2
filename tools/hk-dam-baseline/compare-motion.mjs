// Optional development comparison. Never write under the baseline or legacy project.
import { readFile, mkdir, writeFile } from 'node:fs/promises';
import { resolve, join } from 'node:path';
import { openTestBrowser, isSoftwareRenderer } from '../../../FORZERO-6/scripts/browser-runner.mjs';
import { openVisualPage, setupRidePage } from './capture-visuals.mjs';

const root=resolve(import.meta.dirname, '../..');
const attempt=Number(process.env.FZ_RUN||1);
const fence=process.env.FZ_SYNC==='1',low=process.env.FZ_LOW==='1';
const out=join(root,'build','motion',process.env.FZ_SAMPLES?'web-probe':
    'web-'+(low?'low-':'')+(fence?'readback-':'')+attempt);
const source=join(root, 'baselines', 'hk-dam-r5');
const lines=async name=>(await readFile(join(source,name),'utf8')).trim().split(/\r?\n/).map(row=>JSON.parse(row));

function play(inputs, samples, warmup, sync) {
    const pixel=new Uint8Array(4);
    const f=window.__FORZERO__, lab=window.baselineVisuals, race=f.race;
    const gl=f.canvas.getContext('webgl2'), real=lab.realNow;
    let tick=0;
    f.stage.focus();
    race.abandon();
    f.cameraRevision++;
    const advance=race.advance;
    race.advance=function () {return advance.call(this,1/60,()=>inputs[tick++] ?? {});};
    Object.assign(lab,{active:true,gl,sequence:0,origin:120100,inspect:false});
    const elapsed=[],submit=[];
    return new Promise((done,reject)=>{
        const timer=setTimeout(()=>reject(new Error("No finished motion: "+JSON.stringify({
            tick,sequence:lab.sequence,draws:lab.frame?.calls,lastTimestamp:lab.lastTimestamp,
            active:lab.active,glLost:gl.isContextLost(),hidden:document.hidden}))),samples>500?120000:12000);
        window.addEventListener("error",e=>reject(new Error(String(e.message)+" @"+e.lineno)),{once:true});
        let last=real();
        lab.onFrame=seq=>{
            if(sync) gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,pixel);
            const now=real();
            if(seq>warmup) {
                elapsed.push(now-last);
                submit.push(now-lab.callbackStart);
            }
            last=now;
            if (seq<warmup+samples) return;
            lab.active=false;
            lab.onFrame=null;
            race.advance=advance;
            clearTimeout(timer);
            done({tick,elapsed,submit,canvas:[gl.drawingBufferWidth,gl.drawingBufferHeight],
                position:[...race.rider.position],speed:race.rider.speed,
                quality:f.preferences.graphicsQuality,glError:gl.getError()});
        };
    });
}

function stats(samples) {
    const sorted=[...samples].sort((a,b)=>a-b);
    const at=q=>sorted[Math.floor(q*(sorted.length-1))];
    return {mean:sorted.reduce((a,b)=>a+b)/samples.length,p50:at(.5),p95:at(.95),p99:at(.99)};
}

const inputs=await lines('drive_inputs.jsonl');
const samples=Number(process.env.FZ_SAMPLES || 1100),warmup=120;
await mkdir(out,{recursive:true});
const browser=await openTestBrowser({hardwarePreferred:true,timeoutMs:180000,
    launchArgs:[...(low?['--force-low-power-gpu']:[]),'--disable-frame-rate-limit','--disable-gpu-vsync']});
try {
    for(const weather of ['day','rain']) {
        const page=await openVisualPage(browser.rpc,'tai-tam-tuk');
        try {
            const meta=await setupRidePage(page,weather,'clear');
            console.log(weather,meta.renderer,meta.canvas);
            if(isSoftwareRenderer(meta.renderer)) throw new Error('No hardware WebGL on this host: '+meta.renderer);
            const run=await page.evaluate('('+play+')('+JSON.stringify(inputs)+','+samples+','+warmup+','+fence+')');
            if(run.tick!==2*(samples+warmup+1) || run.glError) throw new Error('No live WebGL motion');
            const reference=(await lines('trace-standard-'+weather+'.jsonl'))[run.tick-1];
            const positionError=Math.hypot(...run.position.map((x,i)=>x-reference.position[i]));
            const summary={meta,weather,syncReadback:fence,quality:run.quality,tick:run.tick,drawn:run.canvas,
                position:run.position,speed:run.speed,positionError,frameMs:stats(run.elapsed),submitMs:stats(run.submit)};
            await writeFile(join(out,weather+'.json'),JSON.stringify({summary,run},null,2));
            console.log(JSON.stringify(summary));
        } finally {
            await browser.rpc('Target.disposeBrowserContext',{browserContextId:page.browserContextId});
        }
    }
} finally {await browser.close();}
