// The C++ baker and the offline palette check share the runtime readers.
import {execFileSync} from 'node:child_process';
import {resolve} from 'node:path';

const root = resolve(import.meta.dirname, '..');
const python = process.env.PYTHON || (process.platform === 'win32' ? 'python' : 'python3');

export function bakeContent(script, check, args = []) {
  execFileSync(python, ['-X', 'utf8', 'scripts/' + script, ...args, ...(check ? ['--check'] : [])],
               {cwd: root, stdio: 'inherit'});
}
