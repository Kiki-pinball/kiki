// Install the tools in the parent of this checkout:
// npm install -D -E prettier@3.10.3 eslint@10.17.0 @typescript-eslint/parser@8.79.0 typescript@6.0.3
// From the checkout, run node tools/check_format.mjs [--all | file ...].
// From a parent workspace, run node kiki/tools/check_format.mjs with the same options.
// Share the rules by exporting require('./kiki/.prettierrc.json') from .prettierrc.cjs
// and importing sourceRules from './kiki/eslint.config.mjs' in the workspace ESLint config.
// Both tools use .prettierignore for workspace exclusions.
// Without arguments, check working files changed since HEAD and new files.
import { execFileSync } from 'node:child_process';
import { existsSync, lstatSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { ESLint } from 'eslint';
import * as prettier from 'prettier';
import { isNative, nativeFormat } from './native_format.mjs';

function repositories() {
	if (existsSync('.git')) {
		return ['.'];
	}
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
		let tracked;
		if (all) {
			tracked = gitFiles(repo, 'ls-files', '--cached');
		} else {
			tracked = gitFiles(repo, 'diff', 'HEAD', '--name-only', '--diff-filter=ACMRT');
		}
		const added = gitFiles(repo, 'ls-files', '--others', '--exclude-standard');
		return [...tracked, ...added].map((name) => join(repo, name));
	});
}

const args = process.argv.slice(2);
if (args[0] === '--write') {
	const paths = args.slice(1);
	const native = paths.filter(isNative);
	const other = paths.filter((path) => !isNative(path));
	if (native.length) {
		const { checked, failures } = nativeFormat(native, true);
		console.log(`Formatted ${checked} native files, ${failures} need attention.`);
		if (failures) {
			process.exitCode = 1;
		}
	}
	if (other.length || !paths.length) {
		const prettierCli = fileURLToPath(import.meta.resolve('prettier/bin/prettier.cjs'));
		execFileSync(process.execPath, [prettierCli, '--write', ...other], { stdio: 'inherit' });
	}
	process.exit(process.exitCode ?? 0);
}
const all = args.length === 1 && args[0] === '--all';
const explicit = args.length > 0 && !all;
let files = args;
if (!explicit) {
	files = workingFiles(all);
}
const eslint = new ESLint();
const ignorePath = ['.gitignore', '.prettierignore'].filter((file) => existsSync(file));
let checked = 0;
let failures = 0;
const native = [];
for (const filepath of new Set(files)) {
	const stat = lstatSync(filepath, { throwIfNoEntry: explicit });
	if (!explicit && !stat?.isFile()) {
		continue;
	}
	if (!stat.isFile()) {
		throw new Error(`Expected a regular file: ${filepath}`);
	}
	if (isNative(filepath)) {
		native.push(filepath);
		continue;
	}
	const { ignored, inferredParser } = await prettier.getFileInfo(filepath, {
		ignorePath,
		resolveConfig: false,
	});
	if (ignored || !inferredParser) {
		if (explicit && ignored) {
			console.log(`Skipped ${filepath} (ignored)`);
		} else if (explicit) {
			console.log(`Skipped ${filepath} (unsupported)`);
		}
		continue;
	}
	checked++;
	try {
		const config = await prettier.resolveConfig(filepath, { editorconfig: true });
		const source = readFileSync(filepath, 'utf8');
		const formatted = await prettier.check(source, { ...config, filepath });
		let errors = 0;
		if (/\.(?:[cm]?[jt]s|[jt]sx)$/u.test(filepath)) {
			const [result] = await eslint.lintText(source, { filePath: filepath });
			errors = result.errorCount;
			for (const { line, column, message, severity } of result.messages) {
				if (severity === 2) {
					console.error(`${filepath}:${line}:${column} ${message}`);
				}
			}
		}
		if (formatted && !errors) {
			continue;
		}
		if (!formatted) {
			console.error(`${filepath} needs formatting`);
		}
	} catch (error) {
		console.error(`${filepath}: ${error.message}`);
	}
	failures++;
}
if (native.length) {
	const result = nativeFormat(native, false);
	checked += result.checked;
	failures += result.failures;
	if (explicit && !result.checked) {
		console.log('Skipped ignored native files.');
	}
}
console.log(`Checked ${checked} files, ${failures} need attention.`);
if (failures) {
	process.exitCode = 1;
}
