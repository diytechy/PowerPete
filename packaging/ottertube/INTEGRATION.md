# Game packs in OtterTube: phase-2 integration design

Status: design for phase 2, written after the phase-1 spike (2026-10-24). Nothing here has been applied to the
OtterTube repository yet. The coordinator widened the scope: one **generic "game pack" host** that can run any
third-party web game kept **outside** the repository: WebAssembly (Mighty Mike/Power Pete, later Bugdom,
Cro-Mag Rally) or plain JS. Mighty Mike is the first pack.

Phase-1 evidence lives next to this file:

| What | Where |
| --- | --- |
| Web build of the fork (local branch `web`, commit `acf9dc6`) | `X:\Pangea\PowerPete-web\` (`build-web\` = ASYNCIFY, `build-web-jspi\` = JSPI) |
| The patch as a file | `patches\0001-Web-WebAssembly-build-Emscripten-target-for-embeddin.patch` |
| Assembled pack (manifest, adapter, licence) | `X:\Pangea\packs\mighty-mike\` (made by `make-pack.mjs`) |
| Pad prototype, direct test page, generic pack-host page | `testpage\` (`pad.js`, `index.html`/`app.js`, `pack.html`/`packhost.js`) |
| Static server with the prototype `/packs/` route | `serve.mjs` |
| Playwright driver, perf scripts, Electron check | `drive.mjs`, `perf*.sh`, `electron-check.mjs` |

---

## 1. What phase 1 established

- **The build works.** It goes from the title screen to a game, then play, save, reload and restored save. It also covers the
  high-score name entry, pause/resume and quit. It runs in Playwright Chromium 156 and in the desktop's own Electron 44.9.1 /
  Chrome 152. The page runs under `script-src 'self' 'wasm-unsafe-eval'`, with no inline script, no eval and no CSP violations.
  - The output has no `eval` or `new Function` (`-sDYNAMIC_EXECUTION=0`, checked by grep).
  - Inline `EM_ASM` blocks are compiled into the JS file, not evaluated.
- **Sizes.**

  | Build | `.wasm` | `.js` | `.data` | Total |
  | --- | --- | --- | --- | --- |
  | ASYNCIFY | 1.98 MB (gzip 0.57) | 0.19 MB | 14.7 MB (gzip 7.6) | 16.1 MiB as a pack |
  | JSPI + wasm exceptions | 1.27 MB (gzip 0.41) | 0.19 MB | 14.7 MB | — |
- **Startup.** These timings are from this PC (Ryzen 9 5900X), served locally, with a cold profile.
  - **Unthrottled:** 0.8–2.6 s to the first frame, median about 1.1 s.
  - **CPU ×4 / ×6:** about 4–16 s; it is very noisy on the shared PC.
  - What dominates: the 14.7 MB `.data` fetch and unpack into MEMFS, plus compiling the wasm.
- **Frame rate.** Measured in a level while scrolling, 1920×1080, with the web defaults (below). The game simulates at a fixed
  32 Hz and draws in-between frames at the display rate.

  | GL | CPU ×1 | CPU ×4 | CPU ×6 |
  | --- | --- | --- | --- |
  | GPU (stands in for the Celeron's HD 500) | 59 fps / sim 31.6 | 52–58 fps / sim 30–31.6 | 38–52 fps / sim 25–31.6 |
  | SwiftShader (worst case: GL on the CPU) | 50–53 / 31.5 | 39–50 / 26–31 | 33–41 / 25–27 |

  The game's desktop defaults (2× "HQ stretch" plus the dithering filter) managed only **11–18 fps, sim 9–13** at 1920×1080
  with CPU ×4. That is why the web build turns both off (`WebHost_SetQuality` turns them back on for fast machines). A 5900X
  is roughly 6× a Celeron N3350 per core, so ×6 is the honest floor and ×4 is optimistic.
- **Input.** All three routes reached the game: CDP touch with one finger, two fingers (pad plus Fire, overlapping), a
  one-finger roll round the pad, JS-dispatched `PointerEvent`s, synthetic `KeyboardEvent`s, and calls to the exported functions.
- **Audio.** Audio routed into a page-owned `GainNode` produced a measurable signal.
  - SDL's Web Audio backend is given a facade over the host's context.
  - The facade is "sticky", because Pomme opens a probe device and SDL drops the context on close.
- **Saves.** Prefs, saves and high scores go to IndexedDB through IDBFS with `autoPersist`, under a per-pack folder. A save in slot 1
  survived a reload and restored (area 2, score 3000).

### The patch set (fork, branch `web`, +470/−11 lines in 12 files)

| File | Change |
| --- | --- |
| `CMakeLists.txt` | Under Emscripten:<br>- build SDL3 3.2.30 from source (static, no pthreads/camera/sensor);<br>- satisfy Pomme's `find_package(SDL3)` with an in-tree stub;<br>- skip `find_package(OpenGL)` and `GLRENDER`;<br>- no Data copy step;<br>- include `web/emscripten.cmake`. |
| `web/emscripten.cmake` | Link flags:<br>- `ASYNCIFY` (default) or `JSPI` plus `-fwasm-exceptions` (it swaps `-fexceptions` on both targets);<br>- `MODULARIZE`, `EXPORT_ES6`, `ENVIRONMENT=web`, `DYNAMIC_EXECUTION=0`, `ALLOW_MEMORY_GROWTH`, 64 MB initial, 4 MB stack;<br>- `GL_ENABLE_GET_PROC_ADDRESS`, `-lidbfs.js`, `--pre-js`;<br>- `--preload-file Data@/Data`, excluding `*.xcf` and `legalorig.tga`. |
| `web/pre.js` | - SDL hints through `ENV`: canvas selector from `canvas.id`, keyboard element (`#none` from the adapter), `SDL_TOUCH_MOUSE_EVENTS=0`;<br>- `XDG_CONFIG_HOME=/otpack/<id>` with IDBFS mounted there;<br>- the audio facade;<br>- `otPause`, `otResume` and `otQuit`. |
| `src/Heart/WebHost.c` + `webhost.h` | - Exports for virtual "needs" (the game's input abstraction) and scancodes, latched so that a quick tap is never lost;<br>- on-screen text, host quit, resume-to-pause-menu, quality, difficulty, state and frame counters;<br>- `WebHost_WaitForFrame` (an `EM_ASYNC_JS` wait on `requestAnimationFrame` that also holds the game while the host has paused it). |
| `Input.c` | - Ors in virtual needs and keys, and pops on-screen text;<br>- honours host quit (`CleanQuit()`, which throws `Pomme::QuitRequest`);<br>- applies pending quality and difficulty in the game's own loop. |
| `Window.c` | - Present pacing on `requestAnimationFrame`. Without it, the tweened in-game loop never yields and the tab freezes.<br>- No fullscreen and no window resizing: the page owns the canvas size through CSS, which SDL detects as "external size". |
| `Main.c`, `SDLRender.c`, `FilterThreads.c` | Web defaults: windowed, no dithering, no HQ stretch, one render thread. |
| `Cinema.c` | Tells the page when the high-score name entry opens and closes. |
| `Boot.cpp` | - Web hint defaults;<br>- notifies the page on exit (`Module.onGameExit`);<br>- no blocking message box on an uncaught error. |

Two gotchas for whoever embeds any Emscripten 6 module:

- **The factory promise settles late.** `createX()` settles only when `main()` returns, which under JSPI is when the game quits.
  Take the module from `onRuntimeInitialized`, because the options object *is* the module.
- **`--preload-file` needs `locateFile`.** It resolves the `.data` URL against the *page*, not the script, so always pass `locateFile`.

---

## 2. Architecture: a generic pack host

```
 user profile (outside every repo)          OtterTube (MIT, this repo)
 %APPDATA%\OtterTube\packs\                 ┌───────────────────────────────────────────────┐
   mighty-mike\  pack.json  adapter.js ───► │ desktop: app://ottertube/_packs/…  (validated) │
                 MightyMike.{js,wasm,data}  │ app: packs/index.ts  → dynamic GameMeta tiles  │
                 icon.png LICENSE.md NOTICE │      packs/mount.ts  → MountGame for every pack│
   arashi\ …                                │      ui/pad.ts       → on-screen pad (pointer  │
                                            │                        helper, multi-touch)    │
                                            └───────────────────────────────────────────────┘
```

- **A pack** is a folder with a `pack.json` manifest, an **adapter** ES module, and the game's files. The pack ships its
  own licence, notice and source pointer.
- **The host** is core-owned OtterTube code (MIT). It has four parts:
  - It finds packs and validates the manifests.
  - It shows a tile per valid pack for the bands the manifest allows.
  - It mounts a pack as an ordinary game. The SDK lifecycle, the pad, audio under the cap, pause, Home and quality all come
    from the host.
  - It knows nothing game-specific. Everything specific sits in the manifest (data) and the adapter (the pack's code).
- **Why not "one OtterTube game folder per pack"?** A game folder is one static tile and has no way to hide itself when its files are
  missing. The registry has no runtime availability check (`visibleGames`, registry.ts:147-153). Hiding the tile needs a
  core change either way, so the change goes where it scales: a pack index feeding the registry.
  - Fallback if the core owner prefers static tiles: a per-pack folder `app/src/games/<id>/` with MIT glue, plus a
    `meta.requiresPack` field that the registry filters against the pack index.

### 2.1 Manifest (`pack.json`, schema 1). Example: `X:\Pangea\packs\mighty-mike\pack.json`

| Field | Meaning / validation |
| --- | --- |
| `schema` | `1` |
| `id` | `^[a-z0-9]+(-[a-z0-9]+)*$`, ≤ 64, equals the folder name. The tile id becomes `pack-<id>`, which never collides with a game folder. |
| `title`, `blurb` | Strings. Shown on the tile and in the info sheet. |
| `icon` | A listed PNG/WebP file in the pack, or a Twemoji name. The game's art stays in the pack, never in the repo. |
| `adapter` | A listed `.js` file (ES module). |
| `runtime` | `wasm` or `js` (informational; CSP needs come from `csp`) |
| `csp` | Extra script-src keywords the pack needs. Only `wasm-unsafe-eval` is accepted; anything else rejects the pack. |
| `bands` | Subset of `AgeBand`. Intersected with the device's allowed bands. |
| `difficulty` | Optional `band → 'easy'\|'normal'\|'hard'`. Passed to the adapter. |
| `controls` | `Control[]` for `isPlayable` (Mighty Mike: `['directional']`, which the pad satisfies on touch-only devices). |
| `input.pad` | `{ id, kind: 'dpad8' \| 'dpad4' }` or absent |
| `input.buttons[]` | `{ id, label, aria?, size?: 'big', slot: 'primary'\|'secondary'\|'corner', mode?: 'play'\|'menu' }` |
| `input.actions` | Host action → control id (`up/down/left/right/confirm/back`). This is how the keyboard and gamepad (OtterTube's action bus) drive the pack. |
| `input.textEntry` | `'letters'` (on-screen A–Z, ⌫, OK) or absent |
| `licence` | `{ spdx, file, notice }`. Files listed. |
| `credits` | One line for the tile's info sheet |
| `source` | Where the corresponding source is (licence compliance) |
| `files` | `{ name: { size, sha256 } }`: the **only** files that are ever served. Names are flat (`^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$`). |

### 2.2 Adapter contract (the one code interface between OtterTube and a pack)

```ts
// adapter.js — default export
export default async function start(host: PackHost): Promise<PackInstance>;

interface PackHost {
  canvas: HTMLCanvasElement;                 // created by OtterTube inside host.root, with a unique id
  saveDir: string;                           // '/otpack/<id>' (IndexedDB key; unique per pack)
  audio: { context: AudioContext; destination: AudioNode } | null;   // the mount's bus, under the capped master
  quality: 'low' | 'high';
  difficulty: 'easy' | 'normal' | 'hard' | null;
  onExit(reason: 'quit' | 'error'): void;    // the game ended by itself (its own Quit) -> host.exit()
  onTextEntry(active: boolean): void;        // show/hide the on-screen letters
  log(msg: string): void;
}
interface PackInstance {
  input(controlId: string, down: boolean): void;   // pad/buttons/action-bus, by manifest control id
  text?(kind: 'char' | 'back' | 'done', ch?: string): void;
  pause(): void;  resume(): void;                  // resume may open the game's own pause menu
  quit(): Promise<void>;                           // the game's own quit path; resolves when it has exited
  setQuality?(level: 'low' | 'high'): void;
  state?(): { mode: 'play' | 'menu'; textEntry: boolean };   // drives the pad's context mode
}
```

The Mighty Mike adapter (`X:\Pangea\packs\mighty-mike\adapter.js`, about 90 lines, MIT glue) maps control ids to needs.
For example, `fire` maps to `kNeed_Attack`; `pause` maps to `UIPause` + `UIBack`, like Escape. The adapter also passes
`keyboardSelector: '#none'`, so SDL never listens to the page's keys, and it waits for `onRuntimeInitialized`.
`packhost.js` drove it end to end through the manifest pad: band g34 gave the Easy difficulty (5 hearts), the keyboard
moved and fired the player, and pause → resume opened the in-game QUIT/RESUME menu. Quit then lost the WebGL context.

**A built-in `keys` adapter** (OtterTube code) serves plain-JS games that only read the keyboard. With
`"adapter": "@keys"` plus `input.keys: { controlId: ['ArrowLeft', …] }`, the host dispatches `KeyboardEvent`s
(the `code`/`key` pair) to the pack's canvas. Phase 1 showed that route drives the SDL build too. Lifecycle for such packs
is limited to pause = suspend audio and stop the input feed, and Home = remove the canvas. That works for simple JS games.

**Trust.** Pack code runs in OtterTube's page with the page's privileges, including `window.otterDesktop`. The trust
boundary is the operator, who installs packs by hand into the profile. The hardened variant is in §8.

---

## 3. Where packs live and how they are served

### Desktop (Electron)

- **Folder.** `configDir()/packs/<id>/`, which is `%APPDATA%\OtterTube\packs\` (or `OTTERTUBE_CONFIG_DIR\packs`). An optional
  `config.packsDir` (absolute path) can override it. Nothing in the profile path is ever sent to the renderer.
- **Routes** on the existing `app://ottertube` handler (same origin, so no CSP or `onBeforeRequest` change):
  - `/_packs/index.json` holds the validated manifests, **re-serialised** with known fields only: no paths, no `files` map.
  - `/_packs/<id>/<file>` serves one file of one valid pack.
- **Validation.** This mirrors `parseAppRequest`/`authoriseMedia` (the prototype is `serve.mjs`, `readManifest`/`packFile`).
  - `parseAppRequest` gains a `packs` mount. It applies the same segment rules (no `..`, `:`, `%2f`, `%5c`, NUL, trailing dot or space,
    empty segments) and needs exactly 2 segments after `_packs`.
  - `id` must match `ID_RE` and the folder's realpath must sit **directly** under the packs root's realpath (no
    links out).
  - The file must be a key of the manifest's `files`. Its extension must be in a fixed MIME list:
    - `.js` → `text/javascript`
    - `.wasm` → `application/wasm` (already in `MIME`)
    - `.data` → `application/octet-stream`
    - `.png`, `.webp`, `.ogg`, `.mp3`, `.wav`, `.json`
    - `.md` → `text/plain` (for the licence sheet)
  - The realpath's parent must equal the pack folder, it must be a regular file, and its size must equal the manifest size.
  - `sha256` is verified once when the index is built (cached by path, size and mtime, like `MediaIds`). On a mismatch the
    whole pack is dropped and logged.
  - `pack.json` itself is never served; the index replaces it.
  - No Range support is needed. Send `X-Content-Type-Options: nosniff`.
- **Index refresh.** The index is rebuilt at start and on the existing catalogue-refresh trigger. There is no file watching.
- **Unit tests** reuse the media tests' attack cases: traversal, encoded slash, symlink out, unlisted file, wrong
  extension, size change and a bad manifest.

### Browser / dev mode

- **`npm run dev` / `vite preview`.** A small Vite plugin, `configureServer` + `configurePreviewServer`, serves the same
  `/_packs/…` routes, with the same validation code from a shared pure module, out of `OTTERTUBE_PACKS_DIR`. The default is
  the desktop folder (`%APPDATA%\OtterTube\packs`). If the directory is absent, the index is `{ "packs": [] }`.
- **e2e** sets `OTTERTUBE_PACKS_DIR=e2e/fixtures/packs`. These are two tiny **MIT test packs written for OtterTube**, both
  committed:
  - a JS pack, a canvas square that moves with the pad;
  - a WASM pack, a hand-written `.wat` → `.wasm` of about 200 bytes that exports pause/resume/quit counters. It proves that
    `'wasm-unsafe-eval'` and `application/wasm` work.
- **The production web build** (`dist/web`, PWA/hub) has no pack route, so no tile appears. NC-SA packs are never deployed to a
  server.

### Tile visibility

- **The launcher.** At boot, and on catalogue refresh, it fetches `_packs/index.json`.
  - In the desktop that comes from the bridge config. In the browser it is the same-origin path.
  - Each pack is validated again on the app side; the app never trusts the server blindly.
  - Each valid pack is added as a dynamic `GameMeta`: `id: 'pack-<id>'`, `section: 'play'`, the manifest bands, `levels: {}`,
    `controls`, `quality.webgl: 'optional'`.
- **Absent or invalid pack** means no entry, so no tile.
- **Gating.** Packs are not in `release.json`, because the operator installing a pack *is* the release decision. An optional parent
  toggle can follow later: `DeviceSettings.packs[id] = false`.
- **The registry.** `buildRegistry` takes an extra `dynamic: GameMeta[]` argument and validates it the same way. The meta and
  lazy-import globs stay as they are.
  - `contract.test.ts` and the e2e "every game folder" sweep are unaffected, since packs are not folders.
  - New tests mount the fixture packs.

---

## 4. Lifecycle mapping (`app/src/packs/mount.ts`, one `MountGame` for every pack)

| OtterTube | Pack host does |
| --- | --- |
| `mount(host)` | Create a `<canvas id="ot-pack-<n>">`, the pad and the letters inside `host.root`, and show a "Loading…" plate (the 14.7 MB `.data` takes seconds on the Celeron). `import('/_packs/<id>/<adapter>')`, then `start({...})`, then return `{ destroy }`. |
| `host.onPause` (first reason: hidden/parent/site/suspend) | `pad.releaseAll()`, then `inst.pause()`. The game freezes at its next frame wait. The whole AudioContext is already suspended app-wide (main.ts:68). |
| `host.onResume` | `inst.resume()`. Mighty Mike opens its own QUIT/RESUME menu if a level was running (verified), so play never restarts by surprise. |
| Home button / unconsumed Back / `host.exit()` → `signal` abort → `destroy()` | `destroy()` is synchronous and idempotent: detach the pad, call `inst.quit()`. When the quit resolves, or after 3 s regardless, lose the WebGL context (`WEBGL_lose_context`) and zero the canvas. Verified: the quit completed well under a second later, then the context was lost. |
| The game's own Quit (Mighty Mike title, TNT icon) | The adapter calls `onExit('quit')`, then the host calls `host.exit()`, which leads to the same teardown. |
| `host.quality.tier` / `onChange` | `low`/`medium` → `setQuality('low')`; `high` → `'high'`. |
| `host.band` | `difficulty = manifest.difficulty[band]` |
| Action bus (`host.actions`/`host.listen`) | `up/down/left/right/confirm/back` map through `manifest.input.actions` to `inst.input`. The pack host **consumes Back** while mounted (it maps to the game's pause menu), so Escape never exits mid-level. The reserved `home` action stays with the launcher. |
| `host.time.loop` | Not used. The pack runs its own loop, which `pause()` holds. |
| Saves | IndexedDB on the `app://ottertube` origin, database `/otpack/<id>` (IDBFS uses the mount path as the database name, so each pack needs its own folder). A parent "reset progress" should also `indexedDB.deleteDatabase('/otpack/<id>')` for each installed pack. |

**Audio under the volume cap needs one SDK addition** (core). Today `AudioService` exposes no node to connect into.
The per-mount bus already exists (audio.ts:309-337) and feeds the master `GainNode` at `min(volume, cap)`. Proposal:

```ts
interface AudioService {
  /** A node on this mount's bus (under the capped master) and its context, for engines with their own mixer. */
  output(): { context: AudioContext; destination: AudioNode } | null;
}
```

The pack host passes this to the adapter. SDL's Web Audio backend then writes into the bus through the facade in
`pre.js`, which never resumes, suspends or closes the host's context. The facade was verified with a page-owned
context, gain and analyser. Do not use `analyser().context`. It works by accident and would leave the analyser in the path.

**Gamepads.** SDL polls `navigator.getGamepads()` on its own, so a gamepad would drive both SDL and OtterTube's action bus.
Phase 2 should skip `SDL_INIT_GAMEPAD` in the web build (a pack-side one-liner) and let the action bus be the only
source.

---

## 5. The on-screen pad (core UI, reusable, configured per pack)

- **It must use OtterTube's pointer helper, not DOM pointer events.** On the touch monitor in raw-touch mode, contacts come
  in through `injectContact()` (app/src/input/pointer.ts:346). They are routed to helper bindings and **no DOM
  `PointerEvent` is dispatched**; only a synthetic `click` follows a clean tap. The phase-1 prototype (`pad.js`, DOM
  `pointerdown/move/up` with capture) proves the layout and the multi-touch semantics in Chromium, but it would not see
  the touch monitor.
  - Buttons: `press(el, {down, up, cancel})`.
  - D-pad: `press` gives the immediate direction on down, and `drag(el, {start, move, end, cancel}, {threshold: 0})` updates
    it. Track state per contact id, and treat the press `cancel` caused by the drag takeover as "continue".
  - The helper already fixes routing at down, so a sliding finger stays on its control, and it handles any number of
    simultaneous contacts.
- **D-pad.** 8 sectors of 45° with a dead zone of 22 % of the radius. Diagonals press two directions. The direction updates
  while the finger rolls; on release or cancel, everything is released.
- **Buttons by slot.**
  - `primary`: big, bottom-right.
  - `secondary`: a column cluster beside primary.
  - `corner`: top-right.
  - The top-left 120×120 px stays clear for Home.
  - `mode: 'play' | 'menu'` hides buttons by context. The host polls `inst.state()` every 250 ms; Mighty Mike's state comes from
    `WebHost_GetState()`.
- **Sizes.** Use at least 64 CSS px at 1080p (the prototype uses `clamp(56px, 9vmin, 96px)`; primary ×1.45, pad
  `clamp(150px, 30vmin, 260px)`). The controls are translucent and drawn over the game.
  - Mighty Mike's 832×480 frame letterboxes to about 1875×1080 on 16:9, so it nearly fills the screen and the pad overlaps HUD corners.
  - The option: shrink the canvas by a side gutter (CSS `inset: 0 var(--pad-gutter)`) when the screen is wider than the game.
  - The pick should be made on the real monitor, with a child.
- **Lost taps.** Taps are never lost. The game side latches "pressed since the last poll" (`WebHost.c`), so a 30 ms tap
  registers even when the game polls at 32 Hz.
- **Letters (high-score name).** The pack calls `onTextEntry(true)` and the host shows A–Z, ⌫ and OK. Characters go in
  through `text('char')`; ⌫ and OK are virtual Backspace and Return.
  - Verified: "OTTER" was entered, the high scores were saved, and the game returned to the title.
  - Move the panel to the bottom half so the name stays visible. In phase 1 it covered the line being typed.
  - **Recommendation: keep the letters, don't skip.** Names stay on the device (IndexedDB), are never sent anywhere, and never
    appear in the repository.

---

## 6. CSP

The only change is `'wasm-unsafe-eval'` in `script-src`, in both places. Electron enforces the header *and* the meta, so
it has to go in both.

- `app/index.html:9` (meta, filled by the `csp()` plugin): `script-src 'self'` becomes `script-src 'self' 'wasm-unsafe-eval'`.
  The dev server's extra `'unsafe-inline'` styles and `ws:` stay dev-only.
- `desktop/src/main/app-protocol.ts` `cspHeader()`: `"script-src 'self'"` becomes `"script-src 'self' 'wasm-unsafe-eval'"`.
  Update the desktop CSP unit test.

`'wasm-unsafe-eval'` allows compiling WebAssembly only. JS `eval`/`Function` stay blocked, and the build is verified free
of them. Nothing else is needed:

- Pack files are same-origin, so `script-src`/`connect-src 'self'` cover the import, `fetch(.wasm)` and `fetch(.data)`.
- No workers, no blob: scripts.
- Inline `style` changes are done through the CSSOM, which `style-src 'self'` allows.

Per pack type:

- **WASM packs** need only `'wasm-unsafe-eval'`. The Emscripten build must use `-sDYNAMIC_EXECUTION=0` and must not use
  `-sMAIN_MODULE`/dynamic linking.
- **Plain JS packs** need no change, provided there are:
  - no inline `<script>`;
  - no `eval`/`new Function`/string `setTimeout`;
  - no `javascript:` URLs;
  - no `style=` attributes in HTML;
  - no remote scripts.

  The host never loads a pack's HTML. It imports the adapter module, and the adapter builds DOM through the API.

**ArashiJS** (`X:\Arashi\stephank_arashi-js`, GPL-2.0, 2010) as a candidate pack:

- **It is not a game yet.** The `main` game state is empty (`// FIXME`), and only the title/attract and fly-in animations exist. It
  also has no player input beyond tracking the mouse position.
- **Its page breaks the strict CSP.**
  - jQuery 1.4 comes from `http://ajax.googleapis.com` (remote and blocked).
  - It uses two inline scripts, a `javascript:` link and an inline `style`.
- **The fix would be easy:** vendor jQuery or drop it (it only uses `$()` for 3 lookups), move the inline code into the
  adapter, and use the `@keys` adapter. The missing gameplay is the real blocker.
- **The original Arashi** (`X:\Arashi\pulkomandy_Arashi`, MIT, THINK C for classic Mac OS: 126 `.c`, 50 `.h`, resource
  forks) could be ported the way jorio ports Pangea games: Pomme + SDL + this Emscripten recipe.
  - It is MIT, so unlike the Pangea games a finished port **could** even be bundled in OtterTube.
  - It is a multi-week project. It is not a pack task.

---

## 7. PWA / service worker

- **Pack files are never precached.** The precache list is the Rollup outputs plus `app/public` (vite.config.ts:59-99), and packs
  are in neither.
- **One explicit guard.** In `app/sw.template.js`, requests under `/_packs/` are passed straight to the network, never cached,
  and never given the offline fallback (it already skips range and cross-origin requests). Add a unit test.
- **Keep artefacts out of git.**
  - `.gitignore`: `/packs/`, `*.wasm` and `*.data` outside `e2e/fixtures/`.
  - A registry-gate check fails if any `pack.json` or `*.wasm` above 4 KB is tracked outside `e2e/fixtures/packs/`.

---

## 8. Licences: keeping MIT, CC BY-NC-SA, LGPL and GPL apart

- **OtterTube (MIT)** contains only original host code: pack index and validation, mount, pad, letters, the desktop
  route, the CSP change and the MIT fixture packs. No game code, data, art or names of game assets are copied in.
- **Packs** live only in the user profile and are never committed or deployed.
  - **Mighty Mike pack**: game and data are CC BY-NC-SA 4.0 (© Pangea Software; portions © Iliyas Jorio).
    - The web patch is an adaptation, so it is shared under the same licence and lives in the operator's fork (branch `web`).
      `NOTICE.md` names the commit.
    - Pomme is MIT, except `IMA4.cpp`/`MACE.cpp` (LGPL-2.1, from FFmpeg; both are linked into the wasm) and `Cinepak.cpp`
      (LGPL, *not* built because `POMME_NO_VIDEO` is set). The LGPL relinking duty is met by full source availability.
    - SDL3 is zlib; the Emscripten runtime is MIT/NCSA; `adapter.js` is MIT glue.
    - Household, non-commercial use fits NC. Attribution and the licence are shown in the tile's info sheet (from
      `licence` and `credits`).
  - **A GPL pack** (for example a future ArashiJS) runs in the same page as MIT code. That is fine for private use: the operator
    combines them locally and nothing is distributed together.
    - If packs are ever distributed with OtterTube, or a stronger boundary is wanted, use the **isolated variant**:
      - Serve each pack from its own origin, `app://pack-<id>/` (same scheme, new host) in an `<iframe>`. Its own origin gives
        it its own IndexedDB, and it has no access to `window.otterDesktop`, because the preload runs only in the top frame.
      - The pad, lifecycle and volume go over `postMessage`.
      - CSP gains `frame-src app:`.
      - Raw-touch contacts still land on the host's pad, which stays in the top document.
    - Costs: the pack owns its own AudioContext (the volume cap is applied by the host's gain messages, not by graph
      routing), and there is about one frame of input latency.
- **Credits text for `CREDITS.md`** (a new section; the packs are not bundled):

  ```md
  ## Optional game packs (installed separately, not part of OtterTube)

  OtterTube can host web builds of third-party games that a household installs into its own profile
  (`%APPDATA%\OtterTube\packs\`). They are not distributed with OtterTube and are not covered by its MIT licence;
  each pack carries its own licence and notice, shown in the game's info sheet.

  - **Mighty Mike / Power Pete** — © 1995-2000 Pangea Software, Inc. (Mighty Mike is a trademark of Pangea
    Software, Inc.); source port © Iliyas Jorio (https://github.com/jorio/mightymike). CC BY-NC-SA 4.0
    (https://creativecommons.org/licenses/by-nc-sa/4.0/). The web build uses Pomme (MIT, with LGPL-2.1 parts
    from FFmpeg) and SDL 3 (zlib).
  ```

---

## 9. Bands, difficulty and content

- **Bands.** Use `g34`, `g56`, plus the opt-in showcase bands `g78`, `hs`, `college` and `adult`.
  - Not `k2` and younger. Reading the menus, aiming and the cartoon "weapons" fit grades 3 and up. The operator decides.
  - `controls: ['directional']`, which touch satisfies through the pad.
- **Difficulty.** Easy for `g34`/`g56` (verified: Easy starts with 5 hearts against 4 on Normal; according to the code,
  Easy also ends after the third of the five scenes); Normal for `g78` and up. The game's own Difficulty screen can still change it for that session.
- **Settings screen.** Its Video options (fullscreen, display, zoom) do nothing on the web, and keyboard rebinding is meaningless
  on touch. Phase 2 can hide the Settings icon in the web build, or leave it, since it is harmless.
- **The skip-level cheat** ("." + "N") and **demo recording** ("R" + "E") need a keyboard. With `keyboardSelector: '#none'`
  and the action bus mapping only directions, confirm and back, children cannot trigger them.

---

## 10. Performance and startup recommendations

- **Quality.** Ship `low` (1× frame, no dithering, display-rate tweening). Use `high` only when OtterTube's quality tier is `high`.
  - The fixed 32 fps mode (`uncapped=0`) was *worse* (26 fps): presents aligned to vsync miss the 31 ms sim slot.
- **ASYNCIFY or JSPI.** Both run. JSPI makes the wasm 36 % smaller and uses native wasm exceptions. Frame rates were within the
  noise of this shared PC (JSPI was ahead under SwiftShader and behind on the GPU).
  - JSPI needs Chromium ≥ 137; Electron 44 is Chrome 152.
  - **Recommendation:** ship ASYNCIFY in phase 2 (proven, any Chromium), and re-measure JSPI on the real Celeron.
- **Startup.** Show a loading plate and let the pad appear only after the first present.
  - The 14.7 MB `.data` is unpacked into memory at every start. Splitting it per scene needs lazy file loading in Pomme, which
    is out of scope.
  - Make sure the desktop route sends `Cache-Control: max-age` (immutable per pack hash), so V8 can cache the compiled wasm.
- **Measure on the real device before release.** Run `npm run perf`-style: in-level fps at 1920×1080, plus cold-start time.

---

## 11. Phase-2 work plan and size

| Owner | Work | Est. lines (code + tests) |
| --- | --- | --- |
| Core (app) | `packs/index.ts`: fetch + validate the index → dynamic `GameMeta` (registry gains a `dynamic` input) | 250 |
| Core (app) | `packs/mount.ts`: the `MountGame` for packs (loading plate, adapter start, lifecycle table §4, quality, Back consumption, teardown) | 300 |
| Core (app) | `ui/pad.ts` + CSS on the pointer helper (d-pad, slots, modes), `ui/letters.ts` | 350 |
| Core (SDK) | `AudioService.output()` plus a test | 40 |
| Core | CSP meta + `csp()` plugin, SW `/_packs/` bypass, Vite dev/preview `/_packs` middleware, `.gitignore` + gate check | 150 |
| Core tests | Unit: manifest validation, pad sectors and multi-contact through `injectContact`, lifecycle with a fake adapter. e2e: the two MIT fixture packs (tile shows, pad works, pause/Home teardown, CSP clean) | 500 |
| Desktop | `_packs` mount in `parseAppRequest`, a `packs.ts` index builder (realpath, list, size/sha256 cache), `cspHeader()`, tests | 400 |
| Pack (fork, `web` branch) | Skip `SDL_INIT_GAMEPAD`, optionally hide Settings, a `make-pack` script in the fork | 60 |
| Docs | BUILDING_A_GAME ("game packs" section), ASSUMPTIONS, CREDITS | 120 |

**Total: about 2,200 lines, roughly 2–3 builder-days.** Core is the critical path (about 1.5 days, including the pointer-helper
pad), desktop takes about 0.5–1 day in parallel after the current `desktop/src` lane merges, and the pack and docs need a few hours.
The biggest risks are the pad on raw touch, which needs testing on the real monitor, and Celeron startup time.

---

## 12. Open questions for the operator

1. **Bands.** Grades 3–6 plus the adult showcase bands, Easy for grades 3–6. Is that right? Should a parent toggle per pack exist from day one?
2. **High-score name.** On-screen letters (recommended), or skip with a fixed name?
3. **Pad over the game, or a narrower game with side gutters for the controls?** This is best decided on the touch monitor.
4. **The Settings icon in Mighty Mike.** Hide it on the web build, or leave it?
5. **Isolation.** Is same-page packs (simple, verified) fine for packs you build and install yourself, or do you want the per-origin
   iframe variant now, which matters for future GPL or community packs?
6. **Native releases.** May Cro-Mag Rally, Bugdom 2 and Otto Matic sit in Explore as keyboard/gamepad-only native apps (no touch)? Or wait
   for web packs? The community WASM builds of Bugdom and Cro-Mag Rally exist (`X:\Pangea\community\`) and use legacy GL
   emulation, so their Celeron performance is unknown.
