// @ts-check
import { resolve } from 'node:path';

/**
 * Parse `--out-dir <dir>` preserving exact legacy cone-study CLI semantics.
 * @param {string} scriptName
 * @param {string[]} [argv]
 * @returns {{ outDir: string }}
 */
export function parseOutDirArgs(scriptName, argv = process.argv.slice(2)) {
  let outDir = '';
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--out-dir' && argv[i + 1]) outDir = argv[++i];
  }
  if (!outDir) {
    throw new Error(`Usage: node ${scriptName} --out-dir <dir>`);
  }
  return { outDir: resolve(outDir) };
}
