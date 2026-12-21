// Gets the game data into the engine's file system. For development it is fetched from the dev server
// (web/data); later this is where the player's own files (a folder or zip they pick) come in.
export async function loadGameData(FS, root, onProgress) {
  const res = await fetch('/game-manifest.json');
  if (!res.ok) throw new Error('game data not found: put the game in web/data (it needs a DATA folder)');
  const { files } = await res.json();
  const total = files.reduce((n, f) => n + f.size, 0) || 1;
  let done = 0;
  let next = 0;

  const ensureDir = (p) => {
    const parts = p.split('/').filter(Boolean);
    let cur = '';
    for (const part of parts) {
      cur += '/' + part;
      try { FS.mkdir(cur); } catch (e) { /* exists */ }
    }
  };

  async function worker() {
    while (next < files.length) {
      const f = files[next++];
      const r = await fetch('/game/' + f.path.split('/').map(encodeURIComponent).join('/'));
      if (!r.ok) throw new Error(`could not load ${f.path}`);
      const buf = new Uint8Array(await r.arrayBuffer());
      const dest = `${root}/${f.path}`;
      ensureDir(dest.slice(0, dest.lastIndexOf('/')));
      FS.writeFile(dest, buf);
      done += f.size;
      onProgress(done, total, f.path);
    }
  }
  await Promise.all(Array.from({ length: 6 }, worker));
}
