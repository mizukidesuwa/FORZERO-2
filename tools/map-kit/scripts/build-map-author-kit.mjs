import { createHash } from 'node:crypto';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import esbuild from 'esbuild';
import { mapAssetCatalogVersion, mapAssetDefinitions, mapAuthoringLimits, mapPackageFormat, mapPackageVersion } from '../src/data/map-authoring.js';
import { starter } from '../src/data/asset-examples.js';
import { deckFixture } from './fixtures/deck-contract.mjs';
import { previewScript } from './lib/asset-preview.mjs';
import { createDeterministicZip } from './deterministic-zip.mjs';

const root = resolve(import.meta.dirname, '..');

export async function makeMapEditorPage({ compact = false } = {}) {
  // Keep the embedded editor identical in LF and Windows autocrlf checkouts.
  const template = (await readFile(join(root,'src/ui/map-author-editor.html'),'utf8')).replaceAll('\r\n','\n');
  const editor = await esbuild.build({ absWorkingDir:root, entryPoints:[join(root,'src/ui/map-author-editor.js')],
    bundle:true, format:'iife', target:'es2022', write:false, minify:compact, legalComments:'none' });
  const catalog = { version: mapAssetCatalogVersion, assets: mapAssetDefinitions };
  return template.replace('<!-- @catalog -->', () => JSON.stringify(catalog, null, compact ? 0 : 2).replaceAll('<','\\u003c'))
    .replace('<!-- @editor -->', () => '<script>\n'+editor.outputFiles[0].text.replace(/<\/script/gi,'<\\/script')+'</script>');
}

export async function makeMapAuthorKit() {
  const { version } = JSON.parse(await readFile(join(root, '../../version.json'), 'utf8'));
  const assetCatalog = { version: mapAssetCatalogVersion, assets: mapAssetDefinitions };
  const examplePerformanceBudget = JSON.parse(await readFile(join(root, 'scripts/fixtures/map-author-budget.json'), 'utf8'));
  const kit = {
    gameVersion: version, upstreamVersion: "6.0.5", nativePreview: "desktop-source-build", mapFormat: mapPackageFormat, mapFormatVersion: mapPackageVersion,
    assetCatalogVersion: mapAssetCatalogVersion, limits: mapAuthoringLimits, examplePerformanceBudget,
  };
  const encode = data => JSON.stringify(data, null, 2) + '\n';
  const catalogMarkdown = ['# FORZERO Public Map Assets', '', 'Game ' + version + ' · Asset catalog ' + mapAssetCatalogVersion, ''];
  for (const [id, asset] of Object.entries(mapAssetDefinitions)) {
    catalogMarkdown.push('## ' + id, '', asset.description, '', asset.collision, '',
      'Available from asset catalogue version ' + asset.since + '.', '',
      '| Parameter | Type | Unit | Default | Allowed values |', '| --- | --- | --- | --- | --- |');
    for (const [parameter, definition] of Object.entries(asset.parameters)) {
      const choices = definition.values?.join(', ') ?? (definition.min !== undefined ? definition.min + ' to ' + definition.max : '—');
      catalogMarkdown.push('| `' + parameter + '` | ' + definition.type + ' | ' + (definition.unit ?? '—') + ' | ' +
        (definition.required ? 'Required' : String(definition.default)) + ' | ' + choices + ' |');
    }
    catalogMarkdown.push('', 'Emitter source in `' + asset.source + '`.', '');
  }
  const html = await makeMapEditorPage();
  // Bundle only the converter; game data and executables stay in the checkout.
  const ride = await esbuild.build({absWorkingDir:root,entryPoints:['scripts/ride.mjs'],
    platform:'node',bundle:true,format:'esm',target:'node22',write:false,legalComments:'none'});
  const data = [
    ['scripts/ride.mjs',ride.outputFiles[0].contents],
    ['map-editor.html', html],
    ['MAP-KIT.json', encode(kit)],
    ['ASSETS.md', catalogMarkdown.join('\n')],
    ['ASSETS.json', encode(assetCatalog)],
    ['package.json', encode({ private: true, type: 'module' })],
    ['scripts/lib/preview-browser.js', await previewScript()],
    ['examples/straight.json', encode(starter())],
    ['examples/deck.json', encode(JSON.parse(deckFixture))],
    ['stories/deck-story.json', await readFile(join(root,'scripts/fixtures/deck-story.json'))],
    ['LICENSE', await readFile(join(root, '../../LICENSE'))],
  ];
  const files = (await readFile(join(root,'sources.txt'),'utf8')).trim().split(/\r?\n/);
  for (const file of files) {
    if (!/^[a-zA-Z0-9_.\/-]+$/.test(file) || file.split('/').includes('..')) throw Error('Invalid source: '+file);
    if (!/^(src\/|scripts\/lib\/|scripts\/assets.mjs$|scripts\/verify-asset-authoring.mjs$|FORMAT\.md$|README\.md$|COMPATIBILITY\.md$)/.test(file)) continue;
    const name = file === 'src/world/maps/packs/tai-tam-tuk.json' ? 'tai-tam-tuk.json' : file;
    data.push([name, await readFile(join(root, file))]);
  }
  for (const id of ['harbor','riverworks','cycle-crossing']) {
    data.push(['examples/'+id+'.json',await readFile(join(root,'scripts/fixtures/'+id+'-ugc.json'))]);
  }
  const checked = data.map(([name, contents]) => ({ name, data: Buffer.from(contents) }));
  return { filename: `FORZERO-2-map-kit-${version}.zip`, archive: createDeterministicZip(checked), editor: html };
}

if (process.argv[1] && pathToFileURL(resolve(process.argv[1])).href === import.meta.url) {
  const { filename, archive, editor } = await makeMapAuthorKit();
  const outputDir = resolve(root, '../../build/map-kit');
  await mkdir(outputDir, { recursive: true });
  await writeFile(join(outputDir, filename), archive);
  await writeFile(join(outputDir, 'map-editor.html'), editor);
  console.log(join(outputDir,filename), createHash('sha256').update(archive).digest('hex'));
}
