// After "vite build": puts the compiled engine next to the page (dist/engine/).
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const src = path.resolve(here, '../../build-web');
const dest = path.resolve(here, '../dist/engine');

fs.mkdirSync(dest, { recursive: true });
for (const f of ['dethrace.js', 'dethrace.wasm']) {
  const from = path.join(src, f);
  if (!fs.existsSync(from)) {
    console.error(`missing ${from}: run "npm run wasm" first`);
    process.exit(1);
  }
  fs.copyFileSync(from, path.join(dest, f));
}
console.log('engine copied to dist/engine/');
