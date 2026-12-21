# dethrace-wide in the browser (work in progress)

The engine, compiled to WebAssembly with Emscripten, drawn into a canvas through SDL2 (WebGL). Same software renderer as the desktop game.

```
npm install      # once
npm run wasm     # builds ../build-web/dethrace.js + .wasm (needs the Emscripten SDK, default ~/Code/emsdk)
npm run dev      # http://127.0.0.1:5173
```

Game data: for now it is read from `web/data` (a symlink to the Carmageddon folder, must contain `DATA/`), and loaded into the engine's memory file system on start. For hosting, the data goes to `dist/game/DATA` and `npm run manifest` lists it (`src/data.js` downloads that list).

Saved games and settings are kept in the browser (`/pref`, IndexedDB).
How it works: the game's own loops never return, so the build uses Asyncify and the SDL2 backend hands control back to the browser once a frame.
Not in the web build: network play, the console crash handler.
