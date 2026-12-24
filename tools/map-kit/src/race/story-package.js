// @ts-check
import { careerActions, storyPackageRules as rules } from '../data/career-actions.js';
import { tuning190 } from '../ride/tuning-rules.js';

/** @typedef {keyof typeof careerActions} StoryAction */
/** @typedef {{mapId: string, mapRevision: string, task?: string, routeCode?: string, landmarkId?: string, budget?: number}} StoryParameters */
/** @typedef {{status: import('./gameplay-session.js').GameplayStatus, next: string, fact?: string, atMost?: number, equals?: string}} StoryBranch */
/** @typedef {{id: string, scope: 'chapter' | 'attempt'}} StoryReward */
/** @typedef {{id:string,name:string}} Contact */
/** @typedef {{id:string,title:string,contact:string}} Conversation */
/** @typedef {{id:string, title:string, time:string, place:StoryParameters}} ScheduleEntry */
/** @typedef {{optionId:string,text:string,next:string,decline?:boolean}} Reply */
/** @typedef {{id:string,conversation:string,text:string,place?:StoryParameters,options?:Reply[],expiresAfter?:number}} Notification */
/** @typedef {{status?:string,presentation?:'phone'|'dialogue',conversation?:string,notifications?:Notification[],place?:StoryParameters}} Presentation */
/** @typedef {{id: string, type: 'dialogue', speaker?: string, text: string, next: string}} DialogueNode */
/** @typedef {{id: string, type: 'choice', text?:string, options: {optionId: string, text: string, next: string}[]}} ChoiceNode */
/** @typedef {{id: string, type: 'activity', action: StoryAction, parameters: StoryParameters, next?: string, branches?: StoryBranch[], fallback?: string}} ActivityNode */
/** @typedef {{id: string, type: 'end', nextChapter?: string, rewards?: StoryReward[]}} EndNode */
/** @typedef {(DialogueNode | ChoiceNode | ActivityNode | EndNode) & Presentation} StoryNode */
/** @typedef {{id: string, entry: string, nodes: StoryNode[]}} StoryChapter */
/** @typedef {{format?: 'forzero-story', schemaVersion: 1|2, requires?:string[], contacts?:Contact[], conversations?:Conversation[], schedule?:ScheduleEntry[], id: string, version: string, chapters: StoryChapter[]}} StoryPackage */
/** @typedef {(parameters:StoryParameters)=>boolean} LocalAction */
/** @typedef {{ apps?:readonly string[], localActions?:Readonly<Record<string,LocalAction>>, map: (mapId: string, mapRevision: string) => boolean, route: (parameters: StoryParameters) => boolean, landmark: (parameters: StoryParameters) => boolean }} StoryContent */

const idPattern = /^[a-z0-9][a-z0-9.-]*$/;
const revisionPattern = /^[a-zA-Z0-9][a-zA-Z0-9._-]*$/;
/** @param {unknown} value @returns {value is string} */
const validId = value => typeof value === 'string' && value.length <= rules.idLength && idPattern.test(value);
/** @param {unknown} value @returns {value is string} */
const validRevision = value => typeof value === 'string' && value.length <= rules.idLength && revisionPattern.test(value);
/** @param {unknown} value @returns {value is string} */
const nonempty = value => typeof value === 'string' && value.length <= rules.textLength && Boolean(value.trim());

/** @param {string} text @returns {unknown} */
export function parseStoryFile(text) {
  if (text.length > rules.maxBytes || new TextEncoder().encode(text).length > rules.maxBytes) throw new Error('剧情包文件过大。');
  try { return JSON.parse(text); }
  catch { throw new Error('剧情包 JSON 格式无效。'); }
}

