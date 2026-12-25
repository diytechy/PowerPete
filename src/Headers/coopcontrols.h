#pragma once
#include "input.h"

enum { COOP_MOVE_UP, COOP_MOVE_DOWN, COOP_MOVE_LEFT, COOP_MOVE_RIGHT,
 COOP_AIM_UP, COOP_AIM_DOWN, COOP_AIM_LEFT, COOP_AIM_RIGHT,
 COOP_SHOOT, COOP_PREV, COOP_NEXT, COOP_RADAR, COOP_PAUSE, COOP_ACTIONS };
// Defaults use SDL's verified gamepad mapping. Captures use raw joystick inputs.
enum { COOP_UNBOUND, COOP_PAD_BUTTON, COOP_PAD_AXIS, COOP_RAW_BUTTON, COOP_RAW_AXIS, COOP_RAW_HAT };
typedef struct CoopBinding { int type, id, direction, rest; } CoopBinding;
typedef struct CoopProfile { char guid[33]; CoopBinding binding[COOP_ACTIONS][2]; } CoopProfile;
extern CoopProfile gCoopProfiles[2];
void CoopSyncControllers(void);
SDL_JoystickID CoopControllerID(int player);
void CoopAssignController(int player, SDL_JoystickID id);
bool CoopReadNeed(int player, int need);
short CoopReadAim(int player);
void CoopResetBindings(int player);
void CoopRequireReady(void);
bool CoopControllersNeedSetup(void);
bool CoopControllerGate(void);
void CoopSetupScreen(bool required);
bool CoopSaveBindings(void);
const char* CoopControllerName(int player); // NULL: none connected
bool CoopPlayerReady(int player);
bool CoopHasAllButtons(int player);
const char* CoopActionName(int action);
void CoopBindingName(int player, int action, char* text, size_t size); // the first one bound
void CoopButtonName(int player, CoopBinding binding, char* text, size_t size);
#ifdef COOP_SMOKE_TESTS
void CoopTestReady(int player);
void CoopTestPath(char* path, size_t size, const char* name);
void CoopTestReloadBindings(void);
#endif
