// Co-op-only device assignment, captured bindings and frozen setup screen.
#include <stdio.h>
#include <stdlib.h>
#include "myglobals.h"
#include "externs.h"
#include "coop.h"
#include "coopcontrols.h"
#include "coopmenu.h"
#include "window.h"
#include "sound2.h"
#include "misc.h"
#include "main.h"

CoopProfile gCoopProfiles[2];
static SDL_Joystick* controllers[2];
static bool ready[2];
static bool loaded;
static CoopProfile savedProfiles[2];
static const char* captions[COOP_ACTIONS] = {
 "move up", "move down", "move left", "move right",
 "aim up", "aim down", "aim left", "aim right",
 "shoot", "last weapon", "next weapon", "bunny radar", "pause" };

#ifdef COOP_SMOKE_TESTS
void CoopTestPath(char* path, size_t size, const char* name)
{
 const char* folder = SDL_getenv("TEMP"); // Windows; the test's own folder elsewhere
 SDL_snprintf(path, size, "%s/%s", folder ? folder : "/private/tmp", name);
}
#endif
static bool BindingPath(char* path, size_t size)
{
#ifdef COOP_SMOKE_TESTS
 if (gRunCoopSmokeTests) { CoopTestPath(path, size, "mightymike-coop-test-bindings.txt"); return true; }
#endif
 char* folder = SDL_GetPrefPath("Pangea Software", "MightyMike");
 if (!folder) return false;
 SDL_snprintf(path, size, "%scoop-controls-v1.txt", folder);
 SDL_free(folder);
 return true;
}
static bool ValidBinding(CoopBinding b)
{
 if (b.type < COOP_UNBOUND || b.type > COOP_RAW_HAT || b.id < 0 || b.id > 255) return false;
 if (b.type == COOP_PAD_BUTTON) return b.id < SDL_GAMEPAD_BUTTON_COUNT;
 if (b.type == COOP_PAD_AXIS) return b.id < SDL_GAMEPAD_AXIS_COUNT && (b.direction == -1 || b.direction == 1);
 if (b.type == COOP_RAW_AXIS) return (b.direction == -1 || b.direction == 1) && b.rest >= -32768 && b.rest <= 32767;
 if (b.type == COOP_RAW_HAT) return b.direction == SDL_HAT_UP || b.direction == SDL_HAT_DOWN || b.direction == SDL_HAT_LEFT || b.direction == SDL_HAT_RIGHT;
 return true;
}
static void LoadBindings(void)
{
 if (loaded) return;
 loaded = true;
 char path[1024];
 if (!BindingPath(path, sizeof(path))) return;
 FILE* file = fopen(path, "r");
 if (!file) return;
 CoopProfile profiles[2] = {0};
 bool valid = true;
 for (int p = 0; p < 2 && valid; p++)
 {
  valid = fscanf(file, "%32s", profiles[p].guid) == 1 && SDL_strlen(profiles[p].guid) == 32;
  for (int a = 0; a < COOP_ACTIONS && valid; a++)
   for (int j = 0; j < 2 && valid; j++)
   {
    CoopBinding* b = &profiles[p].binding[a][j];
    valid = fscanf(file, "%d %d %d %d", &b->type, &b->id, &b->direction, &b->rest) == 4 && ValidBinding(*b);
   }
 }
 fclose(file);
 if (valid) SDL_memcpy(savedProfiles, profiles, sizeof(profiles));
}
bool CoopSaveBindings(void)
{
 char path[1024], temp[1040];
 if (!BindingPath(path, sizeof(path))) return false;
 SDL_snprintf(temp, sizeof(temp), "%s.tmp", path);
 FILE* file = fopen(temp, "w");
 if (!file) return false;
 bool ok = true;
 for (int p = 0; p < 2; p++)
 {
  const CoopProfile* profile = &gCoopProfiles[p];
  ok &= fprintf(file, "%s\n", profile->guid[0] ? profile->guid : "00000000000000000000000000000000") > 0;
  for (int a = 0; a < COOP_ACTIONS; a++)
   for (int j = 0; j < 2; j++)
   {
    CoopBinding b = profile->binding[a][j];
    ok &= fprintf(file, "%d %d %d %d\n", b.type, b.id, b.direction, b.rest) > 0;
   }
 }
 if (fclose(file) != 0) ok = false;
 if (ok) ok = SDL_RenamePath(temp, path); // C rename() does not replace a file on Windows
 if (ok) SDL_memcpy(savedProfiles, gCoopProfiles, sizeof(savedProfiles));
 return ok;
}
SDL_JoystickID CoopControllerID(int p) { return controllers[p] ? SDL_GetJoystickID(controllers[p]) : 0; }
void CoopRequireReady(void) { ready[0] = ready[1] = false; }
void CoopResetBindings(int p)
{
 SDL_memset(gCoopProfiles[p].binding, 0, sizeof(gCoopProfiles[p].binding));
 // An unmapped device has no inferred layout. The capture wizard is required.
 if (!controllers[p] || !SDL_IsGamepad(CoopControllerID(p))) { ready[p] = false; return; }
 const int needs[] = {kNeed_Up,kNeed_Down,kNeed_Left,kNeed_Right};
 for (int a = 0; a < 4; a++)
  for (int j = 0; j < 2; j++)
  {
   int type = kDefaultKeyBindings[needs[a]].gamepad[j].type;
   int id = kDefaultKeyBindings[needs[a]].gamepad[j].id;
   gCoopProfiles[p].binding[a][j] = (CoopBinding){type == kButton ? COOP_PAD_BUTTON : COOP_PAD_AXIS, id, type == kAxisMinus ? -1 : 1, 0};
  }
 const int aimAxes[] = {SDL_GAMEPAD_AXIS_RIGHTY,SDL_GAMEPAD_AXIS_RIGHTY,SDL_GAMEPAD_AXIS_RIGHTX,SDL_GAMEPAD_AXIS_RIGHTX};
 for (int a = 0; a < 4; a++)
  gCoopProfiles[p].binding[COOP_AIM_UP+a][0] = (CoopBinding){COOP_PAD_AXIS, aimAxes[a], a % 2 ? 1 : -1, 0};
 const int actionNeeds[] = {kNeed_Attack,kNeed_PrevWeapon,kNeed_NextWeapon,kNeed_Radar,kNeed_UIPause};
 for (int a = 0; a < 5; a++)
  for (int j = 0; j < 2; j++)
  {
   int type = kDefaultKeyBindings[actionNeeds[a]].gamepad[j].type;
   int id = kDefaultKeyBindings[actionNeeds[a]].gamepad[j].id;
   gCoopProfiles[p].binding[COOP_SHOOT+a][j] = (CoopBinding){type == kUnbound ? COOP_UNBOUND : type == kButton ? COOP_PAD_BUTTON : COOP_PAD_AXIS, id, type == kAxisMinus ? -1 : 1, 0};
  }
 ready[p] = false;
}
void CoopAssignController(int p, SDL_JoystickID id)
{
 if (id == CoopControllerID(p)) return;
 if (id && id == CoopControllerID(p ^ 1)) return; // no duplicate ownership
 if (controllers[p]) SDL_CloseJoystick(controllers[p]);
 controllers[p] = id ? SDL_OpenJoystick(id) : NULL;
 ready[p] = false;
 ClearInput();
 if (!controllers[p]) return;
 char guid[33];
 SDL_GUIDToString(SDL_GetJoystickGUID(controllers[p]), guid, sizeof(guid));
 if (SDL_strcmp(guid, gCoopProfiles[p].guid) == 0) return;
 SDL_strlcpy(gCoopProfiles[p].guid, guid, sizeof(gCoopProfiles[p].guid));
 CoopResetBindings(p);
 if (SDL_strcmp(guid, savedProfiles[p].guid) == 0) gCoopProfiles[p] = savedProfiles[p];
}
void CoopSyncControllers(void)
{
 LoadBindings();
 for (int p = 0; p < 2; p++)
  if (controllers[p] && !SDL_JoystickConnected(controllers[p])) CoopAssignController(p, 0);
 int count;
 SDL_JoystickID* ids = SDL_GetJoysticks(&count);
 for (int i = 0; i < count; i++)
 {
  if (ids[i] == CoopControllerID(0) || ids[i] == CoopControllerID(1)) continue;
  int p = !controllers[0] ? 0 : !controllers[1] ? 1 : -1;
  if (p < 0) break;
  CoopAssignController(p, ids[i]);
 }
 SDL_free(ids);
}
static bool BindingDown(int p, CoopBinding b)
{
 SDL_Joystick* joy = controllers[p];
 SDL_Gamepad* pad = GetPlayerGamepad(p);
 if (!joy) return false;
 switch (b.type)
 {
  case COOP_PAD_BUTTON: return pad && SDL_GetGamepadButton(pad, b.id);
  case COOP_PAD_AXIS: return pad && b.direction * (int)SDL_GetGamepadAxis(pad, b.id) > 10813;
  case COOP_RAW_BUTTON: return b.id < SDL_GetNumJoystickButtons(joy) && SDL_GetJoystickButton(joy, b.id);
  case COOP_RAW_AXIS: return b.id < SDL_GetNumJoystickAxes(joy) && b.direction * ((int)SDL_GetJoystickAxis(joy, b.id) - b.rest) > 10813;
  case COOP_RAW_HAT: return b.id < SDL_GetNumJoystickHats(joy) && (SDL_GetJoystickHat(joy, b.id) & b.direction);
  default: return false;
 }
}
static bool ActionDown(int p, int a)
{
 return BindingDown(p, gCoopProfiles[p].binding[a][0]) || BindingDown(p, gCoopProfiles[p].binding[a][1]);
}
bool CoopReadNeed(int p, int need)
{
 int a = -1;
 // In menus and on the pages the bottom button says yes too, as in the one-player game, whatever it does in play.
 SDL_Gamepad* pad = GetPlayerGamepad(p);
 if (need == kNeed_UIConfirm && pad && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH)) return true;
 switch (need)
 {
  case kNeed_Up: case kNeed_UIUp: a = COOP_MOVE_UP; break;
  case kNeed_Down: case kNeed_UIDown: a = COOP_MOVE_DOWN; break;
  case kNeed_Left: case kNeed_UILeft: a = COOP_MOVE_LEFT; break;
  case kNeed_Right: case kNeed_UIRight: a = COOP_MOVE_RIGHT; break;
  case kNeed_Attack: case kNeed_UIConfirm: a = COOP_SHOOT; break;
  case kNeed_PrevWeapon: case kNeed_UIPrev: a = COOP_PREV; break;
  case kNeed_NextWeapon: case kNeed_UINext: a = COOP_NEXT; break;
  case kNeed_Radar: a = COOP_RADAR; break;
  case kNeed_UIPause: case kNeed_UIBack: a = COOP_PAUSE; break;
 }
 return a >= 0 && ActionDown(p, a);
}
short CoopReadAim(int p)
{
 int x = ActionDown(p, COOP_AIM_RIGHT) - ActionDown(p, COOP_AIM_LEFT);
 int y = ActionDown(p, COOP_AIM_DOWN) - ActionDown(p, COOP_AIM_UP);
 if (y > 0) return x > 0 ? AIM_DOWN_RIGHT : x < 0 ? AIM_DOWN_LEFT : AIM_DOWN;
 if (y < 0) return x > 0 ? AIM_UP_RIGHT : x < 0 ? AIM_UP_LEFT : AIM_UP;
 return x > 0 ? AIM_RIGHT : x < 0 ? AIM_LEFT : AIM_NONE;
}
static bool ProfileUsable(int p)
{
 if (!controllers[p]) return false;
 for (int a = 0; a < COOP_ACTIONS; a++)
 {
  if (a >= COOP_AIM_UP && a <= COOP_AIM_RIGHT) continue; // movement direction aims if no separate aim
  if (!gCoopProfiles[p].binding[a][0].type && !gCoopProfiles[p].binding[a][1].type) return false;
 }
 return true;
}
bool CoopControllersNeedSetup(void) { return !ready[0] || !ready[1] || !ProfileUsable(0) || !ProfileUsable(1); }
#ifdef COOP_SMOKE_TESTS
void CoopTestReady(int p) { ready[p] = ProfileUsable(p); }
void CoopTestReloadBindings(void) { loaded=false; LoadBindings(); SDL_memcpy(gCoopProfiles,savedProfiles,sizeof(savedProfiles)); }
#endif

