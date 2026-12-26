// @ts-check
import { ROAD_Y } from '../../core/math.js';
import { survey, xuefuWalks } from '../../data/yuehai.js';
import { campusFootprint, courseFrame, offsetVertex, road, scenery, travelTable } from '../geometry.js';
import { elevation } from './yuehai-terrain.js';

const stone='#dedcce', face='#989f9c', white='#eaeadd', teal='#37696e', amber='#ffbf38';

/** @param {number} id */
function way(id) {
  const line=survey.lines.find(l=>l[0]===id);
  if(!line) throw Error('Missing Baishi survey way '+id);
  return line;
}

/** Project onto the opposite carriageway. Its vertices and bends have
 * different chainages, and the intervening strip varies from 2 to 6 m.
 * @param {number[][]} points @param {number} x @param {number} z */
function across(points,x,z) {
  let gap=Infinity,nx=0,nz=0;
  for(let i=1;i<points.length;i++) {
    const [a,b]=points[i-1],[c,d]=points[i],u=c-a,v=d-b;
    const t=Math.max(0,Math.min(1,((x-a)*u+(z-b)*v)/(u*u+v*v)));
    const dx=a+t*u-x,dz=b+t*v-z,length=Math.hypot(dx,dz);
    if(length<gap) {gap=length; nx=dx/gap; nz=dz/gap;}
  }
  return {gap,nx,nz};
}

/** Each row spans only the land between the two kerbs. The paths around
 * the Gaoxin junction, the two campus gates and the southern slip roads
 * remain open. Dimensions and finishes are fitted to the game survey.
 * @param {number} start @param {number} end @param {boolean} railed */
function median(start,end,railed) {
  const [,,half,first]=way(28240194),second=way(1466225963)[3];
  const west=travelTable([...first,...second.slice(1)].map(([x,z])=>[x,0,z]));
  const [,,other,east]=way(328900405);
  const opposite=[...east,...way(1463853522)[3].slice(1)];
  const length=end-start, setback=2.4, count=Math.ceil((length-2*setback)/3.75);
  /** @param {number} d */
  function section(d) {
    const [u,,v]=courseFrame(west,start+d).p;
    const {gap,nx,nz}=across(opposite,u,v);
    const available=(gap-half-other)/2-.12;
    if(available<.62) throw Error('Narrow Baishi median at '+(start+d));
    const x=u+nx*(half+available+.12),z=v+nz*(half+available+.12);
    const tip=Math.min(d,length-d,2)/2;
    const width=.2+(available-.2)*Math.sqrt(tip*(2-tip));
    /** @param {number} offset @param {number} h */
    function at(offset,h) {
      const a=x+nx*offset,b=z+nz*offset;
      return [a,elevation(a,b)+ROAD_Y+h,b];
    }
    return {x,z,y:elevation(x,z)+ROAD_Y,nx,nz,width,at};
  }
  const shoulders=[0,.07,.28,.64,1.15,1.64,2];
  const panels=Array.from({length:count+1},(_,i)=>section(setback+(length-2*setback)*i/count));
  const rows=[...shoulders.map(section),...panels,...[...shoulders].reverse().map(s=>section(length-s))];
  const rails=railed?panels.slice(1).map((b,i)=>{
    const a=panels[i],dx=b.x-a.x,dz=b.z-a.z,dy=b.y-a.y,w=Math.hypot(dx,dz);
    const lot=campusFootprint((a.x+b.x)/2,(a.z+b.z)/2,w,.145,-Math.atan2(dz,dx),Math.max(a.y,b.y)+1.18);
    return {a,b,lot,span:Math.hypot(w,dy),roll:Math.atan2(dy,w)};
  }):[];
  return {rows,rails};
}

function reservations() {
  const join=travelTable(way(28240194)[3].map(([x,z])=>[x,0,z])).length;
  return [median(200,338,true),median(375,join+110,true),
    median(join+141,join+390,true),median(join+455,join+615,false)];
}
const strips=reservations();

// The same oriented panel edges feed the headless ride, the binary world
// export and the renderer. Low kerbs and the ends beyond the posts stay free.
export function baishiFixtures() {
  return strips.flatMap(({rails})=>rails.map(({lot})=>lot));
}

/** @typedef {import('./yuehai-layout.js').Layout['lines'][number]} Line */
/** @param {Line} line @param {number} d @param {number} u @param {number} [lift] */
function surface(line,d,u,lift=.036) {
  const [x,,z]=offsetVertex(courseFrame(line.path,d),u,0);
  return [x,elevation(x,z)+ROAD_Y+lift,z];
}

