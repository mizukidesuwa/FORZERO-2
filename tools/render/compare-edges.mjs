// Measure a moving native ride against a 2x-per-axis rendering from the same
// build. The reference bypasses only the final edge filter and is never used
// by CTest. No golden frame, minimum score or edits to the game's shaders.
import {mkdir, readFile, writeFile, copyFile} from 'node:fs/promises';
import {join,resolve} from 'node:path';
import {execFileSync} from 'node:child_process';
import {parseArgs} from 'node:util';

const root=resolve(import.meta.dirname,'../..');
const {values}=parseArgs({options:{
    build:{type:'string',default:'build'},
    levels:{type:'boolean'},
    previous:{type:'string'},
    name:{type:'string',default:'review'}
}});
if(!/^[\w-]+$/.test(values.name)) throw new Error('Invalid report name');
const build=resolve(root,values.build);
const out=join(root,'build',values.levels?'scratch':'edge-comparison',values.name);
const W=960,H=540,ticks=[178,180,182,360,620,622,624,626];
const cases=[
    ['dam','tai-tam-tuk','12:00','day'],['rain','tai-tam-tuk','12:00','rain'],
    ['facade','bloomsbury','18:30','day'],['trees','yuehai','12:00','day'],
    ['dusk','whut','17:15','day'],['night','gdut','21:00','day']
];
const run=(exe,args)=>execFileSync(exe,args,{cwd:root,encoding:'utf8',windowsHide:true,timeout:120000});
const levels=['off','low','medium','high','ultra'];
const variants=values.levels?[...levels,'reference']:['current','reference'];
if(values.previous) variants.push('previous');
const shaders=id=>join(out,'shaders',id);
const names=(await readFile(join(build,'forzero-shaders.txt'),'utf8')).trim().split(/\r?\n/);
for(const variant of variants) {
    await mkdir(shaders(variant),{recursive:true});
    await Promise.all(names.map(name=>copyFile(join(build,'shaders',name),join(shaders(variant),name))));
}
const fxaa=id=>join(shaders(id),'fxaa.frag.spv');
if(values.previous) await copyFile(resolve(root,values.previous),fxaa('previous'));
const pass=join(out,'passthrough.frag.glsl');
await writeFile(pass,'#version 450\nlayout(location=0) in vec2 uv;\nlayout(location=0) out vec4 color;\n'+
  'layout(set=2,binding=0) uniform sampler2D scene;\nvoid main(){color=vec4(texture(scene,uv).rgb,1.);}\n');
run('glslc',['-fshader-stage=frag',pass,'-o',fxaa('reference')]);

async function capture([scene,map,time,weather],variant,scale) {
    const factor=variant==='reference'?2:1;
    const dir=join(out,scene,variant+'-'+scale);
    await mkdir(dir,{recursive:true});
    const args=['--no-audio','--map='+map,'--width='+W*factor,'--height='+H*factor,
        '--weather='+weather,'--time='+time,'--present-mode=immediate','--quality=clear',
        '--render-scale='+scale,'--script-inputs=tools/render/ride.jsonl',
        '--trace-camera','--capture-ticks='+ticks.join(','),'--exit-after-ticks='+ticks.at(-1),
        '--capture-dir='+dir,'--shader-dir='+shaders(variant)];
    if(values.levels) args.push('--isolate-script-input');
    if(levels.includes(variant)) args.push('--fxaa='+variant);
    const log=run(join(build,'FORZERO 2.exe'),args);
    await writeFile(join(dir,'ride.log'),log);
    const size='render='+W*factor*scale/100+'x'+H*factor*scale/100+' ';
    if(!log.includes(size)) throw new Error('Unexpected world resolution. See '+dir);
    if(levels.includes(variant) && !log.includes(' fxaaQuality='+variant+' '))
        throw new Error('Incorrect FXAA level. See '+dir);
    if(values.levels && variant!=='reference') {
        const trace=await readFile(join(dir,'motion.jsonl'));
        const base=await readFile(join(out,scene,'off-100','motion.jsonl'));
        if(!trace.length || !trace.equals(base)) throw new Error('Motion diverged. See '+dir);
    }
    const frames=[];
    for(const [i,t] of ticks.entries()) {
        const data=await readFile(join(dir,'frame-'+String(i+1).padStart(2,'0')+'-tick'+t+'.bmp'));
        frames.push(luma(data,factor));
    }
    return frames;
}

// SDL saves 24 or 32 bit BGR(A). At these widths there are no padding bytes.
// Accumulate luma directly in display space. Never resave a screenshot.
function luma(data,factor) {
    const w=data.readInt32LE(18), height=data.readInt32LE(22), stride=data.readUInt16LE(28)/8;
    if(data.toString('ascii',0,2)!=='BM'||w!==W*factor||Math.abs(height)!==H*factor||
        ![3,4].includes(stride)) throw new Error('Unexpected native BMP');
    const pixels=new Float32Array(W*H);
    let i=data.readUInt32LE(10);
    for(let row=0;row<H*factor;row++) {
        const y=height>0 ? height-row-1 : row;
        const base=Math.floor(y/factor)*W;
        for(let x=0;x<w;x++,i+=stride)
            pixels[base+Math.floor(x/factor)]+=(data[i]*.114+data[i+1]*.587+data[i+2]*.299)/(factor*factor);
    }
    return pixels;
}

// Temporal error compares frame-to-frame changes with the higher resolution
// motion. It includes occlusion and shading differences, not just aliasing.
function measure(reference,frames) {
    let error=0,edges=0,motion=0,count=0,edgeCount=0,changes=0;
    for(const [k,t] of ticks.entries()) {
        const target=reference[k], image=frames[k], consecutive=k>0&&ticks[k-1]+2===t;
        for(let y=1;y<H-1;y++) for(let x=1;x<W-1;x++) {
            const i=y*W+x, diff=target[i]-image[i];
            const contrast=Math.abs(target[i+1]-target[i-1])+Math.abs(target[i+W]-target[i-W]);
            error+=diff*diff;
            count++;
            // Region for the edge-only statistic, in display luma units.
            if(contrast>30) { edges+=diff*diff; edgeCount++; }
            if(consecutive) {
                const change=diff-(reference[k-1][i]-frames[k-1][i]);
                motion+=change*change;
                changes++;
            }
        }
    }
    const rms=(sum,n)=>Math.sqrt(sum/n);
    return {frame:rms(error,count),edges:rms(edges,edgeCount),motion:rms(motion,changes)};
}

const results=[];
for(const spec of cases) {
    const ref=await capture(spec,'reference',100);
    for(const variant of variants.filter(id=>id!=='reference')) for(const scale of [100,75]) {
        const metrics=measure(ref,await capture(spec,variant,scale));
        results.push({scene:spec[0],variant,scale,...metrics});
        console.log(spec[0],variant,scale,...Object.values(metrics).map(x=>x.toFixed(3)));
    }
}
await writeFile(join(out,'report.json'),JSON.stringify({width:W,height:H,ticks,cases,results},null,2));
