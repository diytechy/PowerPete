// Runs inside the module factory, before main().
//
// The page creates the game with:
//   const game = await createMightyMike({
//     canvas,                       // required: the <canvas> SDL renders into; give it an id
//     saveDir: '/otpack/mighty-mike', // optional: virtual folder persisted to IndexedDB (prefs, saves, scores)
//     keyboardSelector: '#none',    // optional: element SDL listens to for keys ('#none' = none; default: the canvas)
//     audio: { context, destination }, // optional: route sound into the host's AudioContext/GainNode
//     onGameExit(ok) {},            // the game quit (its own Quit, or after game.otQuit())
//     onTextEntry(active) {},       // the high-score name entry opened/closed
//     locateFile: (name) => url,    // optional: where MightyMike.wasm / MightyMike.data live
//   });
//   game.otPause(); game.otResume(); game.otQuit();
//   game._WebInput_SetNeed(need, down); game._WebInput_SetScancode(sc, down); game._WebInput_TypeChar(code);

Module['preRun'] = Module['preRun'] || [];
Module['preRun'].push(function () {
	var canvas = Module['canvas'];
	var selector = Module['canvasSelector'] || (canvas && canvas.id ? '#' + canvas.id : '#canvas');

	// SDL reads hints from the environment; these override the defaults set in Boot.cpp.
	ENV['SDL_EMSCRIPTEN_CANVAS_SELECTOR'] = selector;
	ENV['SDL_EMSCRIPTEN_KEYBOARD_ELEMENT'] = Module['keyboardSelector'] || selector;
	ENV['SDL_TOUCH_MOUSE_EVENTS'] = '0';

	// Saves, prefs and high scores: Pomme puts them under $XDG_CONFIG_HOME/MightyMike.
	// IndexedDB is keyed by this mount path, so each pack must use its own folder.
	var dir = Module['saveDir'] || '/otpack/mighty-mike';
	ENV['XDG_CONFIG_HOME'] = dir;
	FS.mkdirTree(dir);
	FS.mount(IDBFS, { autoPersist: true }, dir);
	addRunDependency('otpack-saves');
	FS.syncfs(true, function (err) {
		if (err) console.warn('[mighty-mike] could not load saved data:', err);
		removeRunDependency('otpack-saves');
	});

	// Audio: SDL3's Web Audio backend uses Module.SDL3.audioContext if one is already there.
	// Hand it a thin facade over the host's context so its output goes into the host's gain node
	// (under the host's volume cap), and so SDL never resumes or closes the host's context.
	var audio = Module['audio'];
	if (audio && audio.context) {
		var ctx = audio.context;
		var dest = audio.destination || ctx.destination;
		var facade = {
			get sampleRate() { return ctx.sampleRate; },
			get state() { return ctx.state; },
			get currentTime() { return ctx.currentTime; },
			get destination() { return dest; },
			createScriptProcessor: function (size, inputs, outputs) { return ctx.createScriptProcessor(size, inputs, outputs); },
			createBuffer: function (channels, length, rate) { return ctx.createBuffer(channels, length, rate); },
			resume: function () { return Promise.resolve(); },	// the host owns the context's state
			suspend: function () { return Promise.resolve(); },
			close: function () { return Promise.resolve(); },	// never close the host's context
		};
		// Sticky: SDL sets audioContext = undefined after closing a device (Pomme opens a probe
		// device first), which would make it create a context of its own on the next open.
		Module['SDL3'] = Module['SDL3'] || {};
		Object.defineProperty(Module['SDL3'], 'audioContext', { get: function () { return facade; }, set: function () {}, configurable: true });
	}
});

// Host lifecycle. Pausing holds the game at its next presented frame (see WebHost.c).
Module['otPaused'] = false;
Module['otPause'] = function () {
	Module['otPaused'] = true;
	if (Module['_WebInput_ReleaseAll']) Module['_WebInput_ReleaseAll']();
};
Module['otResume'] = function (opts) {
	if (!Module['otPaused']) return;
	Module['otPaused'] = false;
	if (!(opts && opts.quiet) && Module['_WebHost_OnResume']) Module['_WebHost_OnResume']();	// opens the game's pause menu
	var hook = Module['otResumeHook'];
	Module['otResumeHook'] = null;
	if (hook) hook();
};
Module['otQuit'] = function () {
	if (Module['_WebHost_RequestQuit']) Module['_WebHost_RequestQuit']();
	Module['otResume']({ quiet: true });
};
