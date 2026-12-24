// @ts-check
import {storyPackageRules} from '../data/career-actions.js';

/** @typedef {import('./career-store.js').CareerRun} Run */
/** @typedef {import('./story-package.js').StoryNode} Node */
/** @typedef {'pending'|'accepted'|'declined'|'expired'|'info'} Status */
/** @typedef {{id:string,thread:string,read:boolean,status:Status,reply?:string,result?:string,at:number,expires?:number,chapter?:string}} Letter */
/** @typedef {{elapsed:number,letters:Letter[],seen:string[]}} Journal */
/** @returns {Journal} */
export function journal(){return {elapsed:0,letters:[],seen:[]};}

/** @param {Journal} book @param {Letter} item */
export function deliver(book,item){
  if(book.seen.includes(item.id))return false;
  book.seen.push(item.id);
  book.letters.push(item);
  if(book.letters.length>storyPackageRules.messages){
    const index=book.letters.findIndex(row=>row.status!=='pending');
    book.letters.splice(Math.max(index,0),1);
  }
  return true;
}

/** @param {Journal} book @param {string} thread */
export function readThread(book,thread){
  let changed=false;
  for(const item of book.letters)if(item.thread===thread&&!item.read){item.read=true;changed=true;}
  return changed;
}

/** @param {Run} run */
export function expire(run){
  const book=run.mail;
  if(!book)return;
  for(const item of book.letters){
    if(item.status!=='pending')continue;
    if(run.finished||item.chapter!==run.chapterId||(item.expires!==undefined&&book.elapsed>=item.expires)||
      (item.id.startsWith('node:')&&item.id!=='node:'+run.nodeId))item.status='expired';
  }
}

/** @param {Run} run @param {Node} node */
export function enterMail(run,node){
  expire(run);
  if(!node.notifications?.length&&node.presentation!=='phone')return;
  const book=run.mail??=journal();
  for(const note of node.notifications??[])deliver(book,{
    id:note.id,thread:note.conversation,at:book.elapsed,chapter:run.chapterId,read:false,
    status:note.options?'pending':'info',expires:note.expiresAfter===undefined?undefined:book.elapsed+note.expiresAfter,
  });
  if(node.presentation==='phone'&&node.conversation){
    const id='node:'+node.id;
    // A repeated immediate node is actionable again. Notifications stay single-shot.
    book.letters=book.letters.filter(row=>row.id!==id);
    book.seen=book.seen.filter(key=>key!==id);
    deliver(book,{id,thread:node.conversation,at:book.elapsed,chapter:run.chapterId,read:false,status:'pending'});
  }
}

/** @param {Run} run @param {string} id @param {string} reply @param {boolean} [decline] */
export function answer(run,id,reply,decline=false){
  const item=run.mail?.letters.find(row=>row.id===id&&row.status==='pending');
  if(!item)return false;
  Object.assign(item,{read:true,reply,status:decline?'declined':'accepted'});
  return true;
}