/** @param {unknown} input @param {StoryContent} content @returns {StoryPackage} */
export function loadStoryPackage(input, content) {
  const story = /** @type {StoryPackage} */ (structuredClone(input));
  /** @param {string} message @param {StoryChapter} [chapter] @param {StoryNode} [node] @returns {never} */
  function invalid(message, chapter, node) {
    const path = [story?.id ?? '?', chapter?.id, node?.id].filter(Boolean).join('/');
    throw new Error(`${path} ${message}`);
  }
  if (!story || (story.format !== undefined && story.format !== rules.format) || ![1,2].includes(story.schemaVersion) ||
      !validId(story.id) || !validRevision(story.version) || !Array.isArray(story.chapters) ||
      !story.chapters.length || story.chapters.length > rules.chapters) {
    invalid('剧情包格式或版本无效');
  }
  const modern=story.schemaVersion===2;
  const requires=story.requires??[];
  if((!modern&&['requires','contacts','conversations','schedule'].some(k=>Object.hasOwn(story,k)))||
      (modern&&story.format!==rules.format)||!Array.isArray(requires)||story.requires===null||
      new Set(requires).size!==requires.length)invalid('剧情能力声明无效');
  for(const app of requires)if(!validId(app)||!content.apps?.includes(app))invalid('未登记 App '+app);
  /** @param {string} app @param {StoryChapter} [chapter] @param {StoryNode} [node] */
  function need(app,chapter,node){
    if(!modern||!requires.includes(app))invalid('未声明 App '+app,chapter,node);
  }
  /** @param {Array<{id:string}>|undefined} rows @param {number} max */
  function ids(rows,max){
    if(rows===undefined)return new Set();
    if(!Array.isArray(rows)||rows.length>max||rows.some(r=>!validId(r?.id))||
        new Set(rows.map(r=>r.id)).size!==rows.length)invalid('清单无效、重复或超限');
    return new Set(rows.map(r=>r.id));
  }
  /** @param {StoryParameters} p @param {StoryChapter} [chapter] @param {StoryNode} [node] */
  function place(p,chapter,node){
    need('map',chapter,node);
    if(!validId(p?.mapId)||!validRevision(p.mapRevision)||!content.map(p.mapId,p.mapRevision)||
        !validId(p.landmarkId)||!content.landmark(p))invalid('地点或地图修订不可用 '+p?.landmarkId,chapter,node);
  }
  const people=ids(story.contacts,rules.contacts);
  const threads=ids(story.conversations,rules.conversations);
  const schedule=ids(story.schedule,rules.schedule);
  for(const person of story.contacts??[])if(!nonempty(person.name))invalid('联系人无效');
  for(const row of story.conversations??[]){
    need('messages');
    if(!nonempty(row.title)||!people.has(row.contact))invalid('会话或联系人无效');
  }
  for(const event of story.schedule??[]){
    need('schedule');
    if(!nonempty(event.title)||typeof event.time!=='string'||!/^([01][0-9]|2[0-3]):[0-5][0-9]$/.test(event.time))invalid('日程无效');
    place(event.place);
  }
  const notifications=new Set();
  const chapters = new Map();
  const allNodes = new Set();
  for (const [index, chapter] of story.chapters.entries()) {
    if (!validId(chapter?.id) || chapters.has(chapter.id) || !Array.isArray(chapter.nodes) ||
        allNodes.size + chapter.nodes.length > rules.nodes) invalid('章节无效、重复或节点过多', chapter);
    chapters.set(chapter.id, index);
    for (const node of chapter.nodes) {
      if (!validId(node?.id) || allNodes.has(node.id)) invalid('节点无效或重复', chapter, node);
      allNodes.add(node.id);
    }
  }
  for (const chapter of story.chapters) {
    const chapterNodes = new Set(chapter.nodes.map(node => node.id));
    if (!chapterNodes.has(chapter.entry)) invalid(`入口 ${chapter.entry} 不存在`, chapter);
    for (const node of chapter.nodes) {
      const successor = (/** @type {string | undefined} */ next) => {
        if (!next || !chapterNodes.has(next)) invalid(`后继 ${next ?? '?'} 不存在`, chapter, node);
      };
      if(node.status!==undefined&&(!modern||!schedule.has(node.status)||node.type==='end'))invalid('状态提示引用的日程不存在',chapter,node);
      if(node.presentation!==undefined||node.conversation!==undefined||node.place!==undefined){
        if(!modern||!['choice','dialogue'].includes(node.type)||!['phone','dialogue'].includes(node.presentation??'')||
          (node.presentation!=='phone'&&(node.place!==undefined||node.conversation!==undefined)))invalid('表现方式无效',chapter,node);
        if(node.presentation==='phone'){
          need('messages',chapter,node);
          if(!threads.has(node.conversation)||!('text' in node)||!nonempty(node.text))invalid('手机会话或消息无效',chapter,node);
          if(node.place!==undefined)place(node.place,chapter,node);
        }
      }
      if(node.notifications!==undefined){
        need('messages',chapter,node);
        ids(node.notifications,rules.messages);
        for(const mail of node.notifications){
          if(node.type==='end'||!threads.has(mail.conversation)||!nonempty(mail.text)||notifications.has(mail.id)||
              notifications.size>=rules.messages||(mail.expiresAfter!==undefined&&(!Number.isInteger(mail.expiresAfter)||
              mail.expiresAfter<=0||mail.expiresAfter>rules.maxLifetime)))invalid('通知内容、时限或会话无效',chapter,node);
          notifications.add(mail.id);
          if(mail.place!==undefined)place(mail.place,chapter,node);
          if(mail.options!==undefined){
            if(!Array.isArray(mail.options)||!mail.options.length||mail.options.length>rules.choices)invalid('通知回复无效',chapter,node);
            const options=new Set();
            for(const opt of mail.options){
              if(!validId(opt?.optionId)||!nonempty(opt.text)||options.has(opt.optionId)||
                (opt.decline!==undefined&&typeof opt.decline!=='boolean'))invalid('通知回复无效或重复',chapter,node);
              options.add(opt.optionId);
              successor(opt.next);
            }
          }
        }
      }
      switch (node.type) {
        case 'dialogue':
          if (!nonempty(node.text) || (node.speaker !== undefined && !nonempty(node.speaker))) invalid('对话内容无效', chapter, node);
          successor(node.next);
          break;
        case 'choice': {
          if (!Array.isArray(node.options) || !node.options.length || node.options.length > rules.choices) invalid('选项数量无效', chapter, node);
          if(modern&&node.text!==undefined&&!nonempty(node.text))invalid('选项提示无效',chapter,node);
          const options = new Set();
          for (const option of node.options) {
            if (!validId(option?.optionId) || options.has(option.optionId) || !nonempty(option.text)) invalid('无效或重复的选项', chapter, node);
            options.add(option.optionId);
            successor(option.next);
          }
          break;
        }
        case 'activity': {
          if (typeof node.action!=='string'||!Object.hasOwn(careerActions, node.action)) invalid(`未登记玩法 ${node.action}`, chapter, node);
          const parameters = node.parameters;
          if (!validId(parameters?.mapId) || !validRevision(parameters.mapRevision) || !content.map(parameters.mapId, parameters.mapRevision)) {
            invalid(`缺少地图 ${parameters?.mapId ?? '?'} 修订 ${parameters?.mapRevision ?? '?'}`, chapter, node);
          }
          const parameter=careerActions[node.action].parameter;
          if(parameter==='task'&&!content.localActions?.[node.action]?.(parameters))invalid('未登记或无效的校内任务 '+node.action,chapter,node);
          if(node.action==='visit')need('map',chapter,node);
          if(modern){
            const allowed=['mapId','mapRevision',parameter,...(node.action==='time-trial'?['budget']:[])];
            if(Object.keys(parameters).some(key=>!allowed.includes(key)))invalid('未登记玩法参数',chapter,node);
          }
          if (node.action === 'time-trial' && (!nonempty(parameters.routeCode) || !content.route(parameters))) invalid(`路线 ${parameters.routeCode ?? '?'} 不可用`, chapter, node);
          if (parameter === 'landmarkId' && (!validId(parameters.landmarkId) || !content.landmark(parameters))) invalid(`地标 ${parameters.landmarkId ?? '?'} 不可用`, chapter, node);
          if (parameters.budget !== undefined && (node.action !== 'time-trial' || typeof parameters.budget !== 'number' ||
              tuning190.budgetLimit(parameters.budget) !== parameters.budget)) invalid('配车预算只能在计时任务中设为 400 或 700', chapter, node);
          if (node.next !== undefined) {
            if (node.branches !== undefined || node.fallback !== undefined) invalid('固定后继与结果分支重复', chapter, node);
            successor(node.next);
          } else {
            if (!Array.isArray(node.branches) || !node.branches.length || node.branches.length > rules.branches) invalid('结果分支数量无效', chapter, node);
            successor(node.fallback);
            const facts = new Set(careerActions[node.action].facts);
            for (const branch of node.branches) {
              if (!branch || !['completed', 'failed', 'cancelled'].includes(branch.status)) invalid('结果状态无效', chapter, node);
              const hasLimit = branch.atMost !== undefined, hasValue = branch.equals !== undefined;
              if (branch.fact === undefined ? hasLimit || hasValue :
                !facts.has(branch.fact) || hasLimit === hasValue ||
                (hasLimit && (branch.fact !== 'timeMs' || !Number.isFinite(branch.atMost) || Number(branch.atMost) < 0)) ||
                (hasValue && (branch.fact === 'timeMs' || !nonempty(branch.equals)))) invalid('结果条件无效', chapter, node);
              successor(branch.next);
            }
          }
          break;
        }
        case 'end': {
          if (node.nextChapter !== undefined && !chapters.has(node.nextChapter)) invalid(`后继章节 ${node.nextChapter} 不存在`, chapter, node);
          if (node.nextChapter !== undefined && chapters.get(node.nextChapter) <= chapters.get(chapter.id)) invalid('后继章节必须位于本章之后', chapter, node);
          const rewards = new Set();
          if (node.rewards !== undefined && !Array.isArray(node.rewards)) invalid('奖励无效', chapter, node);
          for (const reward of node.rewards ?? []) {
            if (!validId(reward?.id) || rewards.has(reward.id) || (reward.scope !== 'chapter' && reward.scope !== 'attempt')) invalid('无效或重复的奖励', chapter, node);
            rewards.add(reward.id);
          }
          break;
        }
        default:
          invalid('未知节点类型', chapter, node);
      }
    }
  }
  return story;
}
