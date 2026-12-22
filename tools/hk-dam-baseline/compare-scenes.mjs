// Render a common moving pose sequence with each engine's camera. Reports,
// WebGL images, native images and optional diagnostic traces stay under build/.
import { openTestBrowser, isSoftwareRenderer } from '../../../FORZERO-6/scripts/browser-runner.mjs';
import { openVisualPage, setupRidePage } from './capture-visuals.mjs';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { resolve, join } from 'node:path';
import { execFileSync } from 'node:child_process';

const root=resolve(import.meta.dirname,'../..');
const dest=join(root,'build/scene-comparison');
const captures=[120,360,720];
const maps=['tai-tam-tuk','bloomsbury','yuehai','whut','shunde','shunde2','gdut','zzu'];
const options=process.argv.slice(2);
const arg=options.filter(flag=>flag!=='--lighting');
const lighting=options.includes('--lighting')?['day','rain','sunset','night']:['day','rain'];
if(arg.some(m=>!maps.includes(m))) throw new Error("Select an installed map ID");

function inspectMotion(poses,captures) {
    const {race,stage,canvas}=window.__FORZERO__;
    const lab=window.baselineVisuals;
    const gl=canvas.getContext('webgl2');
    const camera=[],images=[];
    stage.focus();
    race.abandon();
    race.moved=true;
    window.__FORZERO__.cameraRevision++;
    const advance=race.advance;
    function apply(i) {
        const {eye,back,tick,terrainContact,...rider}=poses[i];
        Object.assign(race.rider,rider,{position:[...rider.position],terrainContact:{
            ...terrainContact,position:[...rider.position],centerSurface:rider.surfaceKind,
            frontSurface:rider.surfaceKind,rearSurface:rider.surfaceKind}});
        race.freeClock=tick/120;
    }
    apply(0);
    race.advance=()=>apply(lab.sequence);
    Object.assign(lab,{active:true,gl,sequence:0,origin:lab.lastTimestamp+100,inspect:true});
    return new Promise((done,reject)=>{
        const timer=setTimeout(()=>reject(new Error('WebGL ride timed out at frame '+lab.sequence)),70000);
        window.addEventListener('error',e=>reject(new Error(e.message+' at '+lab.sequence)),{once:true});
        lab.onFrame=i=>{
            const {tick}=poses[i];
            if(!lab.scene) {
                reject(new Error('Missing camera on frame '+i));
                return;
            }
            const {eye,vp,viewport}=lab.scene;
            camera.push({tick,eye:eye.slice(0,3),back:[-vp[3],-vp[7],-vp[11]],viewport});
            if(captures.includes(tick)) {
                const w=gl.drawingBufferWidth,h=gl.drawingBufferHeight;
                const pixels=new Uint8Array(w*h*4);
                gl.readPixels(0,0,w,h,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
                const image=document.createElement('canvas');
                image.width=w; image.height=h;
                const ctx=image.getContext('2d'),raw=ctx.createImageData(w,h);
                for(let y=0;y<h;y++) raw.data.set(pixels.subarray(y*w*4,(y+1)*w*4),(h-y-1)*w*4);
                ctx.putImageData(raw,0,0);
                images.push({tick,data:image.toDataURL().split(',')[1]});
            }
            if(i+1===poses.length) {
                clearTimeout(timer);
                Object.assign(lab,{active:false,onFrame:null,inspect:false});
                race.advance=advance;
                done({images,camera,glError:gl.getError(),size:[gl.drawingBufferWidth,gl.drawingBufferHeight]});
            }
        };
    });
}

const diff=(a,b)=>Math.hypot(...a.map((v,i)=>v-b[i]));
function peak(errors) {
    const max=Math.max(...errors);
    return {max,tick:2*(errors.indexOf(max)+1),mean:errors.reduce((sum,a)=>sum+a,0)/errors.length};
}
const browser=await openTestBrowser({hardwarePreferred:true,timeoutMs:120000,
    launchArgs:['--disable-frame-rate-limit','--disable-gpu-vsync']});
const report=[];
try {
    for(const id of arg.length?arg:maps) for(const weather of lighting) {
        const folder=join(dest,id,weather);
        await mkdir(folder,{recursive:true});
        const log=execFileSync(join(root,'build/FORZERO 2.exe'),['--map='+id,'--vehicle=bike','--no-audio',
            '--weather='+weather,'--quality=clear','--width=1600','--height=900','--camera=third',
            '--script-inputs=baselines/hk-dam-r5/drive_inputs.jsonl','--exit-after-ticks='+captures.at(-1),
            '--present-mode=immediate','--capture-dir='+folder,'--capture-ticks='+captures.join(','),'--trace-camera'],
            {cwd:root,windowsHide:true,encoding:'utf8',timeout:120000});
        await writeFile(join(folder,'native.log'),log);
        const poses=(await readFile(join(folder,'motion.jsonl'),'utf8')).trim().split(/\r?\n/).map(line=>JSON.parse(line));
        const page=await openVisualPage(browser.rpc,id);
        try {
            const meta=await setupRidePage(page,weather,'clear',id);
            if(isSoftwareRenderer(meta.renderer)) throw new Error(meta.renderer);
            const result=await page.evaluate('('+inspectMotion+')('+JSON.stringify(poses)+','+JSON.stringify(captures)+')');
            const {camera,images,size,glError}=result;
            if(glError || images.length!==captures.length || size[0]!==1600 || size[1]!==900 || !log.includes('render=1600x900'))
                throw new Error('Incomplete matched captures '+JSON.stringify({size,glError,id,weather}));
            const files=images.map(({tick,data})=>writeFile(join(folder,'web-'+tick+'.png'),Buffer.from(data,'base64')));
            await Promise.all([...files,writeFile(join(folder,'web.json'),JSON.stringify({meta,size,camera},null,2))]);
            const eye=peak(camera.map((c,i)=>diff(c.eye,poses[i].eye)));
            const back=peak(camera.map((c,i)=>diff(c.back,poses[i].back)));
            report.push({id,weather,frames:camera.length,eyeMetres:eye,backVector:back,revision:meta.mapRevision,
                travel:poses.at(-1).travel,images:captures,adapter:meta.renderer});
            console.log(id,weather,'distance',poses.at(-1).travel.toFixed(1),'eye',eye.max.toExponential(3),'at',eye.tick,'back',back.max.toExponential(3));
        } finally {
            await browser.rpc('Target.disposeBrowserContext',{browserContextId:page.browserContextId});
        }
    }
} finally {
    await browser.close();
    if(report.length) await writeFile(join(dest,arg.length || report.length!==maps.length*lighting.length?'probe.json':'report.json'),JSON.stringify(report,null,2));
}
