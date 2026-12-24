// @ts-check

/** @typedef {{id:string, key?:string}} Page */
/** @typedef {{root:HTMLElement,key?:string,open:(page:Page)=>boolean,back:()=>void,close:()=>void,live:()=>boolean}} Mount */
/** @typedef {{id:string,title:()=>string,icon:string,widget?:()=>HTMLElement,available:()=>boolean,badge?:()=>number,mount:(view:Mount)=>void|(()=>void)}} PhoneApp */
/** @typedef {{dialog:HTMLDialogElement,root:HTMLElement,title:HTMLElement,home:()=>string,begin:()=>boolean,valid:()=>boolean,end:()=>void}} Host */

/** @param {string} text @param {()=>void} action @param {string} [style] */
export function button(text,action,style='') {
  const b=document.createElement('button');
  b.type='button';
  b.className=style;
  b.textContent=text;
  b.onclick=action;
  return b;
}

/** Each mount owns its callbacks until the next navigation or disposal.
 * @param {Host} host */
export function createPhone(host) {
  const {dialog,root,title}=host;
  /** @type {Map<string,PhoneApp>} */
  const apps=new Map();
  /** @type {Page[]} */
  const stack=[];
  let active=false, disposed=false, generation=0;
  /** @type {void|(()=>void)} */
  let cleanup;
  function unmount() {
    generation++;
    const release=cleanup;
    cleanup=undefined;
    release?.();
    root.replaceChildren();
  }
  function close() {
    if(!active)return;
    active=false;
    unmount();
    stack.length=0;
    dialog.close();
    host.end();
  }
  function render() {
    unmount();
    const ticket=generation;
    const live=()=>active&&generation===ticket&&host.valid();
    const page=stack.at(-1);
    const app=page&&apps.get(page.id);
    if(page&&!app?.available()){stack.pop();render();return;}
    root.dataset.page=app?.id??'home';
    dialog.classList.toggle('phone-home',!app);
    title.textContent=app?app.title():host.home();
    if(!dialog.open)dialog.showModal();
    title.focus({preventScroll:true});
    root.scrollTop=0;
    if(app){
      const release=app.mount({root,key:page?.key,live,open:p=>live()&&open(p),
        back:()=>{if(live())back();},close:()=>{if(live())close();}});
      if(ticket===generation)cleanup=release;
      else release?.();
      return;
    }
    for(const item of apps.values()){
      if(!item.available())continue;
      if(item.widget){
        const widget=item.widget();
        widget.classList.add('phone-widget');
        root.prepend(widget);
      }
      const tile=button(item.title(),()=>{if(live())open({id:item.id});},'phone-tile');
      tile.dataset.app=item.id;
      const icon=document.createElement('span');
      const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');
      svg.setAttribute('viewBox','0 0 32 32');
      const path=document.createElementNS(svg.namespaceURI,'path');
      path.setAttribute('d',item.icon);
      svg.append(path);
      icon.append(svg);
      icon.setAttribute('aria-hidden','true');
      tile.prepend(icon);
      const badge=item.badge?.();
      if(badge){
        const count=document.createElement('b');
        count.textContent=String(badge);
        tile.append(count);
      }
      root.append(tile);
    }
  }
  /** @param {Page} [page] @returns {boolean} */
  function open(page) {
    if(disposed||(page&&!apps.get(page.id)?.available()))return false;
    if(active?!host.valid():!host.begin())return false;
    active=true;
    if(page)stack.push({...page});
    render();
    return true;
  }
  function back() {
    if(!stack.length||!host.valid())return close();
    stack.pop();
    render();
  }
  dialog.oncancel=e=>{e.preventDefault();back();};
  return {
    /** @param {PhoneApp} app */
    register(app) {
      if(disposed||!app.id||apps.has(app.id))throw Error('Duplicate or unavailable phone app: '+app.id);
      apps.set(app.id,app);
      return ()=>{if(apps.delete(app.id)&&active&&dialog.open)render();};
    },
    open,back,close,
    home(){if(!stack.length)close();else {stack.length=0;render();}},
    get active(){return active;},
    suspend(){if(active){unmount();dialog.close();}},
    resume(){if(active&&host.valid())render();else close();},
    dispose(){close();dialog.oncancel=null;apps.clear();disposed=true;},
  };
}