/** Crossings follow the four edges of the existing pedestrian loop
 * (1302660163). Station numbers are local to each one-way centreline.
 * @type {Map<number,number[]>} */
const walks=new Map([[28240194,[345,369]],[328900405,[1064,1087.4]],
  [246970851,[8.5]],[1463853524,[29.7]]]);

/** @param {number} id @param {number} start @param {number} end */
export function atBaishiCrossing(id,start,end) {
  return walks.get(id)?.some(d=>start<d+2.1&&end>d-5.2)??false;
}

/** White arrow heads are in lane coordinates. The outer lane leads
 * towards a mapped slip, while the middle lane continues straight.
 * @param {Line} line @param {number} station */
function turnArrow(line,station) {
  const lane=line.half*2/3;
  /** @param {number} d @param {number} u */
  const p=(d,u)=>surface(line,station+d,lane+u);
  road.quad(p(-3,-.58),p(-3,-.24),p(.24,-.24),p(.24,-.58),white);
  road.quad(p(.24,-.58),p(.24,-.24),p(.89,.49),p(1.31,.49),white);
  road.triangle(p(.35,.49),p(1.85,.49),p(1.1,1.35),white);
}

/** @param {Line} line */
export function emitBaishiCrossing(line) {
  const stations=walks.get(line.id);
  if(!stations) return;
  const {half,id}=line;
  const main=id===28240194||id===328900405;
  const width=main?half:half-.22;
  for(const d of stations) {
    for(let i=main?-5:-3;i<=(main?5:3);i++) {
      const u=i*.96;
      road.quad(surface(line,d-1.61,u-.23),surface(line,d-1.61,u+.23),
        surface(line,d+1.61,u+.23),surface(line,d+1.61,u-.23),white);
    }
    // The side roads share a centreline. Stop only the incoming half.
    if(main&&d!==stations[0]) continue;
    const reverse=id===246970851;
    const a=d+(reverse?3.38:-3.38),b=a+(reverse?.36:-.36);
    const lo=main||reverse?-width+.24:.19,hi=reverse?-.19:width-.24;
    road.quad(surface(line,a,lo),surface(line,a,hi),surface(line,b,hi),surface(line,b,lo),white);
  }
  if(main) turnArrow(line,id===28240194?306:1023);
}

/** The four slip roads have separate cut-throughs to the crossing loop.
 * Each interval is a surveyed clear edge, split where there is a path.
 * A rolled end keeps the entire cut-through flush with the road.
 * @type {Map<number,number[][]>} */
const returns=new Map([
  [1147050497,[[-1,25,30],[1,37,51]]],
  [1147050498,[[-1,28,34],[1,9,53]]],
  [1147050499,[[-1,23,27],[1,6,49]]],
  [1147050500,[[-1,16,24],[-1,29,36],[1,7,17],[1,46,51]]],
]);

/** @param {Line} line */
export function emitBaishiCorners(line) {
  for(const [side,lo,hi] of returns.get(line.id)??[]) {
    /** @param {number} d */
    function row(d) {
      const f=courseFrame(line.path,d),s=side;
      const t=Math.min(1,d-lo,hi-d);
      const u=s*(line.half+.08+.32*(1-t)**2);
      const top=.035+.11*t;
      return {a:surface(line,d,u,-.05),b:surface(line,d,u,top),
        c:surface(line,d,u+s*.27,top),e:surface(line,d,u+s*.27,-.05),
        n:[-s*f.side[0],0,-s*f.side[2]]};
    }
    let a=row(lo);
    for(let d=lo+.5;d<=hi;d+=.5) {
      const b=row(d);
      road.quad(a.a,a.b,b.b,b.a,face,a.n);
      road.quad(a.b,a.c,b.c,b.b,stone);
      road.quad(a.c,a.e,b.e,b.c,face,[-a.n[0],0,-a.n[2]]);
      if(side<0&&d>lo+1&&d<hi) {
        const inner=-line.half+.28;
        road.quad(surface(line,d-.5,inner),surface(line,d-.5,inner+.14),
          surface(line,d,inner+.14),surface(line,d,inner),white);
      }
      a=b;
    }
  }
}

// Dress the existing trunks only. No extra tree or street furniture
// competes with the guide signs and sight lines at the two approaches.
/** @param {number} x @param {number} z @param {number} yaw */
export function treeWell(x,z,yaw) {
  const c=Math.cos(yaw),s=Math.sin(yaw);
  /** @param {number} u @param {number} v @param {number} h */
  function p(u,v,h) {
    const a=x+c*u+s*v,b=z-s*u+c*v;
    return [a,elevation(a,b)+h,b];
  }
  road.quad(p(-.8,-.8,.033),p(-.8,.8,.033),p(.8,.8,.033),p(.8,-.8,.033),'#836b51');
  for(const k of [-1,1]) {
    scenery.box(p(k*.82,0,.049),[.145,.16,1.78],stone,yaw);
    scenery.box(p(0,k*.82,.049),[1.49,.16,.145],stone,yaw);
  }
}

