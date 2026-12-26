// @ts-check
import assert from 'node:assert/strict';
import test from 'node:test';
import { resolve } from 'node:path';
import { parseOutDirArgs } from './cli-args.mjs';

function origParseArgs(scriptName, argv) {
  let outDir = '';
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--out-dir' && argv[i + 1]) outDir = argv[++i];
  }
  if (!outDir) {
    throw new Error(`Usage: node ${scriptName} --out-dir <dir>`);
  }
  return { outDir: resolve(outDir) };
}

test('parseOutDirArgs preserves exact legacy semantics across all CLI cases', () => {
  const scripts = [
    'render-cone-study.mjs',
    'verify-cone.mjs',
    'build-viewer.mjs',
    'generate-sweep.mjs',
    'render-pose-review.mjs',
  ];
  const argCases = [
    ['valid_relative', ['--out-dir', 'tmp/out']],
    ['valid_absolute', ['--out-dir', 'D:/FORZERO-2/build/scratch/out']],
    ['omitted', []],
    ['missing_value', ['--out-dir']],
    ['empty_value', ['--out-dir', '']],
    ['spaces_in_dir', ['--out-dir', 'tmp/dir with spaces/out']],
    ['chinese_in_dir', ['--out-dir', 'tmp/测试目录/输出']],
    ['repeated_out_dir', ['--out-dir', 'tmp/first', '--out-dir', 'tmp/second']],
    ['repeated_with_trailing_dangling', ['--out-dir', 'tmp/first', '--out-dir']],
    ['unknown_only', ['--foo', 'bar']],
    ['mixed_unknown_and_valid', ['--foo', 'bar', '--out-dir', 'tmp/ok', '--baz']],
    ['equals_form_ignored_like_original', ['--out-dir=tmp/eq']],
  ];

  for (const scriptName of scripts) {
    for (const [label, argv] of argCases) {
      let expRes, expErr, gotRes, gotErr;
      try { expRes = origParseArgs(scriptName, argv); } catch (e) { expErr = e.message; }
      try { gotRes = parseOutDirArgs(scriptName, argv); } catch (e) { gotErr = e.message; }
      assert.equal(gotErr, expErr, `${scriptName}/${label} error mismatch`);
      assert.deepEqual(gotRes, expRes, `${scriptName}/${label} result mismatch`);
    }
  }
});
