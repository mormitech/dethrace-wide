// Writes dist/game-manifest.json: the list of the game files the page downloads.
// A plain web server cannot list a folder, so the page needs this list.
// Usage: npm run manifest [-- <site folder>]   (default: dist). Reads <site folder>/game/DATA.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const site = path.resolve(process.argv[2] ?? path.join(here, '../dist'));
const root = path.join(site, 'game');

function list(dir, base = '') {
  const out = [];
  for (const e of fs.readdirSync(path.join(dir, base), { withFileTypes: true })) {
    const rel = base ? `${base}/${e.name}` : e.name;
    if (e.isDirectory()) out.push(...list(dir, rel));
    else if (e.isFile()) out.push({ path: rel, size: fs.statSync(path.join(dir, rel)).size });
  }
  return out;
}

if (!fs.existsSync(path.join(root, 'DATA'))) {
  console.error(`no game data: expected ${path.join(root, 'DATA')} (copy the DATA folder of the game there)`);
  process.exit(1);
}
const files = list(root, 'DATA');
fs.writeFileSync(path.join(site, 'game-manifest.json'), JSON.stringify({ files }));
console.log(`game-manifest.json: ${files.length} files, ${(files.reduce((n, f) => n + f.size, 0) / 1048576).toFixed(0)} MB`);
