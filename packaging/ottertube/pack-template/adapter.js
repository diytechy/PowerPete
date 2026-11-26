// OtterTube pack adapter for Mighty Mike (WebAssembly build of the Power Pete fork, branch "web").
// This glue file is original work released under the MIT licence; the game it loads
// (MightyMike.js/.wasm/.data) is CC BY-NC-SA 4.0 — see LICENSE.md and NOTICE.md in this folder.
//
// Adapter contract (proposed for OtterTube phase 2):
//   export default async function start(host) -> instance
//   host:     { canvas, saveDir, audio: { context, destination } | null, quality: 'low'|'high',
//               difficulty: 'easy'|'normal'|'hard'|null, onExit(reason), onTextEntry(active), log(msg) }
//   instance: { input(controlId, down), text(kind, char?), pause(), resume(), quit(): Promise<void>,
//               setQuality(level), state(): { mode: 'play'|'menu', textEntry: boolean }, stats() }

const NEED = { Up: 0, Down: 1, Left: 2, Right: 3, Attack: 4, NextWeapon: 5, PrevWeapon: 6, Radar: 7, ToggleMusic: 8,
	UIUp: 9, UIDown: 10, UILeft: 11, UIRight: 12, UIPrev: 13, UINext: 14, UIConfirm: 15, UIBack: 16, UIPause: 17 };
const BINDINGS = {
	'pad-up': [NEED.Up, NEED.UIUp], 'pad-down': [NEED.Down, NEED.UIDown],
	'pad-left': [NEED.Left, NEED.UILeft], 'pad-right': [NEED.Right, NEED.UIRight],
	fire: [NEED.Attack], 'weapon-prev': [NEED.PrevWeapon, NEED.UIPrev], 'weapon-next': [NEED.NextWeapon, NEED.UINext],
	radar: [NEED.Radar], confirm: [NEED.UIConfirm], pause: [NEED.UIPause, NEED.UIBack], back: [NEED.UIBack],
};
const SC_RETURN = 40, SC_BACKSPACE = 42;
const QUALITY = { low: [0, 0, 1], high: [1, 1, 1] };	// hq stretch, dithering filter, uncapped frame rate

export default async function start(host) {
	const here = (name) => new URL(name, import.meta.url).href;
	const { default: createMightyMike } = await import(here('MightyMike.js'));
	let textEntry = false;
	let exited = false;
	const exitWaiters = [];

	// The factory's promise settles only when main() returns (with JSPI: when the game quits), so the
	// module object (the options object itself) is taken from onRuntimeInitialized.
	const opts = {
		canvas: host.canvas,
		locateFile: here,
		saveDir: host.saveDir,
		keyboardSelector: '#none',			// the host's own input bus drives the game; no window key listeners
		audio: host.audio || undefined,
		print: (s) => host.log?.(s),
		printErr: (s) => host.log?.(s),
		onTextEntry: (active) => { textEntry = active; host.onTextEntry?.(active); },
		onGameExit: (ok) => {
			exited = true;
			exitWaiters.splice(0).forEach((r) => r());
			host.onExit?.(ok ? 'quit' : 'error');
		},
	};
	const ready = new Promise((resolve, reject) => {
		opts.onRuntimeInitialized = () => resolve(opts);
		opts.onAbort = (what) => reject(new Error('mighty-mike aborted: ' + what));
	});
	createMightyMike(opts).catch((e) => host.log?.('mighty-mike: ' + e));
	const game = await ready;
	if (host.quality) game._WebHost_SetQuality(...QUALITY[host.quality === 'high' ? 'high' : 'low']);
	const DIFFICULTY = { easy: 0, normal: 1, hard: 2 };
	if (host.difficulty in DIFFICULTY) game._WebHost_SetDifficulty(DIFFICULTY[host.difficulty]);

	return {
		input(control, down) {
			if (exited) return;
			for (const n of BINDINGS[control] || []) game._WebInput_SetNeed(n, down ? 1 : 0);
		},
		text(kind, ch) {
			if (exited) return;
			if (kind === 'char') { game._WebInput_TypeChar(ch.charCodeAt(0)); return; }
			const sc = kind === 'back' ? SC_BACKSPACE : SC_RETURN;
			game._WebInput_SetScancode(sc, 1);
			setTimeout(() => game._WebInput_SetScancode(sc, 0), 60);
		},
		pause() { if (!exited) game.otPause(); },
		resume() { if (!exited) game.otResume(); },
		quit() {
			if (exited) return Promise.resolve();
			const p = new Promise((r) => exitWaiters.push(r));
			game.otQuit();
			return p;
		},
		setQuality(level) { if (!exited) game._WebHost_SetQuality(...QUALITY[level === 'high' ? 'high' : 'low']); },
		state() {
			if (exited) return { mode: 'menu', textEntry: false };
			const s = game._WebHost_GetState();
			return { mode: (s & 1) && !(s & 2) ? 'play' : 'menu', textEntry };
		},
		stats() { return exited ? null : { presents: game._WebHost_GetPresentCount(), sims: game._WebHost_GetSimFrameCount() }; },
	};
}
