import { readFile } from 'node:fs/promises';

const pkg = JSON.parse(await readFile(new URL('./node_modules/cydoc/package.json', import.meta.url), 'utf8'));
const repository = typeof pkg.repository === 'string' ? pkg.repository : pkg.repository?.url;
if (pkg.name !== 'cydoc' || pkg.version !== '0.2.0' ||
    repository !== 'git+https://github.com/MrMybal/CyDoc.git') {
  throw new Error('Documentation requires the official CyDoc Reader 0.2.0 local package.');
}
console.log(`CyDoc Reader ${pkg.version}`);
