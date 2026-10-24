// WEB HOST BRIDGE (Emscripten builds only)
// Lets the embedding web page drive the game: virtual buttons, host pause/quit, on-screen text entry.
#pragma once

#ifdef __EMSCRIPTEN__

#include <stdbool.h>

bool WebHost_GetVirtualNeed(int needID);		// held or tapped since last poll
bool WebHost_GetVirtualScancode(int scancode);	// held or tapped since last poll
void WebHost_EndInputPoll(void);				// clears tap latches; call once per UpdateInput
void WebHost_PopText(char* dst, int dstSize);	// on-screen letters -> gTextInput
bool WebHost_QuitRequested(void);
void WebHost_ApplyPendingSettings(void);		// quality changes requested by the page
void WebHost_NotifyTextEntry(bool active);
void WebHost_WaitForFrame(void);				// yields to the browser until the next animation frame (or host resume)
void WebHost_NotifyExit(int success);

#endif
