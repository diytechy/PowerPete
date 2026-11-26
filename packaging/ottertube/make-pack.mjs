// Assembles the Mighty Mike game pack (the folder OtterTube would find in the user profile).
//   node packaging/ottertube/make-pack.mjs [--isolated] [--no-special] [--repo <dir>] [buildDir] [outRoot]
// Defaults (relative to the PowerPete repo root):
//   buildDir: <repo>/build-web
//   outRoot:  <repo>/dist/ottertube-packs (or <repo>/dist/ottertube-packs-isolated with --isolated)
// --isolated: the manifest says "isolated": true (OtterTube runs the game in a sandboxed frame on its own origin,
//   app://mighty-mike.ottertube-pack/, never in OtterTube's page; docs/GAME_PACKS.md section 9). The game files are the same.
// Controls: OtterTube's second action button (`special`: keyboard X) is the next weapon while playing, and the pack's
//   own letter keys (`input.keys`) carry the rest: Z the previous weapon, C the radar. --no-special leaves `special`
//   out, for an OtterTube older than core batch 5 (it drops a manifest naming an action it does not know); the letter
//   keys are an unknown field there and are simply ignored.
// The pack is CC BY-NC-SA 4.0 material: built outputs are gitignored and never committed.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const defaultRepo = path.resolve(here, '..', '..');

let isolated = false;
let special = true;
let repoArg = process.env.POWERPETE_REPO || '';
const positional = [];

for (let i = 2; i < process.argv.length; i++) {
	const arg = process.argv[i];
	if (arg === '--isolated') {
		isolated = true;
	} else if (arg === '--no-special') {
		special = false;
	} else if (arg === '--repo') {
		repoArg = process.argv[++i] || '';
	} else if (arg.startsWith('--repo=')) {
		repoArg = arg.slice('--repo='.length);
	} else if (!arg.startsWith('--')) {
		positional.push(arg);
	}
}

const src = path.resolve(repoArg || defaultRepo);
const build = path.resolve(positional[0] || path.join(src, 'build-web'));
const outRoot = path.resolve(positional[1] || path.join(src, 'dist', isolated ? 'ottertube-packs-isolated' : 'ottertube-packs'));
const id = 'mighty-mike';
const out = path.join(outRoot, id);
fs.rmSync(out, { recursive: true, force: true });
fs.mkdirSync(out, { recursive: true });

const copy = (from, to = path.basename(from)) => fs.copyFileSync(from, path.join(out, to));
for (const f of ['MightyMike.js', 'MightyMike.wasm', 'MightyMike.data']) copy(path.join(build, f));
copy(path.join(here, 'pack-template', 'adapter.js'));
copy(path.join(src, 'packaging', 'MightyMike128.png'), 'icon.png');
copy(path.join(src, 'LICENSE.md'), 'LICENSE.md');

const git = (...a) => execFileSync('git', ['-C', src, ...a], { encoding: 'utf8' }).trim();
const commit = git('rev-parse', 'HEAD');
const branch = git('rev-parse', '--abbrev-ref', 'HEAD');
// the readable version OtterTube's parent area shows (its ruling of 2026-10-25, "Pack version label"): the game's own
// GAME_VERSION at the commit built, and the day the build was made (its main script's date)
const gameVersion = (() => {
	try { return /set\(GAME_VERSION\s+"([0-9A-Za-z.+_-]{1,32})"\)/.exec(git('show', `${commit}:CMakeLists.txt`))?.[1] ?? null; } catch { return null; }
})();
const builtDay = fs.statSync(path.join(build, 'MightyMike.js')).mtime.toLocaleDateString('en-CA');
const dirty = git('status', '--porcelain').length > 0;

