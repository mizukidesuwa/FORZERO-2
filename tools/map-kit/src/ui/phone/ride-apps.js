// @ts-check
/** @typedef {import('./shell.js').PhoneApp} PhoneApp */
/** @param {()=>Readonly<{speed:number,meters:number}>} read @param {()=>boolean} en @returns {PhoneApp} */
export function instruments(read,en) {
  return {
    id:'ride',icon:'M6 24a12 12 0 1 1 20 0M16 19l7-9M8 16h2M16 8v2M22 17h2M14 20a2 2 0 1 0 4 0a2 2 0 1 0-4 0',title:()=>en()?'Ride stats':'骑行仪表',available:()=>true,
    widget(){
      const {speed,meters}=read();
      const card=document.createElement('div');
      const value=document.createElement('strong');
      const distance=document.createElement('span');
      value.textContent=speed.toFixed(1);
      distance.textContent=(meters/1000).toFixed(2)+' km';
      card.append(en()?'Paused':'已暂停',value,' km/h',distance);
      return card;
    },
    mount({root}) {
      const {speed,meters}=read();
      for(const [label,value] of [[en()?'Speed':'车速',speed.toFixed(1)+' km/h'],
        [en()?'Distance ridden':'本程里程',(meters/1000).toFixed(2)+' km']]){
        const line=document.createElement('p');
        const number=document.createElement('strong');
        number.textContent=value;
        line.append(label,number);
        root.append(line);
      }
    },
  };
}

/** @param {()=>boolean} available @param {(key?:string)=>void} show @param {()=>boolean} en @returns {PhoneApp} */
export function mapApp(available,show,en) {
  return {
    id:'map',icon:'M3 8l8-4 10 4 8-4v20l-8 4-10-4-8 4zM11 4v20M21 8v20M6 18l6-5 7 4 7-6',title:()=>en()?'Map':'地图',available,
    mount({key}){show(key);},
  };
}