export function emitXuefuWalks() {
  for(const [a,b,c,d] of xuefuWalks) {
    /** @param {number} t @param {number} u @param {number} h */
    function p(t,u,h) {
      const x=(a[0]*(1-t)+b[0]*t)*(1-u)+(d[0]*(1-t)+c[0]*t)*u;
      const z=(a[1]*(1-t)+b[1]*t)*(1-u)+(d[1]*(1-t)+c[1]*t)*u;
      return [x,elevation(x,z)+ROAD_Y+h,z];
    }
    for(let j=0;j<6;j++) {
      const t=j/6,end=(j+1)/6;
      for(const u of [0,1]) {
        const v=u===0?.07:.93;
        const startH=j===0?.018:.105,endH=j===5?.018:.105;
        road.quad(p(t,u,startH),p(t,v,startH),p(end,v,endH),p(end,u,endH),stone);
        for(const side of [u,v]) {
          const normal=u===side?1:-1,dx=d[0]-a[0],dz=d[1]-a[1];
          const scale=(2*u-1)*normal/Math.hypot(dx,dz);
          road.quad(p(t,side,-.055),p(t,side,startH),p(end,side,endH),p(end,side,-.055),
            face,[dx*scale,0,dz*scale]);
        }
      }
      if(j) road.quad(p(t,.07,.018),p(t,.93,.018),p(t+.006,.93,.018),p(t+.006,.07,.018),'#a29885');
    }
    for(let i=0;i<8;i++) {
      const u=.12+i*.096;
      road.quad(p(.035,u,.024),p(.035,u+.082,.024),p(.09,u+.082,.024),p(.09,u,.024),'#dfad59');
    }
  }
}

export function emitBaishiMedian() {
  for(const {rows,rails} of strips) {
    for(let i=1;i<rows.length;i++) {
      const a=rows[i-1],b=rows[i];
      road.quad(a.at(.14-a.width,.092),a.at(a.width-.14,.092),
        b.at(b.width-.14,.092),b.at(.14-b.width,.092),'#809655');
      for(const side of [-1,1]) {
        const u=side*a.width,v=side*b.width;
        const n=[side*a.nx,0,side*a.nz];
        road.quad(a.at(u,-.065),a.at(u,.11),b.at(v,.11),b.at(v,-.065),face,n);
        road.quad(a.at(u,.11),a.at(u-side*.036,.154),b.at(v-side*.036,.154),b.at(v,.11),stone);
        road.quad(a.at(u-side*.036,.154),a.at(u-side*.19,.154),
          b.at(v-side*.19,.154),b.at(v-side*.036,.154),i%3?stone:'#cccbbf');
        road.quad(a.at(u-side*.19,.154),a.at(u-side*.19,.089),
          b.at(v-side*.19,.089),b.at(v-side*.19,.154),face,[-n[0],0,-n[2]]);
      }
    }
    for(const dir of [-1,1]) {
      const tip=rows[dir<0?0:rows.length-1];
      road.quad(tip.at(-tip.width,-.06),tip.at(tip.width,-.06),tip.at(tip.width,.154),
        tip.at(-tip.width,.154),stone,[-dir*tip.nz,0,dir*tip.nx]);
    }
    for(const [i,{a,b,lot,span,roll}] of rails.entries()) {
      const {x,z,yaw}=lot,mid=(a.y+b.y)/2;
      for(const h of [.4,.73,1.08])
        scenery.box([x,mid+h,z],[span,h===1.08?.094:.062,.084],h===.4?teal:white,yaw,roll);
      scenery.box([x,mid+.735,z],[.056,.68,.056],white,yaw);
      for(const post of i?[b]:[a,b]) {
        const edge=(i===0&&post===a)||(i===rails.length-1&&post===b);
        const w=edge?.23:.113;
        scenery.box(post.at(0,.215),[w+.075,.25,w+.075],'#6f7979',yaw);
        scenery.box(post.at(0,.688),[w,.94,w],teal,yaw);
        scenery.box(post.at(0,1.145),[w+.025,.07,w+.025],white,yaw);
        if(edge||i%6===3) {
          for(const h of edge?[.53,.82,1.01]:[.91])
            scenery.box(post.at(0,h),[w+.022,.104,w+.022],h===.82?'#fff9dc':amber,yaw);
        }
      }
    }
  }
}
