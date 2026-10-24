// WEB HOST BRIDGE (Emscripten builds only)
// Exported entry points (Module._WebInput_*, Module._WebHost_*) let the embedding page drive the game
// without synthesising DOM events: an on-screen pad sets "needs" (the game's own input abstraction),
// the host can pause, resume and quit the game, and the page can type letters for the high-score name.

#ifdef __EMSCRIPTEN__

#include <emscripten.h>
#include <SDL3/SDL.h>
#include "myglobals.h"
#include "structures.h"
#include "externs.h"
#include "window.h"
#include "webhost.h"

_Static_assert(NUM_CONTROL_NEEDS <= 32, "virtual needs are a 32-bit mask");

static uint32_t		gVirtualNeedsHeld = 0;
static uint32_t		gVirtualNeedsTapped = 0;			// latched until the next poll, so a quick tap is never lost
static uint8_t		gVirtualKeysHeld[SDL_SCANCODE_COUNT];
static uint8_t		gVirtualKeysTapped[SDL_SCANCODE_COUNT];
static char			gTextQueue[32];
static int			gTextQueueLen = 0;
static bool			gQuitRequested = false;
static uint32_t		gPresentCount = 0;

/************************ EXPORTS: INPUT ************************/

EMSCRIPTEN_KEEPALIVE void WebInput_SetNeed(int needID, int down)
{
	if (needID < 0 || needID >= NUM_CONTROL_NEEDS)
		return;
	uint32_t bit = 1u << needID;
	if (down)
	{
		gVirtualNeedsHeld |= bit;
		gVirtualNeedsTapped |= bit;
	}
	else
	{
		gVirtualNeedsHeld &= ~bit;
	}
}

EMSCRIPTEN_KEEPALIVE void WebInput_SetScancode(int scancode, int down)
{
	if (scancode <= 0 || scancode >= SDL_SCANCODE_COUNT)
		return;
	gVirtualKeysHeld[scancode] = down ? 1 : 0;
	if (down)
		gVirtualKeysTapped[scancode] = 1;
}

EMSCRIPTEN_KEEPALIVE void WebInput_ReleaseAll(void)
{
	gVirtualNeedsHeld = 0;
	SDL_memset(gVirtualKeysHeld, 0, sizeof(gVirtualKeysHeld));
}

EMSCRIPTEN_KEEPALIVE void WebInput_TypeChar(int c)
{
	if (c < ' ' || c > '~' || gTextQueueLen >= (int) sizeof(gTextQueue) - 1)
		return;
	gTextQueue[gTextQueueLen++] = (char) c;
}

/************************ EXPORTS: HOST ************************/

EMSCRIPTEN_KEEPALIVE void WebHost_RequestQuit(void)
{
	gQuitRequested = true;
}

// Called by the page when the host resumes after a pause: opens the game's own pause menu
// ("resume / quit") if a level is being played, so play never restarts by surprise.
EMSCRIPTEN_KEEPALIVE void WebHost_OnResume(void)
{
	WebInput_ReleaseAll();
	if (gIsInGame && !gIsGamePaused)
		gVirtualNeedsTapped |= 1u << kNeed_UIPause;
}

// Render cost knobs for slow machines (-1 leaves a setting unchanged):
//   hqStretch  draw at 2x before the GPU scales (sharper; ~4x the pixels to convert and upload)
//   dithering  the colour-filter pass over every pixel
//   uncapped   render in-between frames at display rate (smooth) instead of one frame per 32 Hz sim step
// Applied by the game loop at its next input poll (never from inside a host callback).
static int gPendingHQStretch = -1, gPendingDithering = -1, gPendingUncapped = -1;
static int gPendingDifficulty = -1;

// Difficulty for the next new game (0 easy, 1 normal, 2 hard), e.g. chosen by the host from the child's
// age band. The game's own Difficulty screen can still change it.
EMSCRIPTEN_KEEPALIVE void WebHost_SetDifficulty(int difficulty)
{
	if (difficulty >= DIFFICULTY_EASY && difficulty <= DIFFICULTY_HARD)
		gPendingDifficulty = difficulty;
}

EMSCRIPTEN_KEEPALIVE void WebHost_SetQuality(int hqStretch, int dithering, int uncapped)
{
	gPendingHQStretch = hqStretch;
	gPendingDithering = dithering;
	gPendingUncapped = uncapped;
}

void WebHost_ApplyPendingSettings(void)
{
	if (gPendingDifficulty >= 0)
	{
		gGamePrefs.difficulty = (Byte) gPendingDifficulty;
		gPendingDifficulty = -1;
	}

	if (gPendingHQStretch < 0 && gPendingDithering < 0 && gPendingUncapped < 0)
		return;
	if (gPendingHQStretch >= 0)
		gCanDoHQStretch = gPendingHQStretch != 0;
	if (gPendingDithering >= 0)
		gGamePrefs.filterDithering = gPendingDithering != 0;
	if (gPendingUncapped >= 0)
		gGamePrefs.uncappedFramerate = gPendingUncapped != 0;
	gPendingHQStretch = gPendingDithering = gPendingUncapped = -1;
	OnChangeIntegerScaling();
}

// bit 0: playing a level; bit 1: the game's pause menu is up
EMSCRIPTEN_KEEPALIVE int WebHost_GetState(void)
{
	return (gIsInGame ? 1 : 0) | (gIsGamePaused ? 2 : 0);
}

EMSCRIPTEN_KEEPALIVE uint32_t WebHost_GetPresentCount(void)
{
	return gPresentCount;
}

EMSCRIPTEN_KEEPALIVE uint32_t WebHost_GetSimFrameCount(void)
{
	return (uint32_t) gFrames;
}

/************************ CALLED BY THE GAME ************************/

bool WebHost_GetVirtualNeed(int needID)
{
	uint32_t bit = 1u << needID;
	return 0 != ((gVirtualNeedsHeld | gVirtualNeedsTapped) & bit);
}

bool WebHost_GetVirtualScancode(int scancode)
{
	return gVirtualKeysHeld[scancode] || gVirtualKeysTapped[scancode];
}

void WebHost_EndInputPoll(void)
{
	gVirtualNeedsTapped = 0;
	SDL_memset(gVirtualKeysTapped, 0, sizeof(gVirtualKeysTapped));
}

void WebHost_PopText(char* dst, int dstSize)
{
	if (gTextQueueLen <= 0 || dstSize < 2)
		return;
	dst[0] = gTextQueue[0];
	dst[1] = '\0';
	SDL_memmove(gTextQueue, gTextQueue + 1, gTextQueueLen - 1);
	gTextQueueLen--;
}

bool WebHost_QuitRequested(void)
{
	return gQuitRequested;
}

void WebHost_NotifyTextEntry(bool active)
{
	gTextQueueLen = 0;
	EM_ASM({ if (Module['onTextEntry']) Module['onTextEntry'](!!$0); }, active);
}

void WebHost_NotifyExit(int success)
{
	EM_ASM({ if (Module['onGameExit']) Module['onGameExit'](!!$0); }, success);
}

// Present pacing: one presented frame per display refresh (like vsync on the desktop), and the
// host's pause holds the game here until Module.otResume() is called.
EM_ASYNC_JS(void, WebHost_WaitForFrameJS, (void), {
	await new Promise((resolve) => {
		const next = () => requestAnimationFrame(() => resolve());
		if (Module['otPaused']) Module['otResumeHook'] = next;
		else next();
	});
});

void WebHost_WaitForFrame(void)
{
	gPresentCount++;
	WebHost_WaitForFrameJS();
}

#endif // __EMSCRIPTEN__
