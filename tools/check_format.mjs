// Install Prettier in the parent of this checkout (npm install -D -E prettier@3.10.3).
// From the checkout, run node tools/check_format.mjs [--all | file ...].
// From a parent workspace, run node kiki/tools/check_format.mjs with the same options.
// Share the rules by exporting require('./kiki/.prettierrc.json') from .prettierrc.cjs
// and keep workspace exclusions in .prettierignore next to it.
// Without arguments, check working files changed since HEAD and new files.
import { execFileSync } from 'node:child_process';
import { existsSync, lstatSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import * as prettier from 'prettier';

function repositories() {
  if (existsSync('.git')) return ['.'];
  return readdirSync('.', { withFileTypes: true })
    .filter((entry) => entry.isDirectory() && existsSync(join(entry.name, '.git')))
    .map((entry) => entry.name);
}

function gitFiles(cwd, ...args) {
  return execFileSync('git', [...args, '-z'], { cwd, encoding: 'utf8' })
    .split('\0')
    .filter(Boolean);
}

function workingFiles(all) {
  const repos = repositories();
  if (!repos.length) {
    throw new Error('Run from a Git repository or a folder containing repositories.');
  }
  return repos.flatMap((repo) => {
    const tracked = all
      ? gitFiles(repo, 'ls-files', '--cached')
      : gitFiles(repo, 'diff', 'HEAD', '--name-only', '--diff-filter=ACMRT');
    const added = gitFiles(repo, 'ls-files', '--others', '--exclude-standard');
    return [...tracked, ...added].map((name) => join(repo, name));
  });
}

const args = process.argv.slice(2);
const all = args.length === 1 && args[0] === '--all';
const explicit = args.length > 0 && !all;
const files = explicit ? args : workingFiles(all);
const ignorePath = ['.gitignore', '.prettierignore'].filter((file) => existsSync(file));
let checked = 0;
let failures = 0;
for (const filepath of new Set(files)) {
  const stat = lstatSync(filepath, { throwIfNoEntry: explicit });
  if (!explicit && !stat?.isFile()) continue;
  if (!stat.isFile()) throw new Error(`Expected a regular file: ${filepath}`);
  const { ignored, inferredParser } = await prettier.getFileInfo(filepath, {
    ignorePath,
    resolveConfig: false,
  });
  if (ignored || !inferredParser) {
    if (explicit) console.log(`Skipped ${filepath} (${ignored ? 'ignored' : 'unsupported'})`);
    continue;
  }
  checked++;
  try {
    const config = await prettier.resolveConfig(filepath, { editorconfig: true });
    if (await prettier.check(readFileSync(filepath, 'utf8'), { ...config, filepath })) continue;
    console.error(filepath);
  } catch (error) {
    console.error(`${filepath}: ${error.message}`);
  }
  failures++;
}
console.log(`Prettier checked ${checked} files, ${failures} need attention.`);
if (failures) process.exitCode = 1;
