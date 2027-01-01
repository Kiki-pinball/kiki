import { join } from 'node:path';
import { includeIgnoreFile } from 'eslint/config';
import tsParser from '@typescript-eslint/parser';

export const sourceRules = [
	{
		files: ['**/*.{js,mjs,cjs,jsx,ts,mts,cts,tsx}'],
		rules: {
			curly: ['error', 'all'],
			'no-ternary': 'error',
		},
	},
	{
		files: ['**/*.jsx'],
		languageOptions: { parserOptions: { ecmaFeatures: { jsx: true } } },
	},
	{
		files: ['**/*.{ts,mts,cts,tsx}'],
		languageOptions: { parser: tsParser },
	},
];

export default [includeIgnoreFile(join(import.meta.dirname, '.prettierignore')), ...sourceRules];