fs.writeFileSync(path.join(out, 'NOTICE.md'), `# Mighty Mike (Power Pete) — web pack

Mighty Mike © 1995-2000 Pangea Software, Inc. Mighty Mike is a trademark of Pangea Software, Inc.
Re-released at https://github.com/jorio/mightymike under CC BY-NC-SA 4.0 with permission from Pangea Software, Inc.
Source port portions © 2021-2025 Iliyas Jorio. Licence: CC BY-NC-SA 4.0 (LICENSE.md, https://creativecommons.org/licenses/by-nc-sa/4.0/).

Changes: built for WebAssembly from a household fork (Power Pete title art) with an Emscripten web target
(branch \`${branch}\`, commit ${commit}${dirty ? ' + uncommitted changes' : ''}): SDL's GLES2/WebGL renderer, browser
frame pacing, host pause/quit, on-screen pad input, on-screen letters for the high-score name, IndexedDB saves.
These changes are shared under the same licence.

Bundled libraries:
- Pomme © 2020 Iliyas Jorio — MIT. Its IMA4.cpp and MACE.cpp derive from FFmpeg (© 2001-2003 the FFmpeg
  project, © 2002 Laszlo Torok) and are LGPL-2.1; cmixer.cpp derives from rxi's cmixer (MIT). Full source:
  https://github.com/jorio/Pomme
- SDL 3.2.30 © 1997-2025 Sam Lantinga — zlib licence. https://libsdl.org
- Emscripten runtime — MIT / University of Illinois NCSA.

adapter.js (the OtterTube glue) is original work under the MIT licence.
`);

const files = {};
for (const f of fs.readdirSync(out).sort()) {
	if (f === 'pack.json') continue;
	const buf = fs.readFileSync(path.join(out, f));
	files[f] = { size: buf.length, sha256: crypto.createHash('sha256').update(buf).digest('hex') };
}

const manifest = {
	schema: 1,
	id,
	title: 'Mighty Mike',
	blurb: 'Power Pete runs through a toy store full of crazy toys to rescue the bunnies.',
	icon: 'icon.png',
	adapter: 'adapter.js',
	runtime: 'wasm',
	...(isolated ? { isolated: true } : {}),
	csp: ['wasm-unsafe-eval'],
	section: 'play',
	bands: ['g34', 'g56', 'g78', 'hs', 'college', 'adult'],
	difficulty: { g34: 'easy', g56: 'easy', g78: 'normal', hs: 'normal', college: 'normal', adult: 'normal' },
	controls: ['directional'],
	input: {
		pad: { id: 'pad', kind: 'dpad8' },
		buttons: [
			{ id: 'fire', label: 'Fire', size: 'big', slot: 'primary' },
			{ id: 'weapon-prev', label: 'W\u2212', aria: 'Previous weapon', slot: 'secondary', mode: 'play' },
			{ id: 'weapon-next', label: 'W+', aria: 'Next weapon', slot: 'secondary', mode: 'play' },
			{ id: 'radar', label: 'Radar', slot: 'secondary', mode: 'play' },
			{ id: 'confirm', label: 'OK', aria: 'Confirm', slot: 'secondary', mode: 'menu' },
			{ id: 'pause', label: 'Pause', slot: 'corner' },
		],
		// keyboard / remote through OtterTube's action bus: Enter and Space fire while playing, confirm in menus;
		// X (the second action button, `special`) is the next weapon while playing
		actions: {
			up: 'pad-up', down: 'pad-down', left: 'pad-left', right: 'pad-right', confirm: { play: 'fire', menu: 'confirm' }, back: 'pause',
			...(special ? { special: { play: 'weapon-next' } } : {}),
		},
		// the pack's own keys (letters only; never W A S D X R, which the host maps): Z the previous weapon (beside X,
		// the next), C the radar. In menus Z is the previous item, as the W- button's control is.
		keys: { KeyZ: 'weapon-prev', KeyC: 'radar' },
		textEntry: 'letters',
		// SDL polls navigator.getGamepads() itself (the web build still inits SDL_INIT_GAMEPAD): the host must not
		// forward gamepad actions as well, or every button would arrive twice
		gamepad: 'native',
	},
	saves: 'indexeddb',
	licence: { spdx: 'CC-BY-NC-SA-4.0', file: 'LICENSE.md', notice: 'NOTICE.md' },
	credits: 'Mighty Mike © 1995-2000 Pangea Software, Inc.; source port © Iliyas Jorio. CC BY-NC-SA 4.0.',
	source: { project: 'https://github.com/jorio/mightymike', fork: `household fork (Power Pete title), branch ${branch}`, commit, dirty },
	...(gameVersion ? { version: gameVersion } : {}),
	built: builtDay,
	files,
};
fs.writeFileSync(path.join(out, 'pack.json'), JSON.stringify(manifest, null, '\t') + '\n');
const total = Object.values(files).reduce((s, f) => s + f.size, 0);
console.log(`pack ${id}${isolated ? ' (isolated)' : ''}${special ? '' : ' (no special)'}: ${Object.keys(files).length} files, ${(total / 1048576).toFixed(1)} MiB -> ${out}`);
