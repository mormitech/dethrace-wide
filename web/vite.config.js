// Dev environment for the web build.
//  /engine/*  the compiled engine (../build-web/dethrace.js and .wasm)
//  /game/*    the game data, from ./data (development only, will be replaced by the player's own files)
import { defineConfig } from 'vite';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const engineDir = path.resolve(here, '../build-web');
const dataDir = path.join(here, 'data');

function listFiles(dir, base = '') {
  const out = [];
  for (const e of fs.readdirSync(path.join(dir, base), { withFileTypes: true })) {
    const rel = base ? `${base}/${e.name}` : e.name;
    const full = path.join(dir, rel);
    const st = fs.statSync(full); // follows the data symlink
    if (st.isDirectory()) out.push(...listFiles(dir, rel));
    else if (st.isFile()) out.push({ path: rel, size: st.size });
  }
  return out;
}

function serveFrom(prefix, root) {
  return (req, res, next) => {
    if (!req.url.startsWith(prefix)) return next();
    const rel = decodeURIComponent(req.url.slice(prefix.length).split('?')[0]);
    const file = path.join(root, rel);
    if (!file.startsWith(root) || !fs.existsSync(file) || !fs.statSync(file).isFile()) {
      res.statusCode = 404;
      return res.end('not found');
    }
    if (file.endsWith('.wasm')) res.setHeader('Content-Type', 'application/wasm');
    else if (file.endsWith('.js')) res.setHeader('Content-Type', 'text/javascript');
    else res.setHeader('Content-Type', 'application/octet-stream');
    res.setHeader('Content-Length', fs.statSync(file).size);
    fs.createReadStream(file).pipe(res);
  };
}

const devAssets = {
  name: 'dethrace-dev-assets',
  configureServer(server) {
    server.middlewares.use((req, res, next) => {
      if (req.url.split('?')[0] !== '/game-manifest.json') return next();
      if (!fs.existsSync(path.join(dataDir, 'DATA'))) {
        res.statusCode = 404;
        return res.end(JSON.stringify({ error: 'web/data/DATA not found: put the game data in web/data' }));
      }
      // only the game's DATA folder is needed
      const files = listFiles(dataDir, 'DATA');
      res.setHeader('Content-Type', 'application/json');
      res.end(JSON.stringify({ files }));
    });
    server.middlewares.use(serveFrom('/game/', dataDir));
    server.middlewares.use(serveFrom('/engine/', engineDir));
    server.middlewares.use((req, res, next) => {
      res.setHeader('Cross-Origin-Opener-Policy', 'same-origin');
      res.setHeader('Cross-Origin-Embedder-Policy', 'require-corp');
      next();
    });
  },
};

// the engine files are not hashed, so they are fetched as engine/dethrace.wasm?v=<build id>: a new build is a new URL
const buildId = (process.env.GITHUB_SHA ?? String(Date.now())).slice(0, 12);

export default defineConfig({
  define: { __BUILD_ID__: JSON.stringify(buildId) },
  base: './', // relative paths: the site can live in any folder
  plugins: [devAssets],
  server: { port: 5173, fs: { strict: false } },
});
