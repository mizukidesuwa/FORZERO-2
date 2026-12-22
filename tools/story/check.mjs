// Run the native import fixtures through the original validator and installed map providers.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import '../../../FORZERO-6/src/world/bundled-maps.js';
import { storyContent } from '../../../FORZERO-6/src/runtime/content-catalog.js';
import { loadStoryPackage, parseStoryFile } from '../../../FORZERO-6/src/race/story-package.js';

const read = path => readFile(new URL(path, import.meta.url),'utf8');
const base = await read('example.json');
const cases = JSON.parse(await read('cases.json'));
const content = {...storyContent,apps:['ride','messages','map','schedule','venues']};
const check = source => loadStoryPackage(parseStoryFile(source),content);
check(base);
for (const [from,to,valid] of cases) {
  assert.ok(base.includes(from), from);
  const run = ()=>check(base.replace(from,to));
  if (valid) run();
  else assert.throws(run, from);
}
console.log('FORZERO 6 accepted the story and matched all',cases.length,'validation cases.');