const char* CoopControllerName(int p)
{
 if (!controllers[p]) return NULL;
 const char* name=SDL_GetJoystickName(controllers[p]);
 return name ? name : "controller";
}
bool CoopPlayerReady(int p) { return ready[p]; }
bool CoopHasAllButtons(int p) { return ProfileUsable(p); }
const char* CoopActionName(int a) { return captions[a]; }
// As the controller has them printed on it, where SDL knows the controller.
void CoopButtonName(int p, CoopBinding b, char* text, size_t size)
{
 static const char* const sony[]={"cross","circle","square","triangle","share","ps","options","l3","r3","l1","r1","d-pad up","d-pad down","d-pad left","d-pad right"};
 static const char* const others[]={"a","b","x","y","back","guide","start","l3","r3","lb","rb","d-pad up","d-pad down","d-pad left","d-pad right"};
 static const char* const axes[][2]={{"stick left","stick right"},{"stick up","stick down"},{"r stick left","r stick right"},{"r stick up","r stick down"}};
 SDL_Gamepad* pad=GetPlayerGamepad(p);
 SDL_GamepadType type=pad ? SDL_GetGamepadType(pad) : SDL_GAMEPAD_TYPE_UNKNOWN;
 bool isSony=type==SDL_GAMEPAD_TYPE_PS3 || type==SDL_GAMEPAD_TYPE_PS4 || type==SDL_GAMEPAD_TYPE_PS5;
 switch (b.type)
 {
  case COOP_PAD_BUTTON:
   switch (pad ? SDL_GetGamepadButtonLabel(pad,b.id) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) // Nintendo has a and b, x and y the other way round
   {
    case SDL_GAMEPAD_BUTTON_LABEL_A: SDL_strlcpy(text,"a",size); return;
    case SDL_GAMEPAD_BUTTON_LABEL_B: SDL_strlcpy(text,"b",size); return;
    case SDL_GAMEPAD_BUTTON_LABEL_X: SDL_strlcpy(text,"x",size); return;
    case SDL_GAMEPAD_BUTTON_LABEL_Y: SDL_strlcpy(text,"y",size); return;
    default: break;
   }
   if (type==SDL_GAMEPAD_TYPE_PS3 && (b.id==SDL_GAMEPAD_BUTTON_BACK || b.id==SDL_GAMEPAD_BUTTON_START)) SDL_strlcpy(text,b.id==SDL_GAMEPAD_BUTTON_BACK ? "select" : "start",size);
   else if (type==SDL_GAMEPAD_TYPE_PS5 && b.id==SDL_GAMEPAD_BUTTON_BACK) SDL_strlcpy(text,"create",size);
   else if (b.id>=0 && b.id<(int)SDL_arraysize(sony)) SDL_strlcpy(text,(isSony ? sony : others)[b.id],size);
   else SDL_snprintf(text,size,"button %d",b.id);
   break;
  case COOP_PAD_AXIS:
   if (b.id==SDL_GAMEPAD_AXIS_LEFT_TRIGGER) SDL_strlcpy(text,isSony ? "l2" : "lt",size);
   else if (b.id==SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) SDL_strlcpy(text,isSony ? "r2" : "rt",size);
   else if (b.id>=0 && b.id<(int)SDL_arraysize(axes)) SDL_strlcpy(text,axes[b.id][b.direction>0],size);
   else SDL_snprintf(text,size,"axis %d",b.id);
   break;
  case COOP_RAW_BUTTON: SDL_snprintf(text,size,"button %d",b.id); break;
  case COOP_RAW_AXIS: SDL_snprintf(text,size,"axis %d %s",b.id,b.direction>0 ? "up" : "down"); break;
  case COOP_RAW_HAT: SDL_strlcpy(text,b.direction==SDL_HAT_UP ? "d-pad up" : b.direction==SDL_HAT_DOWN ? "d-pad down" : b.direction==SDL_HAT_LEFT ? "d-pad left" : "d-pad right",size); break;
  default: SDL_strlcpy(text,"none",size); break;
 }
}
void CoopBindingName(int p, int a, char* text, size_t size)
{
 CoopButtonName(p,gCoopProfiles[p].binding[a][0].type ? gCoopProfiles[p].binding[a][0] : gCoopProfiles[p].binding[a][1],text,size);
}

