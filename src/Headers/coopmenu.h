#pragma once

// What the co-op draws by itself: its menu, which rises out of the status bar in the same stone, and each player's
// health, weapon and ammo, which sit in the bar's two ends.
void CoopKeepStone(void);          // after the border picture is loaded and before anything is drawn on it
void CoopMenuOpen(void);           // keeps the picture of the game and dims it
void CoopMenuClose(void);
enum { COOP_ROW_PLAY, COOP_ROW_SWAP, COOP_ROW_BUTTONS, COOP_ROW_QUIT, COOP_ROWS };
void CoopDrawMenu(bool paused, int row, bool quitAsked, const char* message);
void CoopDrawButtons(int row, int player, int capturing, const char* message);   // capturing: the action that waits for a button, or -1
void CoopDrawStatus(void);
Byte CoopNearestColor(int red, int green, int blue);
