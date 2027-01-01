import { spawnSync } from 'node:child_process';
import { globSync, readFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { join } from 'node:path';

export function isNative(file) {
	return /\.(?:[ch]|[ch](?:pp|xx|\+\+)|cc|hh|inl|ipp|tpp|ixx|cppm)$/iu.test(file);
}

function formatter() {
	if (process.env.CLANG_FORMAT) {
		return process.env.CLANG_FORMAT;
	}
	// Prefer the same LLVM version as the VS Code C/C++ extension.
	const matches = globSync('.vscode/extensions/ms-vscode.cpptools-*/LLVM/bin/clang-format{,.exe}', {
		cwd: homedir(),
	});
	const bundled = matches.sort((a, b) => a.localeCompare(b, 'en', { numeric: true })).at(-1);
	if (bundled) {
		return join(homedir(), bundled);
	}
	return 'clang-format';
}

// The workspace includes headers and platform-specific files without compile commands.
// Check the '?' token without preprocessing. Skip comments, quoted text and raw strings.
function checkTernaries(file) {
	const source = readFileSync(file, 'utf8');
	const comments = /\/\/(?:\\\r?\n|[^\r\n])*|\/\*[\s\S]*?\*\//;
	const rawString = /R"([^\s()\\]{0,16})\([\s\S]*?\)\1"/;
	const quoted = /"(?:\\[\s\S]|[^"\\])*"|'(?:\\[\s\S]|[^'\\\n])+'/;
	const number = /\b\d[\w']*/;
	const tokens = new RegExp(
		[comments, rawString, quoted, number, /\?/].map((pattern) => pattern.source).join('|'),
		'gu',
	);
	let line = 1;
	let start = 0;
	let valid = true;
	for (const token of source.matchAll(tokens)) {
		if (token[0] !== '?') {
			continue;
		}
		line += source.slice(start, token.index).split('\n').length - 1;
		start = token.index;
		console.error(file + ':' + line + ': ternary expression');
		valid = false;
	}
	return valid;
}

export function nativeFormat(files, write) {
	const command = formatter();
	// Overlay only the common rules on repositories with their own clang-format style.
	const style =
		'BasedOnStyle: InheritParentConfig, UseTab: ForIndentation, TabWidth: 2, IndentWidth: 2, AccessModifierOffset: -2, InsertBraces: true';
	const failed = new Set();
	let checked = 0;
	// Keep command lines short on Windows. Verbose output lists only non-ignored files.
	let batchSize = 64;
	if (write) {
		batchSize = 1;
	}
	for (let i = 0; i < files.length; i += batchSize) {
		const options = ['--verbose'];
		if (write) {
			// InsertBraces can skew clang-format's line-ending detection on short files.
			let ending = 'LF';
			if (readFileSync(files[i], 'utf8').includes('\r\n')) {
				ending = 'CRLF';
			}
			options.push('-i', '--style={' + style + ', LineEnding: ' + ending + '}');
		} else {
			options.push('--style={' + style + '}', '--dry-run', '--Werror', '--ferror-limit=1');
		}
		const result = spawnSync(command, [...options, '--', ...files.slice(i, i + batchSize)], {
			encoding: 'utf8',
			windowsHide: true,
		});
		if (result.error) {
			throw result.error;
		}
		const names = [...result.stderr.matchAll(/^Formatting \[\d+\/\d+\] (.+)$/gmu)];
		const issues = [
			...result.stderr.matchAll(/^(.+):\d+:\d+: error: .* \[-Wclang-format-violations\]$/gmu),
		];
		if (result.status !== 0 && (!issues.length || write || result.status !== 1)) {
			throw new Error(result.stderr || 'clang-format failed');
		}
		for (const [, file] of issues) {
			console.error(file + ' needs formatting');
			failed.add(file);
		}
		for (const [, file] of names) {
			checked++;
			if (!checkTernaries(file)) {
				failed.add(file);
			}
		}
	}
	return { checked, failures: failed.size };
}