static void ShowFrame(void)
{
#ifdef COOP_SMOKE_TESTS
 if (gCoopSetupScript) return; // the scripts count frames, not time
#endif
 PresentIndexedFramebuffer(); SDL_Delay(16);
}
// What a controller does right now, as one binding. A known controller is read by SDL's names for its parts, any other one raw.
typedef struct Reading { int axes[64], numAxes; bool buttons[128]; int numButtons; int hats[8], numHats; bool raw; } Reading;
static void Read(int p, Reading* now)
{
 SDL_zerop(now);
 SDL_Joystick* joy=controllers[p]; SDL_Gamepad* pad=GetPlayerGamepad(p);
 now->raw=!pad;
 now->numAxes=pad ? SDL_GAMEPAD_AXIS_COUNT : SDL_min(SDL_GetNumJoystickAxes(joy),64);
 now->numButtons=pad ? SDL_GAMEPAD_BUTTON_COUNT : SDL_min(SDL_GetNumJoystickButtons(joy),128);
 now->numHats=pad ? 0 : SDL_min(SDL_GetNumJoystickHats(joy),8);
 for (int i=0;i<now->numAxes;i++) now->axes[i]=pad ? SDL_GetGamepadAxis(pad,i) : SDL_GetJoystickAxis(joy,i);
 for (int i=0;i<now->numButtons;i++) now->buttons[i]=pad ? SDL_GetGamepadButton(pad,i) : SDL_GetJoystickButton(joy,i);
 for (int i=0;i<now->numHats;i++) now->hats[i]=SDL_GetJoystickHat(joy,i);
}
static bool AtRest(const Reading* now, const Reading* before)
{
 for (int i=0;i<now->numButtons;i++) if (now->buttons[i]) return false;
 for (int i=0;i<now->numHats;i++) if (now->hats[i]) return false;
 for (int i=0;i<now->numAxes;i++) if (abs(now->axes[i]-before->axes[i])>1500 || (!now->raw && abs(now->axes[i])>10813)) return false;
 return true;
}
static bool FindNew(const Reading* now, const Reading* rest, CoopBinding* found)
{
 const int directions[]={SDL_HAT_UP,SDL_HAT_DOWN,SDL_HAT_LEFT,SDL_HAT_RIGHT};
 for (int i=0;i<now->numButtons;i++)
  if (now->buttons[i]) { *found=(CoopBinding){now->raw ? COOP_RAW_BUTTON : COOP_PAD_BUTTON,i,0,0}; return true; }
 for (int i=0;i<now->numHats;i++) for (int d=0;d<4;d++)
  if (now->hats[i]&directions[d]) { *found=(CoopBinding){COOP_RAW_HAT,i,directions[d],0}; return true; }
 for (int i=0;i<now->numAxes;i++)
 {
  int moved=now->axes[i]-rest->axes[i];
  if (abs(moved)>22000) { *found=(CoopBinding){now->raw ? COOP_RAW_AXIS : COOP_PAD_AXIS,i,moved>0 ? 1 : -1,now->raw ? rest->axes[i] : 0}; return true; }
 }
 return false;
}
// The next button, stick or trigger that is moved on this player's controller becomes the action's. First everything has to be
// let go, so that the press that chose the row does not count. Nothing pressed for eight seconds, Escape, or the controller gone: no change.
static bool Capture(int p, int a, int row)
{
 enum { SETTLE_FRAMES=15, GIVE_UP_FRAMES=500 };
 SDL_JoystickID id=CoopControllerID(p);
 Reading now, rest; CoopBinding found={0}; bool have=false;
 if (!id) return false;
 Read(p,&rest);
 for (int quiet=0,frames=0;frames<GIVE_UP_FRAMES;frames++)
 {
  UpdateInput();
  if (CoopControllerID(p)!=id || gAbortGameFlag || GetNewSDLKeyState(SDL_SCANCODE_ESCAPE)) break;
  Read(p,&now);
  if (quiet<SETTLE_FRAMES)
  {
   quiet=AtRest(&now,&rest) && !(have && BindingDown(p,found)) ? quiet+1 : 0; rest=now; // a stick held still is not let go
   if (have && quiet==SETTLE_FRAMES)
   {
    gCoopProfiles[p].binding[a][0]=found; gCoopProfiles[p].binding[a][1]=(CoopBinding){0};
    ClearInput(); return true;
   }
  }
  else if (FindNew(&now,&rest,&found)) { have=true; quiet=0; rest=now; frames=0; }
  CoopDrawButtons(row,p,a,have ? "let go" : quiet<SETTLE_FRAMES ? "let everything go" : "press a button or move a stick");
  ShowFrame();
 }
 ClearInput(); return false;
}
// With two controllers this swaps them. With more, each press gives the next pair, so every controller gets its turn.
static void NextPair(void)
{
 int count; SDL_JoystickID* ids=SDL_GetJoysticks(&count);
 int a=-1,b=-1;
 for (int i=0;i<count;i++) { if (ids[i]==CoopControllerID(0)) a=i; if (ids[i]==CoopControllerID(1)) b=i; }
 bool other=count>=2 && a>=0 && b>=0;
 if (other)
 {
  int pair=a*count+b;
  do pair=(pair+1)%(count*count); while (pair/count==pair%count);
  CoopAssignController(0,0); CoopAssignController(1,0);
  CoopAssignController(0,ids[pair/count]); CoopAssignController(1,ids[pair%count]);
 }
 SDL_free(ids);
 if (other) { TryOpenGamepad(false); CoopRequireReady(); ClearInput(); }
}
// The co-op shoots with X or the right trigger, but in a menu everybody presses the bottom button, and the right one to go back.
static bool MenuButton(SDL_GamepadButton button, bool held[2])
{
 bool pressed=false;
 for (int p=0;p<2;p++)
 {
  SDL_Gamepad* pad=GetPlayerGamepad(p); bool down=pad && SDL_GetGamepadButton(pad,button);
  pressed|=down && !held[p]; held[p]=down;
 }
 return pressed;
}
// Start is called options on a PS4 controller. Two different ones: just start.
static const char* Hint(bool goOn)
{
 static char text[80]; char names[2][48];
 for (int p=0;p<2;p++) CoopBindingName(p,COOP_PAUSE,names[p],sizeof(names[p]));
 const char* name=ProfileUsable(0) && ProfileUsable(1) && SDL_strcmp(names[0],names[1])==0 ? names[0] : "start";
 SDL_snprintf(text,sizeof(text),goOn ? "%s goes on with the game" : "both press %s to play",name);
 return text;
}
void CoopSetupScreen(bool required)
{
 CoopProfile previous[2]; SDL_memcpy(previous,gCoopProfiles,sizeof(previous));
 bool wasPaused=gIsGamePaused;
 CoopMenuOpen(); gIsGamePaused=true; PauseAllChannels(true); ClearInput();
 enum { DONE_ROW=COOP_ACTIONS+2 };
 int row=0, buttonRow=0, player=0;
 bool done=false, buttons=false, quitAsked=false, southHeld[2]={true,true}, eastHeld[2]={true,true};
 const char* message=NULL;
 while (!done && !gAbortGameFlag)
 {
  bool started=false;
  UpdateInput();
  bool up=GetNewNeedState(kNeed_UIUp), down=GetNewNeedState(kNeed_UIDown);
  bool left=GetNewNeedState(kNeed_UILeft), right=GetNewNeedState(kNeed_UIRight);
  bool escape=GetNewSDLKeyState(SDL_SCANCODE_ESCAPE); // it is also player 1's pause key, but here it goes back
  bool south=MenuButton(SDL_GAMEPAD_BUTTON_SOUTH,southHeld), back=MenuButton(SDL_GAMEPAD_BUTTON_EAST,eastHeld) || escape;
  bool confirm=GetNewNeedState(kNeed_UIConfirm) || south;
  if (up || down || left || right || back) { message=NULL; quitAsked=false; }
  if (!buttons)
  {
   if (up) row=(row+COOP_ROWS-1)%COOP_ROWS;
   if (down) row=(row+1)%COOP_ROWS;
   for (int p=0;p<2;p++)
    if (gPlayerInputs[p].pressed[kNeed_UIPause] && !(p==0 && escape) && ProfileUsable(p)) ready[p]=started=true;
   // Nobody on a couch looks for a menu row: the last player's start goes on with the game. Every change takes the readiness back first.
   if (started) confirm=false;
   if ((started || back || (confirm && row==COOP_ROW_PLAY)) && !CoopControllersNeedSetup())
   {
    if (SDL_memcmp(previous,gCoopProfiles,sizeof(previous))==0 || CoopSaveBindings()) done=true;
    else message="could not save the buttons";
   }
   else if (confirm && row==COOP_ROW_PLAY) message=NULL; // the hint says what is missing
   else if (confirm && row==COOP_ROW_SWAP) { NextPair(); message=NULL; for (int p=0;p<2;p++) southHeld[p]=eastHeld[p]=true; } // the held button changes hands too
   else if (confirm && row==COOP_ROW_BUTTONS) { buttons=true; message=NULL; }
   else if (confirm && row==COOP_ROW_QUIT) { if (quitAsked) gAbortGameFlag=done=true; quitAsked=true; } // a co-op game cannot be saved
  }
  else
  {
   if (up) buttonRow=buttonRow>=COOP_ACTIONS ? COOP_ACTIONS-1 : (buttonRow+DONE_ROW)%(DONE_ROW+1);
   if (down) buttonRow=buttonRow>=COOP_ACTIONS ? 0 : buttonRow+1==COOP_ACTIONS ? DONE_ROW : buttonRow+1;
   if ((left || right) && buttonRow<COOP_ACTIONS) player^=1;
   else if (left && buttonRow>COOP_ACTIONS) buttonRow--;
   else if (right && buttonRow>=COOP_ACTIONS && buttonRow<DONE_ROW) buttonRow++;
   if (back || GetNewNeedState(kNeed_UIPause) || (confirm && buttonRow==DONE_ROW)) { buttons=false; buttonRow=0; message=NULL; ClearInput(); }
   else if (confirm)
   {
    CoopProfile old=gCoopProfiles[player]; SDL_JoystickID id=CoopControllerID(player); bool changed=id!=0;
    if (id && buttonRow==COOP_ACTIONS+1) CoopResetBindings(player);
    else if (buttonRow<COOP_ACTIONS) changed=Capture(player,buttonRow,buttonRow);
    else for (int a=0;a<COOP_ACTIONS && changed;a++) changed=Capture(player,a,buttonRow);
    // Gone on the way: its layout stays whole for when it comes back. Another controller in its place has brought its own.
    if (!changed && (CoopControllerID(player)==id || !CoopControllerID(player))) gCoopProfiles[player]=old;
    message=!id ? "no controller" : changed ? "changed" : "not changed";
    if (changed) CoopRequireReady();
    for (int p=0;p<2;p++) southHeld[p]=eastHeld[p]=true;
   }
  }
  if (buttons) CoopDrawButtons(buttonRow,player,-1,message ? message : buttonRow<COOP_ACTIONS || buttonRow==DONE_ROW ? "left or right: the other player" : player ? "for player 2" : "for player 1");
  else CoopDrawMenu(!required && !CoopControllersNeedSetup(),row,quitAsked,message ? message : Hint(!CoopControllersNeedSetup()));
  ShowFrame();
 }
 CoopMenuClose(); gIsGamePaused=wasPaused; PauseAllChannels(wasPaused); ClearInput();
}
bool CoopControllerGate(void)
{
 if (!gCoopEnabled) return true;
 if (CoopControllersNeedSetup() || GetNewSDLKeyState(SDL_SCANCODE_F1)) CoopSetupScreen(CoopControllersNeedSetup());
 return !gAbortGameFlag;
}
