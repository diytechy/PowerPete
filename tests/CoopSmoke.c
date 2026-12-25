// Real SDL virtual devices + real map, movement, weapons and animation.
// No mocks; enabled only with -DCOOP_SMOKE_TESTS=ON.
#include <stdio.h>
#include <stdlib.h>
#include "myglobals.h"
#include "objecttypes.h"
#include "font.h"
#include "externs.h"
#include "coop.h"
#include "coopcontrols.h"
#include "myguy2.h"
#include "triggers.h"
#include "cinema.h"
#include "infobar.h"
#include "input.h"
#include "main.h"
#include "myguy.h"
#include "playfield.h"
#include "object.h"
#include "weapon.h"
#include "enemy.h"
#include "misc.h"
#include "bonus.h"
#include "shape.h"
#include "objecttypes.h"
#include "window.h"
#include "io.h"

SDL_DisplayID GetPreferredSDLDisplayID(void);
bool gRunCoopSmokeTests;
bool gRunCoopSetupSmoke;
int gCoopSetupScript; // which start buttons are pressed on the setup screen, see CheckSetupScreen
static int scriptStep;
static SDL_JoystickID testIDs[2];
static SDL_Joystick* sticks[2];
static int failures;
static void PressInMenu(void);
static void Check(bool success, const char* label)
{
 if (!success)
 {
  fprintf(stderr, "FAIL: %s\n", label); fflush(stderr);
  failures++;
  if (!SDL_getenv("COOP_SMOKE_KEEP_GOING")) exit(1);
  return;
 }
 fprintf(stderr, "PASS: %s\n", label);
}
static void AttachTestController(int p)
{
 SDL_VirtualJoystickDesc desc;
 SDL_zero(desc);
 SDL_INIT_INTERFACE(&desc);
 desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
 desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
 desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
 desc.axis_mask = (1U << SDL_GAMEPAD_AXIS_COUNT) - 1;
 desc.button_mask = (1U << SDL_GAMEPAD_BUTTON_COUNT) - 1;
 desc.name = p == 0 ? "Coop smoke P1" : "Coop smoke P2";
 const char* pad = SDL_getenv("COOP_PAD"); // ps4: SDL takes it for a DualShock 4, else for an Xbox controller
 if (pad && SDL_strcmp(pad, "ps4") == 0) { desc.vendor_id = 0x054C; desc.product_id = 0x09CC; }
 testIDs[p] = SDL_AttachVirtualJoystick(&desc);
 Check(testIDs[p] != 0, "attach virtual SDL gamepad");
 sticks[p] = SDL_OpenJoystick(testIDs[p]);
 Check(sticks[p] != NULL, "open virtual joystick");
 SDL_SetJoystickVirtualAxis(sticks[p], SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
 SDL_SetJoystickVirtualAxis(sticks[p], SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
}
void CoopAttachTestControllers(void)
{
 SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
 int count = 0;
 SDL_JoystickID* existing = SDL_GetGamepads(&count);
 SDL_free(existing);
 Check(count == 0, "test isolation (disconnect physical controllers for smoke tests)");
 for (int p = 0; p < 2; p++) AttachTestController(p);
}
// Test-only bridge: keyboard F5/F6 operate the two virtual Start buttons;
// F7 presses virtual P1 shoot and F8 moves its raw X axis. UI capture still
// reads real SDL joystick state through the production path.
void CoopSetupSmokeInput(void)
{
 if (gCoopSetupScript)
 {
  scriptStep++;
  if (gCoopSetupScript==5) { PressInMenu(); SDL_UpdateJoysticks(); return; }
  bool first=scriptStep>=5 && scriptStep<8, later=scriptStep>=20 && scriptStep<23, last=scriptStep>=30 && scriptStep<33;
  SDL_SetJoystickVirtualButton(sticks[0],SDL_GAMEPAD_BUTTON_START,gCoopSetupScript==3 ? false : gCoopSetupScript==2 ? first || later : gCoopSetupScript==4 ? first || last : first);
  SDL_SetJoystickVirtualButton(sticks[1],SDL_GAMEPAD_BUTTON_START,gCoopSetupScript==3 ? first : gCoopSetupScript!=2 && later);
  if (gCoopSetupScript==4 && scriptStep==10) { gCoopProfiles[0].binding[COOP_RADAR][1]=(CoopBinding){COOP_RAW_BUTTON,SDL_GAMEPAD_BUTTON_NORTH,0,0}; CoopRequireReady(); }
  SDL_UpdateJoysticks();
  if (scriptStep>=60) gAbortGameFlag=true; // the screen did not go on by itself
  return;
 }
 const bool* keys=SDL_GetKeyboardState(NULL);
 for (int p=0;p<2;p++) SDL_SetJoystickVirtualButton(sticks[p],SDL_GAMEPAD_BUTTON_START,keys[p==0 ? SDL_SCANCODE_F5 : SDL_SCANCODE_F6]);
 SDL_SetJoystickVirtualButton(sticks[0],SDL_GAMEPAD_BUTTON_WEST,keys[SDL_SCANCODE_F7]);
 SDL_SetJoystickVirtualAxis(sticks[0],SDL_GAMEPAD_AXIS_LEFTX,keys[SDL_SCANCODE_F8] ? 32767 : 0);
 SDL_UpdateJoysticks();
}
static void Axis(int p, int axis, int value)
{
 Check(SDL_SetJoystickVirtualAxis(sticks[p], axis, value), "set virtual axis");
}
static void Tick(int count)
{
 for (int i = 0; i < count; i++)
 {
  SDL_UpdateJoysticks();
  UpdateInput();
  gFrames++;
  MoveObjects();
 }
}
static void ResetInput(void)
{
 for (int p = 0; p < 2; p++)
  for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; a++)
   SDL_SetJoystickVirtualAxis(sticks[p], a, a >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? -32768 : 0);
 Tick(1);
}
static void MoveToArena(void)
{
 // Choose a clear patch of the real first map, avoiding walls and hazards.
 int startX = gMyInitX, startY = gMyInitY;
 int foundX = 0, foundY = 0;
 for (int y = startY-96; y <= startY+192 && !foundX; y += 32)
  for (int x = startX-96; x <= startX+192; x += 32)
  {
   if (x < 128 || y < 128 || x > gPlayfieldWidth-128 || y > gPlayfieldHeight-128) continue;
   bool clear = true;
   for (int dy = -64; dy <= 64; dy += 16)
    for (int dx = -64; dx <= 64; dx += 16)
     if (GetMapTileAttribs(x+dx,y+dy) & (TILE_ATTRIB_ALLSOLID|TILE_ATTRIB_DEATH|TILE_ATTRIB_HURT|TILE_ATTRIB_WATER)) clear = false;
   if (clear) { foundX = x; foundY = y; break; }
  }
 Check(foundX != 0, "clear test patch in first level");
 for (int p = 0; p < 2; p++)
 {
  PlayerState* s = &gCoopPlayers[p];
  s->gMyX = s->gLastNonDeathX = foundX;
  s->gMyY = s->gLastNonDeathY = foundY;
  s->gMyNodePtr->X.Int = foundX;
  s->gMyNodePtr->Y.Int = foundY;
  s->gMyNodePtr->OldX = s->gMyNodePtr->X;
  s->gMyNodePtr->OldY = s->gMyNodePtr->Y;
  s->gMyBlinkieTimer = GAME_FPS*10;
  CalcObjectBox2(s->gMyNodePtr);
 }
 // Restore outer P1 globals without overwriting the newly arranged state.
 gMyX = foundX; gMyY = foundY;
 gLastNonDeathX = foundX; gLastNonDeathY = foundY;
 gMyBlinkieTimer = GAME_FPS*10;
 InitPlayfield();
 gEnemyFreezeTimer = 30000; // controlled movement tests exclude active enemy AI
}
// Keep the survivor inside the viewport, but place a dead partner beyond the
// old tether radius. Test both player orders without requiring a long map walk.
static void CheckDeadPartnerTether(int deadPlayer)
{
 int survivor = deadPlayer ^ 1;
 PlayerState saved = gCoopPlayers[deadPlayer];
 ObjNode* corpse = saved.gMyNodePtr;
 MikeFixed oldX = corpse->X, oldY = corpse->Y;
 long oldAnim = corpse->SubType;
 long scrollX = gScrollX, scrollY = gScrollY;
 ObjNode* live = gCoopPlayers[survivor].gMyNodePtr;
 CoopBeginObject(corpse);
 gMyHealth = -1;
 gCoopPlayers[deadPlayer].doneDead = true;
 corpse->SubType = MY_ANIMBASE_DIE;
 corpse->X.Int = gMyX = live->X.Int - PF_WINDOW_WIDTH;
 corpse->Y.Int = gMyY = live->Y.Int - PF_WINDOW_HEIGHT;
 CoopEndObject();
 gScrollX = live->X.Int - PF_WINDOW_WIDTH / 2;
 gScrollY = live->Y.Int - PF_WINDOW_HEIGHT / 2;
 gThisNodePtr = live;
 CoopBeginObject(live);
 GetObjectInfo();
 gX.L += 0x10000;
 gY.L += 0x10000;
 CoopLimitMove();
 Check(gX.Int == live->X.Int + 1 && gY.Int == live->Y.Int + 1,
  deadPlayer == 0 ? "P2 can move beyond dead P1's tether" : "P1 can move beyond dead P2's tether");
 CoopEndObject();
 long centerX, centerY;
 CoopCameraCenter(&centerX, &centerY);
 Check(centerX == live->X.Int && centerY == live->Y.Int, "camera follows the sole survivor");
 CoopBeginObject(corpse);
 corpse->X = oldX; corpse->Y = oldY; corpse->SubType = oldAnim;
 gMyHealth = saved.gMyHealth;
 gMyX = saved.gMyX; gMyY = saved.gMyY;
 gCoopPlayers[deadPlayer].doneDead = saved.doneDead;
 CoopEndObject();
 gScrollX = scrollX; gScrollY = scrollY;
}

// A shift of the camera can leave a player outside the visible margin: the way back in stays open, the way further out does not.
static void CheckWayBackIntoView(int p)
{
 ObjNode* node = gCoopPlayers[p].gMyNodePtr;
 CoopBeginObject(node);
 gThisNodePtr = node;
 long oldX = node->X.Int, oldY = node->Y.Int;
 const struct { int x, y, dx, dy; const char* where; } edge[4] = {
  {gScrollX+10, gScrollY+PF_WINDOW_HEIGHT/2, 1, 0, "left"}, {gScrollX+PF_WINDOW_WIDTH-10, gScrollY+PF_WINDOW_HEIGHT/2, -1, 0, "right"},
  {gScrollX+PF_WINDOW_WIDTH/2, gScrollY+20, 0, 1, "top"}, {gScrollX+PF_WINDOW_WIDTH/2, gScrollY+PF_WINDOW_HEIGHT-10, 0, -1, "bottom"} };
 for (int i = 0; i < 4; i++)
  for (int way = 1; way >= -1; way -= 2)
  {
   // The partner stands in the middle, so only the margin decides.
   gCoopPlayers[p^1].gMyX = gScrollX+PF_WINDOW_WIDTH/2; gCoopPlayers[p^1].gMyY = gScrollY+PF_WINDOW_HEIGHT/2;
   node->X.Int = edge[i].x; node->Y.Int = edge[i].y;
   gX = node->X; gY = node->Y; gX.Int += way*edge[i].dx*4; gY.Int += way*edge[i].dy*4;
   CoopLimitMove();
   bool moved = gX.Int != edge[i].x || gY.Int != edge[i].y;
   Check(moved == (way > 0), way > 0 ? "a player outside the view can walk back in" : "a player outside the view cannot walk further out");
  }
 node->X.Int = oldX; node->Y.Int = oldY; gX = node->X; gY = node->Y;
 CoopEndObject();
}
static void CheckPermanentDeath(int p)
{
 int oldLives=gNumLives;
 gNumLives=1; // display has zero shared spares
 CoopBeginObject(gCoopPlayers[p].gMyNodePtr);
 gMyHealth=0; gMyBlinkieTimer=gShieldTimer=0;
 IGotHurt(); CoopEndObject(); Tick(160);
 Check(gCoopPlayers[p].doneDead && !gGlobFlag_MeDoneDead,"permanent death leaves the partner playable with zero spares");
 CheckDeadPartnerTether(p);
 int survivor=p^1;
 long x=gCoopPlayers[survivor].gMyX;
 Axis(survivor,SDL_GAMEPAD_AXIS_LEFTX,32767); Tick(3); ResetInput();
 Check(gCoopPlayers[survivor].gMyX>x,"actual sole survivor moves after permanent death");
 int freeze=gEnemyFreezeTimer; Tick(2);
 Check(gEnemyFreezeTimer==freeze-2,"shared freeze timer advances with either sole survivor");
 gNumLives=2; Tick(1); gNumLives=oldLives;
 Check(!gCoopPlayers[p].doneDead && gCoopPlayers[p].revivedTicks>0,"later shared spare revives the fallen player");
}
static void CheckCoopBindings(void)
{
 CoopProfile old[2]; SDL_memcpy(old,gCoopProfiles,sizeof(old));
 KeyBinding legacy[NUM_CONTROL_NEEDS]; SDL_memcpy(legacy,gGamePrefs.keys,sizeof(legacy));
 Check(CoopControllersNeedSetup(),"startup requires readiness before the first enemy step");
 CoopTestReady(0); Check(CoopControllersNeedSetup(),"one ready player cannot start the team");
 CoopTestReady(1); Check(!CoopControllersNeedSetup(),"both players unlock the readiness gate");
 gCoopProfiles[1].binding[COOP_SHOOT][0]=(CoopBinding){COOP_RAW_BUTTON,SDL_GAMEPAD_BUTTON_SOUTH,0,0};
 gCoopProfiles[1].binding[COOP_SHOOT][1]=(CoopBinding){0};
 gCoopProfiles[1].binding[COOP_AIM_UP][0]=(CoopBinding){COOP_RAW_BUTTON,SDL_GAMEPAD_BUTTON_NORTH,0,0};
 gCoopProfiles[1].binding[COOP_AIM_RIGHT][0]=(CoopBinding){COOP_RAW_BUTTON,SDL_GAMEPAD_BUTTON_EAST,0,0};
 SDL_SetJoystickVirtualButton(sticks[1],SDL_GAMEPAD_BUTTON_SOUTH,true);
 SDL_SetJoystickVirtualButton(sticks[1],SDL_GAMEPAD_BUTTON_NORTH,true);
 SDL_SetJoystickVirtualButton(sticks[1],SDL_GAMEPAD_BUTTON_EAST,true);
 SDL_UpdateJoysticks(); UpdateInput();
 Check(gPlayerInputs[1].pressed[kNeed_Attack] && !gPlayerInputs[0].held[kNeed_Attack],"captured P2 shoot binding is independent of P1");
 Check(gPlayerInputs[1].aim==AIM_UP_RIGHT && gPlayerInputs[0].aim==AIM_NONE,"button aiming combines diagonals without a right stick");
 ClearInput(); UpdateInput();
 Check(!gPlayerInputs[1].held[kNeed_Attack] && gPlayerInputs[1].aim==AIM_NONE,"held buttons and aim are suppressed after pause");
 for (int b=0;b<SDL_GAMEPAD_BUTTON_COUNT;b++) SDL_SetJoystickVirtualButton(sticks[1],b,false);
 SDL_UpdateJoysticks(); UpdateInput();
 SDL_SetJoystickVirtualButton(sticks[1],SDL_GAMEPAD_BUTTON_SOUTH,true);
 SDL_UpdateJoysticks(); UpdateInput();
 Check(gPlayerInputs[1].pressed[kNeed_Attack],"release rearms captured inputs");
 Check(SDL_memcmp(legacy,gGamePrefs.keys,sizeof(legacy))==0,"co-op remapping leaves legacy single-player bindings unchanged");
 Check(CoopSaveBindings(),"co-op profiles save to isolated test preferences");
 Check(CoopSaveBindings(),"saving again replaces the file (every level saves once more)");
 CoopProfile persisted=gCoopProfiles[1]; CoopResetBindings(1); CoopTestReloadBindings();
 Check(SDL_memcmp(&persisted,&gCoopProfiles[1],sizeof(persisted))==0,"co-op binding file round trip preserves both profiles");
 SDL_memcpy(gCoopProfiles,old,sizeof(old));
 for (int b=0;b<SDL_GAMEPAD_BUTTON_COUNT;b++) SDL_SetJoystickVirtualButton(sticks[1],b,false);
 SDL_UpdateJoysticks(); UpdateInput();
}
static void CheckUnmappedDevice(void)
{
 SDL_JoystickID survivor=CoopControllerID(0);
 SDL_VirtualJoystickDesc desc; SDL_zero(desc); SDL_INIT_INTERFACE(&desc);
 desc.type=SDL_JOYSTICK_TYPE_UNKNOWN; desc.naxes=2; desc.nbuttons=9; desc.nhats=1; desc.name="Unmapped co-op calibration fixture";
 SDL_JoystickID rawID=SDL_AttachVirtualJoystick(&desc); SDL_Joystick* raw=SDL_OpenJoystick(rawID);
 Check(raw && !SDL_IsGamepad(rawID),"unmapped raw joystick is available without a database mapping");
 CoopAssignController(1,rawID); SDL_UpdateJoysticks(); UpdateInput();
 Check(!GetPlayerGamepad(1) && CoopControllerID(0)==survivor && CoopControllersNeedSetup(),"unmapped device assignment preserves survivor and requires calibration");
 CoopResetBindings(1);
 for (int a=0;a<4;a++) gCoopProfiles[1].binding[a][0]=(CoopBinding){COOP_RAW_AXIS,a<2 ? 1 : 0,a%2 ? 1 : -1,0};
 int directions[]={SDL_HAT_UP,SDL_HAT_DOWN,SDL_HAT_LEFT,SDL_HAT_RIGHT};
 for (int a=0;a<4;a++) gCoopProfiles[1].binding[a][1]=(CoopBinding){COOP_RAW_HAT,0,directions[a],0};
 for (int a=0;a<4;a++) gCoopProfiles[1].binding[COOP_AIM_UP+a][0]=(CoopBinding){COOP_RAW_BUTTON,5+a,0,0};
 for (int a=0;a<5;a++) gCoopProfiles[1].binding[COOP_SHOOT+a][0]=(CoopBinding){COOP_RAW_BUTTON,a,0,0};
 SDL_SetJoystickVirtualAxis(raw,0,0); SDL_UpdateJoysticks(); UpdateInput();
 SDL_SetJoystickVirtualAxis(raw,0,32767); SDL_SetJoystickVirtualButton(raw,5,true); SDL_SetJoystickVirtualButton(raw,8,true);
 SDL_SetJoystickVirtualButton(raw,0,true); SDL_SetJoystickVirtualButton(raw,3,true); SDL_SetJoystickVirtualButton(raw,4,true);
 SDL_UpdateJoysticks(); UpdateInput();
 Check(gPlayerInputs[1].held[kNeed_Right] && gPlayerInputs[1].aim==AIM_UP_RIGHT,"unmapped raw axis movement and N64-style button aiming");
 Check(gPlayerInputs[1].pressed[kNeed_Attack] && gPlayerInputs[1].pressed[kNeed_Radar] && gPlayerInputs[1].pressed[kNeed_UIPause],"unmapped shooting radar and pause use captured raw buttons");
 SDL_SetJoystickVirtualAxis(raw,0,0); SDL_SetJoystickVirtualHat(raw,0,SDL_HAT_DOWN); SDL_UpdateJoysticks(); UpdateInput();
 Check(gPlayerInputs[1].held[kNeed_Down] && !gPlayerInputs[1].held[kNeed_Right],"captured hat movement is independent of axis movement");
 CoopTestReady(0); CoopTestReady(1); Check(!CoopControllersNeedSetup(),"calibrated raw device passes the ready gate");
 SDL_CloseJoystick(raw); SDL_DetachVirtualJoystick(rawID); SDL_UpdateJoysticks(); UpdateInput();
 Check(CoopControllersNeedSetup() && CoopControllerID(0)==survivor && !gPlayerInputs[1].held[kNeed_Attack] && gPlayerInputs[1].aim==AIM_NONE,"raw disconnect clears stale input and pauses without moving the survivor");
 Check(CoopControllerID(1)==testIDs[1],"another connected device can fill the vacant co-op slot");
 CoopResetBindings(1); SDL_UpdateJoysticks(); UpdateInput();
}

static void SavePicture(const char* name)
{
 const char* folder=SDL_getenv("COOP_PICTURES");
 if (!folder) return;
 SDL_Surface* s=SDL_CreateSurface(VISIBLE_WIDTH,VISIBLE_HEIGHT,SDL_PIXELFORMAT_RGB24);
 for (int j=0;j<VISIBLE_HEIGHT;j++) for (int i=0;i<VISIBLE_WIDTH;i++)
 {
  RGBColor c=gGamePalette.baseColors[gScreenLookUpTable[j][i]];
  Byte* to=(Byte*)s->pixels+j*s->pitch+i*3; to[0]=c.red>>8; to[1]=c.green>>8; to[2]=c.blue>>8;
 }
 char path[512]; SDL_snprintf(path,sizeof(path),"%s/%s.bmp",folder,name); SDL_SaveBMP(s,path); SDL_DestroySurface(s);
}
// With COOP_PICTURES set to a folder, a picture of every area with both players side by side, to look at by eye.
static void TakePicture(int scene, int area, const char* what)
{
 if (!SDL_getenv("COOP_PICTURES")) return;
 ObjNode* a=gCoopPlayers[0].gMyNodePtr; ObjNode* b=gCoopPlayers[1].gMyNodePtr;
 long x=b->X.L, oldX=b->OldX.L; b->X.Int=a->X.Int+40; b->OldX=b->X;
 SortObjectsByY(); DrawObjects(); DisplayPlayfield(); CoopDrawOverlay();
 char name[64]; SDL_snprintf(name,sizeof(name),"%d-%d%s",scene,area,what); SavePicture(name);
 EraseObjects(); b->X.L=x; b->OldX.L=oldX;
}
// How the frame both players are drawn from comes out: the pixels that are more green, or more blue, than anything else.
static void CountShirt(const Byte* colors, int* green, int* blue, int* moved)
{
 const uint8_t* pixels; const uint8_t* mask; ObjNode* n=gCoopPlayers[0].gMyNodePtr;
 const FrameHeader* f=GetFrameHeader(n->SpriteGroupNum,n->Type,n->CurrentFrame,&pixels,&mask);
 *green=*blue=*moved=0;
 for (int i=0;i<f->width*f->height;i++)
 {
  if (mask[i]) { if (colors && colors[pixels[i]]!=pixels[i]) (*moved)++; continue; }
  RGBColor c=gGamePalette.baseColors[colors ? colors[pixels[i]] : pixels[i]];
  int r=c.red>>8, g=c.green>>8, b=c.blue>>8;
  if (g>=24 && g*4>=r*5 && g*4>=b*5) (*green)++;
  if (b>=24 && b*4>=r*5 && b*4>=g*5) (*blue)++;
 }
}
static void CheckShirt(void)
{
 int green1,blue1,green2,blue2,moved;
 const Byte* colors=CoopSpriteColors(gCoopPlayers[1].gMyNodePtr);
 Check(!CoopSpriteColors(gCoopPlayers[0].gMyNodePtr) && colors,"only the second player is drawn in other colors");
 CountShirt(NULL,&green1,&blue1,&moved); CountShirt(colors,&green2,&blue2,&moved);
 fprintf(stderr,"shirt: green %d -> %d, blue %d -> %d\n",green1,green2,blue1,blue2);
 Check(green1>50 && green2==0 && blue2-blue1>=green1*3/4 && moved==0,"the green shirt is blue on the second player, with nothing drawn beside the figure");
}
static void CheckCampaignMechanics(void)
{
 bool teleported=false, platformTested=false;
 for (int scene=0;scene<5;scene++) for (int area=0;area<3;area++)
 {
  gIsInGame=false; gSceneNum=scene; gAreaNum=area; InitArea(); gIsInGame=true;
  Check(gNumBunnies>0 && gCoopPlayers[0].gMyNodePtr->CoopOwner==1 && gCoopPlayers[1].gMyNodePtr->CoopOwner==2,"campaign area loads two owned avatars and shared objectives");
  CheckShirt();
  TakePicture(scene,area,"");
  gEnemyFreezeTimer=30000;
  if (scene==SCENE_FAIRY || scene==SCENE_BARGAIN)
  {
   ObjNode* real[2]={gCoopPlayers[0].gMyNodePtr,gCoopPlayers[1].gMyNodePtr};
   for (int p=0;p<2;p++)
   {
    CoopBeginObject(real[p]);
    if (scene==SCENE_FAIRY) TurnMeIntoFrog();
    else
    {
     ObjNode* ship=MakeNewShape(GroupNum_SpaceShip,ObjType_SpaceShip,0,gMyX,gMyY,100,NULL,PLAYFIELD_RELATIVE);
     Check(ship!=NULL,"ship fixture uses real campaign artwork"); TurnMeIntoShip(ship);
    }
    CoopEndObject();
    Check(gCoopPlayers[p].gMyNodePtr!=real[p] && gCoopPlayers[p].gMyNodePtr->CoopOwner==p+1,"transformed avatar retains its owner");
   }
   Tick(3);
   TakePicture(scene,area,"-changed");
   for (int p=0;p<2;p++)
    Check(gCoopPlayers[p].gRealMePtr==real[p] && !real[p]->MoveFlag,"simultaneous transformations retain independent hidden avatars");
  }
  if (!teleported)
  {
   ObjectEntryType* source=NULL;
   for (int i=0;i<gNumItems;i++)
    if ((gMasterItemList[i].type & ITEM_NUM)==PF_OBJ_NUM_TELEPORT && gMasterItemList[i].parm[0]==0) { source=&gMasterItemList[i]; break; }
   if (source)
   {
    Check(AddTeleport(source),"create real campaign teleporter trigger"); ObjNode* trigger=gMostRecentShape;
    // Teleporters are non-sprite nodes; find the item-backed trigger directly.
    for (ObjNode* n=FirstNodePtr;n;n=n->NextNode) if (n->ItemIndex==source && (n->CType&CTYPE_TRIGGER)) { trigger=n; break; }
    ObjNode* frog=gCoopPlayers[1].gMyNodePtr;
    gThisNodePtr=frog; CoopBeginObject(frog); GetObjectInfo();
    HandleTrigger(trigger,SIDE_BITS_TOP); CalcObjectBox(); UpdateObject();
    long dx=gX.Int,dy=gY.Int; CoopEndObject(); CoopEndFrame();
    for (int p=0;p<2;p++)
    {
     PlayerState* state=&gCoopPlayers[p];
     Check(state->gMyNodePtr->X.Int==dx && state->gMyNodePtr->Y.Int==dy && state->gMyDX==0 && !state->gTeleportingFlag,"P2 teleporter moves team and clears momentum");
     if (state->gRealMePtr) Check(state->gRealMePtr->X.Int==dx && state->gRealMePtr->Y.Int==dy,"teleport synchronizes hidden transformed avatar");
     Check(state->gMyNodePtr->LeftSide==dx+state->gMyNodePtr->LeftOff,"teleported collision box is immediately current");
    }
    teleported=true;
   }
  }
  if (scene==SCENE_FAIRY || scene==SCENE_BARGAIN)
  {
   // Completion of a warp while transformed must update hidden Pete too.
   CoopBeginObject(gCoopPlayers[1].gMyNodePtr);
   gMyNodePtr->X.Int+=32; gMyNodePtr->Y.Int+=32; gTeleportingFlag=true;
   CoopEndObject(); CoopEndFrame();
   for (int p=0;p<2;p++)
    Check(gCoopPlayers[p].gRealMePtr->X.Int==gCoopPlayers[p].gMyNodePtr->X.Int && gCoopPlayers[p].gRealMePtr->Y.Int==gCoopPlayers[p].gMyNodePtr->Y.Int,"transformed warp completion synchronizes hidden avatars");
  }
  if (scene==SCENE_FAIRY || scene==SCENE_BARGAIN)
   for (int p=0;p<2;p++)
   {
    CoopBeginObject(gCoopPlayers[p].gMyNodePtr); DisposeFrog(); DisposeSpaceShip(); CoopEndObject();
    Check(!gCoopPlayers[p].gFrogFlag && !gCoopPlayers[p].gSpaceShipFlag && gCoopPlayers[p].gMyNodePtr->CoopOwner==p+1 && gCoopPlayers[p].gMyNodePtr->MoveFlag,"transformation disposal restores the correct Pete");
   }
  if (scene==SCENE_CANDY && !platformTested)
  {
   // Actual moving-platform collision/carry routine, controlled location/delta.
   ObjNode* platform=MakeNewShape(GroupNum_CandyMPlatform,ObjType_CandyMPlatform,0,gMyX,gMyY,1,NULL,PLAYFIELD_RELATIVE);
   Check(platform!=NULL,"real moving-platform sprite fixture");
   platform->CType=CTYPE_MPLATFORM; platform->TopOff=platform->LeftOff=-40; platform->BottomOff=platform->RightOff=40;
   platform->DX=0x10000; platform->DY=0x20000; CalcObjectBox2(platform);
   for (int p=0;p<2;p++)
   {
    gThisNodePtr=gCoopPlayers[p].gMyNodePtr; CoopBeginObject(gThisNodePtr); GetObjectInfo(); gSumDX=gSumDY=0;
    CheckIfMeOnMPlatform();
    Check(gMyNodePtr->MPlatform==platform && gSumDX==0x10000 && gSumDY==0x20000,"same moving platform carries either Pete independently");
    CoopEndObject();
   }
   DeleteObject(platform); platformTested=true;
  }
  Tick(2);
 }
 Check(teleported && platformTested,"campaign-specific teleport and platform checks executed");
 gIsInGame=false;
}

static bool SetupGoesOn(int script)
{
 long frames=gFrames; scriptStep=0; gCoopSetupScript=script;
 CoopSetupScreen(CoopControllersNeedSetup());
 gCoopSetupScript=0;
 bool goesOn=!gAbortGameFlag; gAbortGameFlag=false;
 for (int p=0;p<2;p++) SDL_SetJoystickVirtualButton(sticks[p],SDL_GAMEPAD_BUTTON_START,false);
 ResetInput(); gFrames=frames;
 return goesOn;
}
// The menu as somebody on the couch uses it: one button after the other on a controller, each held for a moment and let go.
// Player 2 here is a third controller, one SDL does not know; its stick stays pushed into the next step.
enum { NOTHING=-1, UNPLUG=-2, STICK_UP=100, STICK_DOWN, STICK_LEFT, STICK_RIGHT };
typedef struct Press { int player, button; const char* picture; } Press;
#define PRESS(p,b) {(p),(b),NULL}
#define THE_END {-1,0,NULL}
static const Press* presses; // to THE_END
static SDL_JoystickID thirdID;
static SDL_Joystick* third;
static void PlugThird(void)
{
 SDL_VirtualJoystickDesc desc; SDL_zero(desc); SDL_INIT_INTERFACE(&desc);
 desc.type=SDL_JOYSTICK_TYPE_UNKNOWN; desc.naxes=2; desc.nbuttons=12; desc.name="Unknown third pad";
 thirdID=SDL_AttachVirtualJoystick(&desc); third=SDL_OpenJoystick(thirdID); SDL_UpdateJoysticks();
}
static void Unplug(int player)
{
 SDL_CloseJoystick(player==2 ? third : sticks[player]); SDL_DetachVirtualJoystick(player==2 ? thirdID : testIDs[player]);
 if (player==2) third=NULL; else sticks[player]=NULL;
}
static void PressInMenu(void)
{
 enum { EVERY=30, FROM=12, TO=18, HOLD=24 }; // what is held as the menu opens does not count
 int at=(scriptStep-1)/EVERY, inside=(scriptStep-1)%EVERY;
 for (int i=0;i<at;i++) if (presses[i].player<0) { gAbortGameFlag=true; return; } // it did not close by itself
 if (presses[at].player<0) return;
 int player=presses[at].player, button=presses[at].button;
 if (inside==FROM-1 && presses[at].picture) SavePicture(presses[at].picture);
 if (third) for (int axis=0;axis<2;axis++) SDL_SetJoystickVirtualAxis(third,axis,0);
 if (at && presses[at-1].button>=STICK_UP && inside<HOLD) { button=presses[at-1].button; inside=FROM; }
 if (button==UNPLUG) { if (inside==FROM) Unplug(player); }
 else if (button>=STICK_UP) { if (inside>=FROM) SDL_SetJoystickVirtualAxis(third,button<STICK_LEFT ? 1 : 0,button==STICK_UP || button==STICK_LEFT ? -32768 : 32767); }
 else if (button>=0) SDL_SetJoystickVirtualButton(player==2 ? third : sticks[player],button,inside>=FROM && inside<TO);
}
static bool WalkMenu(const Press* list, bool required)
{
 presses=list; scriptStep=0; gCoopSetupScript=5; gAbortGameFlag=false;
 CoopSetupScreen(required);
 gCoopSetupScript=0;
 bool goesOn=!gAbortGameFlag; gAbortGameFlag=false;
 for (int p=0;p<2;p++) for (int b=0;b<SDL_GAMEPAD_BUTTON_COUNT;b++) if (sticks[p]) SDL_SetJoystickVirtualButton(sticks[p],b,false);
 if (sticks[1]) ResetInput();
 return goesOn;
}
static void CheckMenu(void)
{
 enum { UP=SDL_GAMEPAD_BUTTON_DPAD_UP, DOWN=SDL_GAMEPAD_BUTTON_DPAD_DOWN, LEFT=SDL_GAMEPAD_BUTTON_DPAD_LEFT, RIGHT=SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
  OK=SDL_GAMEPAD_BUTTON_SOUTH, BACK=SDL_GAMEPAD_BUTTON_EAST, TOP=SDL_GAMEPAD_BUTTON_NORTH, START=SDL_GAMEPAD_BUTTON_START };
 CoopProfile old[2]; SDL_memcpy(old,gCoopProfiles,sizeof(old));
 SDL_JoystickID one=CoopControllerID(0), two=CoopControllerID(1);
 CoopRequireReady();
 const Press start[]={{0,START,"menu-start"},{1,START,"menu-one-ready"},THE_END};
 Check(WalkMenu(start,true) && !CoopControllersNeedSetup(),"menu: both press start and the game goes on");
 const Press play[]={{1,OK,"menu-paused"},THE_END};
 Check(WalkMenu(play,false),"menu: opened during play, the bottom button on play goes on");
 const Press back[]={PRESS(0,DOWN),PRESS(0,BACK),THE_END};
 Check(WalkMenu(back,false),"menu: opened during play, the right button goes back to the game");
 const Press once[]={PRESS(0,UP),PRESS(0,OK),{1,DOWN,"menu-quit"},PRESS(1,OK),THE_END};
 Check(WalkMenu(once,false) && CoopControllerID(0)==one,"menu: quit asks first, and moving on forgets it");
 const Press quit[]={PRESS(0,UP),PRESS(0,OK),PRESS(0,OK),THE_END};
 Check(!WalkMenu(quit,false) && scriptStep<3*30,"menu: quit pressed twice ends the game");
 const Press swap[]={PRESS(0,DOWN),PRESS(0,OK),PRESS(0,START),PRESS(1,START),THE_END};
 Check(WalkMenu(swap,false) && CoopControllerID(0)==two && CoopControllerID(1)==one,"menu: swap controllers changes the players, and both press start again");
 Check(WalkMenu(swap,false) && CoopControllerID(0)==one && CoopControllerID(1)==two,"menu: and swaps them back");
 // Player 2's shooting goes to the top button: down to the row, right to the column, choose, then press the new one.
 const Press change[]={PRESS(0,DOWN),PRESS(0,DOWN),PRESS(0,OK),{0,DOWN,"menu-buttons"},PRESS(0,DOWN),PRESS(0,DOWN),PRESS(0,DOWN),PRESS(0,DOWN),PRESS(0,DOWN),PRESS(0,DOWN),PRESS(0,DOWN),PRESS(0,RIGHT),PRESS(0,OK),{1,TOP,"menu-press-it"},{0,BACK,"menu-changed"},PRESS(0,BACK),PRESS(0,START),PRESS(1,START),THE_END};
 Check(WalkMenu(change,false),"menu: a button is changed without a keyboard");
 CoopBinding shoot=gCoopProfiles[1].binding[COOP_SHOOT][0];
 Check(shoot.type==COOP_PAD_BUTTON && shoot.id==TOP && !gCoopProfiles[1].binding[COOP_SHOOT][1].type,"menu: player 2 shoots with the top button now");
 Check(SDL_memcmp(&old[0],&gCoopProfiles[0],sizeof(old[0]))==0,"menu: player 1's buttons are untouched");
 CoopProfile changed[2]; SDL_memcpy(changed,gCoopProfiles,sizeof(changed)); CoopTestReloadBindings();
 Check(SDL_memcmp(&changed[1],&gCoopProfiles[1],sizeof(changed[1]))==0,"menu: and it is saved");
 const Press normal[]={PRESS(1,DOWN),PRESS(1,DOWN),PRESS(1,OK),PRESS(1,RIGHT),PRESS(1,UP),PRESS(1,LEFT),{1,OK,"menu-normal"},PRESS(1,RIGHT),PRESS(1,OK),PRESS(0,START),PRESS(1,START),THE_END};
 CoopTestReady(0); CoopTestReady(1);
 Check(WalkMenu(normal,false),"menu: and the game goes on");
 Check(gCoopProfiles[1].binding[COOP_SHOOT][0].type==old[1].binding[COOP_SHOOT][0].type && gCoopProfiles[1].binding[COOP_SHOOT][0].id==old[1].binding[COOP_SHOOT][0].id,"menu: normal buttons brings player 2's back");
 SDL_memcpy(gCoopProfiles,old,sizeof(old)); CoopSaveBindings(); CoopTestReady(0); CoopTestReady(1);

 // Three controllers, and the third is one SDL does not know: player 1 gives it to player 2 and all its buttons are set.
 PlugThird();
#define TO_SET_THEM_ALL PRESS(0,DOWN),PRESS(0,OK),PRESS(0,RIGHT),PRESS(0,UP),PRESS(0,LEFT),PRESS(0,LEFT),PRESS(0,OK),PRESS(0,NOTHING)
#define SET(b) PRESS(2,b),PRESS(0,NOTHING)
#define PUSH(b) SET(b),PRESS(0,NOTHING)
 const Press all[]={PRESS(0,DOWN),PRESS(0,OK),TO_SET_THEM_ALL,PUSH(STICK_UP),PUSH(STICK_DOWN),PUSH(STICK_LEFT),PUSH(STICK_RIGHT),SET(0),SET(1),SET(2),SET(3),SET(4),SET(5),SET(6),SET(7),SET(8),
  {0,RIGHT,"menu-all-set"},PRESS(0,RIGHT),PRESS(0,OK),PRESS(0,START),PRESS(2,8),THE_END};
 Check(WalkMenu(all,false) && CoopControllerID(0)==one && CoopControllerID(1)==thirdID,"menu: swap controllers also reaches a third one, and it can play once its buttons are set");
 bool right=true;
 for (int a=0;a<COOP_ACTIONS;a++)
 {
  CoopBinding b=gCoopProfiles[1].binding[a][0];
  right&=a<4 ? b.type==COOP_RAW_AXIS && b.id==(a<2) && b.direction==(a%2 ? 1 : -1) && b.rest==0 : b.type==COOP_RAW_BUTTON && b.id==a-4;
 }
 Check(right,"menu: a stick that stays pushed is one action, and letting it go is not the next one");
 // It is unplugged while its buttons are being set: the free controller takes its place, with its own layout.
 CoopTestReady(0); CoopTestReady(1);
 const Press gone[]={PRESS(0,DOWN),TO_SET_THEM_ALL,SET(9),SET(10),PRESS(2,UNPLUG),PRESS(0,NOTHING),PRESS(0,BACK),PRESS(0,START),PRESS(1,START),THE_END};
 Check(WalkMenu(gone,false),"menu: a controller that goes away while its buttons are set does not stop the game for good");
 Check(CoopControllerID(1)==two && SDL_memcmp(&gCoopProfiles[1],&old[1],sizeof(old[1]))==0,"menu: and the one that takes its place has its own buttons");
 // Only two, and player 2's goes away half way: the old buttons are whole when it comes back.
 CoopTestReady(0); CoopTestReady(1);
 { const Press half[]={PRESS(0,DOWN),TO_SET_THEM_ALL,PRESS(1,TOP),PRESS(0,NOTHING),PRESS(1,TOP),PRESS(0,NOTHING),PRESS(1,UNPLUG),{0,NOTHING,"menu-gone"},PRESS(0,NOTHING),THE_END};
  Check(!WalkMenu(half,false) && !CoopControllerID(1),"menu: with one controller the menu stays"); }
 Check(SDL_memcmp(&gCoopProfiles[1],&old[1],sizeof(old[1]))==0,"menu: buttons set only half way are forgotten");
 AttachTestController(1); SDL_UpdateJoysticks(); UpdateInput(); CoopTestReady(0); CoopTestReady(1);
 Check(CoopControllerID(0)==one && CoopControllerID(1)==testIDs[1] && !CoopControllersNeedSetup(),"menu: it comes back as player 2 and plays on");
 // The players' boxes: full, hurt, with another weapon, waiting for a spare life, out for good.
 PlayerState state[2]; SDL_memcpy(state,gCoopPlayers,sizeof(state)); int lives=gNumLives;
 DrawObjects(); DisplayPlayfield(); CoopDrawOverlay(); SavePicture("status-full");
 gCoopPlayers[1].gMyHealth=1; gCoopPlayers[0].weapons[gCoopPlayers[0].gCurrentWeaponIndex].life=7; CoopDrawOverlay(); SavePicture("status-hurt");
 gCoopPlayers[0].doneDead=true; gNumLives=2; CoopDrawOverlay(); SavePicture("status-wait");
 gCoopPlayers[1].doneDead=true; gNumLives=1; CoopDrawOverlay(); SavePicture("status-out");
 SDL_memcpy(gCoopPlayers,state,sizeof(state)); gNumLives=lives; EraseObjects();
}
static void CheckSetupScreen(void)
{
 CoopRequireReady();
 Check(!SetupGoesOn(2) && CoopControllersNeedSetup() && scriptStep==60,"the game waits while only one player has pressed start");
 CoopRequireReady();
 Check(SetupGoesOn(1) && !CoopControllersNeedSetup() && scriptStep==20,"the game goes on as soon as both have pressed start, with no menu row");
 Check(SetupGoesOn(3) && !CoopControllersNeedSetup() && scriptStep==5,"opened during play, one start goes back to the game");
 CoopProfile old[2]; SDL_memcpy(old,gCoopProfiles,sizeof(old));
 CoopRequireReady();
 Check(SetupGoesOn(4) && scriptStep==30,"after a change the player who was ready presses start again");
 CoopProfile changed[2]; SDL_memcpy(changed,gCoopProfiles,sizeof(changed)); CoopTestReloadBindings();
 Check(gCoopProfiles[0].binding[COOP_RADAR][1].type==COOP_RAW_BUTTON && SDL_memcmp(changed,gCoopProfiles,sizeof(changed))==0,"and the change is saved");
 SDL_memcpy(gCoopProfiles,old,sizeof(old)); CoopSaveBindings();
}
// The map and the picture before a scene wait for the player and say what to press. A clock on another thread looks at the
// bottom of the page while it waits, and then presses start.
enum { SIGN_W=300, SIGN_H=28 };
static Byte signs[12][SIGN_H][SIGN_W];
static char pageName[32];
static int goPlayer, goButton; // who goes on from the page, and with what
static SDL_AtomicInt looks;
static Byte walls[480][512]; // what stands beside the page on a wide screen, once it is there
static int wallsChanged, wallLines;
static int WallsDiffer(int w) // lines that are not as at the first look
{
 int differs=0;
 for (int j=0;j<480;j++) for (int side=0;side<2;side++) differs+=SDL_memcmp(walls[j]+side*256,gScreenLookUpTable[j]+(side ? VISIBLE_WIDTH-w : 0),w)!=0;
 return differs;
}
static void LookAtWalls(bool first)
{
 int w=(VISIBLE_WIDTH-640)/2; if (w<=0) return;
 // This is another thread, and the game copies a sign up to four pixels too far before it puts the wall over it: what is gone at the next look was never on the screen.
 for (int again=0;again<20;again++)
 {
  if (first) for (int j=0;j<480;j++) for (int side=0;side<2;side++) SDL_memcpy(walls[j]+side*256,gScreenLookUpTable[j]+(side ? VISIBLE_WIDTH-w : 0),w);
  SDL_Delay(1); if (!WallsDiffer(w)) break;
  if (again==19) { wallsChanged++; SavePicture("wall-differs"); }
 }
 if (first) for (int j=0;j<480;j++) for (int side=0;side<2;side++) { int n=0; for (int i=1;i<w;i++) n+=walls[j][side*256+i]!=walls[j][side*256+i-1]; wallLines+=n>w/4; }
}
static Uint32 SDLCALL WatchPage(void* unused, SDL_TimerID timer, Uint32 interval)
{
 if (gScreenBlankedFlag) return interval; // the page is not up yet
 int n=SDL_AddAtomicInt(&looks,1);
 if (n<12)
 {
  LookAtWalls(n==0);
  for (int j=0;j<SIGN_H;j++) SDL_memcpy(signs[n][j],gScreenLookUpTable[(VISIBLE_HEIGHT+480)/2-38+j]+(VISIBLE_WIDTH-SIGN_W)/2,SIGN_W);
  char name[48]; SDL_snprintf(name,sizeof(name),"%s-%02d",pageName,n); SavePicture(name);
 }
 SDL_SetJoystickVirtualButton(sticks[goPlayer],goButton,n>=12 && n%2==0);
 return interval;
}
static void CheckPage(int scene, bool map, int area)
{
 // The sign says "press start or cross": both, from either player.
 goPlayer=gCoopEnabled ? (scene+map)%2 : 0; goButton=(scene/2+map)%2 ? SDL_GAMEPAD_BUTTON_START : SDL_GAMEPAD_BUTTON_SOUTH;
 gSceneNum=scene; gAreaNum=area;
 SDL_snprintf(pageName,sizeof(pageName),"page-%d-%s%s",scene,map ? "map" : "scene",area>1 ? "-last" : "");
 SDL_SetAtomicInt(&looks,0); wallsChanged=wallLines=0;
 // The map lets Mike walk first: look only once he stands.
 FadeOutGameCLUT();
 Uint64 begin=SDL_GetTicks(); SDL_TimerID timer=SDL_AddTimer(map ? 400 : 150,WatchPage,NULL);
 if (map) DoOverheadMap(); else DoSceneScreen();
 SDL_RemoveTimer(timer); SDL_SetJoystickVirtualButton(sticks[goPlayer],goButton,false); SDL_UpdateJoysticks(); UpdateInput();
 int on=0, off=0; // the page's own sprites do not reach the sign: what changes there is the sign
 for (int n=1;n<12;n++) { int changed=0; for (int j=0;j<SIGN_H;j++) for (int i=0;i<SIGN_W;i++) changed+=signs[n][j][i]!=signs[n-1][j][i]; if (changed>1500) on++; else if (!changed) off++; }
 fprintf(stderr,"%s: %d changes, %d looks alike, %d ms; %d pixels wide, %d lines of wall, changed in %d looks\n",pageName,on,off,(int)(SDL_GetTicks()-begin),VISIBLE_WIDTH,wallLines,wallsChanged);
 Check(on>=1,"the page says what to press, and the sign blinks");
 Check(VISIBLE_WIDTH==640 ? wallLines==0 : wallLines>800 && wallsChanged==0,"the walls with the controls stand beside the page all the time");
 char goes[80]; SDL_snprintf(goes,sizeof(goes),"player %d goes on from the page with %s",goPlayer+1,goButton==SDL_GAMEPAD_BUTTON_START ? "start" : "the bottom button");
 Check(SDL_GetAtomicInt(&looks)>=13 && SDL_GetAtomicInt(&looks)<=15,goes); // at the first press, and not when the music ends
}
// After a page comes the loading picture, 640 wide, for whoever has it switched on: nothing of the page may be left beside it.
static void CheckLoadingPicture(void)
{
 bool old=gGamePrefs.thermometerScreen; gGamePrefs.thermometerScreen=true;
 SDL_memset(gIndexedFramebuffer,77,(size_t)VISIBLE_WIDTH*VISIBLE_HEIGHT); FadeOutGameCLUT(); InitThermometer();
 int left=0, w=(VISIBLE_WIDTH-640)/2; for (int j=0;j<VISIBLE_HEIGHT;j++) for (int i=0;i<w;i++) left+=(gScreenLookUpTable[j][i]!=0xFF)+(gScreenLookUpTable[j][VISIBLE_WIDTH-1-i]!=0xFF);
 Check(left==0,"nothing of the page stays beside the loading picture"); gGamePrefs.thermometerScreen=old;
}
void CoopTestCheck(bool success, const char* label) { Check(success,label); }
void CoopTestPicture(const char* name) { SavePicture(name); }
void CheckPageControls(void); // PageControlsTest.c
static void CheckPages(void)
{
 for (int scene=0;scene<5;scene++) { CheckPage(scene,false,0); CheckPage(scene,true,1); }
 CheckPage(4,true,2); // on the way there Mike's head comes nearest to the edge
 CheckLoadingPicture();
}
// The widescreen playfield has the display's shape. On four shapes, every area is scrolled from its top left corner to the bottom
// right one and back, a little at a time, as the game does it; each view must be the one a fresh drawing gives.
extern long gScrollRow, gScrollCol;
static void DrawAfresh(void)
{
 for (int y=0;y<PF_TILE_HEIGHT;y++) for (int x=0;x<PF_TILE_WIDTH;x++)
  DrawATile(gPlayfield[gScrollRow+y][gScrollCol+x],(gScrollRow+y)%PF_TILE_HEIGHT,(gScrollCol+x)%PF_TILE_WIDTH,true);
}
static bool SameAfresh(Byte* seen)
{
 int bytes=VISIBLE_WIDTH*(int)PF_WINDOW_HEIGHT;
 DisplayPlayfield(); SDL_memcpy(seen,gIndexedFramebuffer,bytes);
 // The buffer goes round at both ends: each pixel is looked up by itself, so a line or column taken from beyond the end shows.
 for (int j=0;j<PF_WINDOW_HEIGHT;j++) for (int i=0;i<VISIBLE_WIDTH;i++)
  if (seen[j*VISIBLE_WIDTH+i]!=gPFLookUpTable[(gScrollY+j)%PF_BUFFER_HEIGHT][(gScrollX+i)%PF_BUFFER_WIDTH])
  {
   static int told; if (told++<4) fprintf(stderr,"wrong pixel in %d-%d at %ld,%ld: %d,%d is not what the buffer holds\n",gSceneNum,gAreaNum,(long)gScrollX,(long)gScrollY,i,j);
   return false;
  }
 DrawAfresh(); DisplayPlayfield();
 if (SDL_memcmp(seen,gIndexedFramebuffer,bytes)==0) return true;
 int first=0, last=0, count=0; for (int i=0;i<bytes;i++) if (seen[i]!=gIndexedFramebuffer[i]) { if (!count++) first=i; last=i; }
 fprintf(stderr,"wrong view in %d-%d at %ld,%ld: %d pixels from %d,%d to %d,%d\n",gSceneNum,gAreaNum,(long)gScrollX,(long)gScrollY,count,first%VISIBLE_WIDTH,first/VISIBLE_WIDTH,last%VISIBLE_WIDTH,last/VISIBLE_WIDTH);
 return false;
}
static int MostItemsAwake(void) // the most items of an area that can be awake at the same time; the items are sorted by x
{
 int most=0, halfX=(int)(PF_TILE_WIDTH+24)*TILE_SIZE, halfY=(int)(PF_TILE_HEIGHT+24)*TILE_SIZE;
 for (int i=0;i<gNumItems;i++)
 {
  int end=i; while (end<gNumItems && gMasterItemList[end].x<gMasterItemList[i].x+halfX) end++;
  if (end-i<=most) continue;
  for (int k=i;k<end;k++)
  {
   long top=gMasterItemList[k].y; int n=0;
   for (int j=i;j<end;j++) n+=gMasterItemList[j].y>=top && gMasterItemList[j].y<top+halfY;
   most=SDL_max(most,n);
  }
 }
 return most;
}
static void CheckWideScreens(void)
{
 static const struct { const char* screen; int width; } shapes[]={{"1920x1200",832},{"1920x1080",856},{"3440x1440",1144},{"5120x1440",1152}};
 Check(WideWidthForDisplay(3840,2160)==856 && WideWidthForDisplay(1366,768)==856 && WideWidthForDisplay(2560,1080)==1136 && WideWidthForDisplay(1024,768)==832 && WideWidthForDisplay(0,0)==832,"the widescreen playfield takes the display's shape, from 832 pixels to 21:9");
 const char* only=SDL_getenv("COOP_WIDE_SHAPE"); // 0 to 3: one shape alone, so that the four can run side by side
 for (int s=0;s<4;s++)
 {
  if (only && *only && SDL_atoi(only)!=s) continue;
  SDL_setenv_unsafe("COOP_SCREEN",shapes[s].screen,1); gGamePrefs.pfSize=PFSIZE_WIDE; OnChangePlayfieldSize();
  Check(VISIBLE_WIDTH==shapes[s].width && PF_WINDOW_WIDTH==VISIBLE_WIDTH && PF_WINDOW_WIDTH+31<=PF_TILE_WIDTH*TILE_SIZE,shapes[s].screen);
  Byte* seen=malloc((size_t)VISIBLE_WIDTH*VISIBLE_HEIGHT); int views=0, wrong=0, most=0;
  for (int scene=0;scene<5;scene++) for (int area=0;area<3;area++)
  {
   gIsInGame=false; gSceneNum=scene; gAreaNum=area; InitArea(); gIsInGame=true; most=SDL_max(most,MostItemsAwake());
   if (scene==0 && area==0) { DrawObjects(); DisplayPlayfield(); if (gCoopEnabled) CoopDrawOverlay(); char name[64]; SDL_snprintf(name,sizeof(name),"wide-%s",shapes[s].screen); SavePicture(name); Check(CoopShownRight(),"the whole picture reaches the screen, however it is stretched"); EraseObjects(); }
   int items=gNumItems; gNumItems=0; gTweenFrameFactor.L=0x10000; gOneMinusTweenFrameFactor.L=0;
   long x0=2*TILE_SIZE, y0=2*TILE_SIZE, x1=gPlayfieldWidth-2*TILE_SIZE-PF_WINDOW_WIDTH, y1=gPlayfieldHeight-2*TILE_SIZE-PF_WINDOW_HEIGHT;
   for (int leg=0;leg<4;leg++) // to the start, right and down, right to the edge, back
   {
    long toX=leg==0 || leg==3 ? x0 : x1, toY=leg==0 || leg==3 ? y0 : leg==1 ? (y0+y1)/2 : y1;
    while (gScrollX!=toX || gScrollY!=toY)
    {
     gScrollX+=SDL_clamp(toX-gScrollX,-29,29); gScrollY+=SDL_clamp(toY-gScrollY,-23,23);
     ScrollPlayfield(); if (++views%7==0) wrong+=!SameAfresh(seen);
    }
    wrong+=!SameAfresh(seen);
   }
   gNumItems=items;
  }
  free(seen); fprintf(stderr,"%s: %d pixels wide, %d steps, %d wrong views, at most %d items awake\n",shapes[s].screen,VISIBLE_WIDTH,views,wrong,most);
  Check(wrong==0,"every area scrolls without a wrong tile"); Check(most<MAX_OBJECTS*2/3,"the wider view leaves room for shots and effects");
 }
 SDL_setenv_unsafe("COOP_SCREEN","",1);
}
void CoopRunSmokeTests(void)
{
 if (SDL_getenv("COOP_WIDE_ONLY")) { gPlayerMode=ONE_PLAYER; gLoadOldGameFlag=false; gDemoMode=DEMO_MODE_OFF; gSceneNum=gStartingScene=0; gAreaNum=0; InitGame(); CheckWideScreens(); return; }
 if (SDL_getenv("COOP_PAGES_ONLY")) { gPlayerMode=ONE_PLAYER; gDemoMode=DEMO_MODE_OFF; gIsInGame=false; const char* wide=SDL_getenv("COOP_SCREEN"); gGamePrefs.pfSize=wide && *wide ? PFSIZE_WIDE : PFSIZE_MEDIUM; OnChangePlayfieldSize(); if (SDL_getenv("COOP_ONE")) gCoopEnabled=false; CheckPages(); return; }
 if (SDL_getenv("COOP_CONTROLS_ONLY")) { gPlayerMode=ONE_PLAYER; gDemoMode=DEMO_MODE_OFF; gIsInGame=false; CheckPageControls(); return; }
 Check(GetPlayerGamepad(0) && GetPlayerGamepad(1), "two independently assigned gamepads");
 Check(SDL_GetGamepadID(GetPlayerGamepad(0)) == testIDs[0]
  && SDL_GetGamepadID(GetPlayerGamepad(1)) == testIDs[1], "stable controller slots");
 CoopResetBindings(0); CoopResetBindings(1);
 gSceneNum = gStartingScene = 0;
 gAreaNum = 0;
 gPlayerMode = ONE_PLAYER;
 gLoadOldGameFlag = false;
 gDemoMode = DEMO_MODE_OFF;
 const char* view=SDL_getenv("COOP_VIEW"); // 0 to 2: the three sizes of the playfield
 if (view && *view) { gGamePrefs.pfSize=(Byte)SDL_atoi(view); OnChangePlayfieldSize(); }
 InitGame();
 InitArea();
 gIsInGame = true;
 Check(gCoopReady && gCoopPlayers[0].gMyNodePtr != gCoopPlayers[1].gMyNodePtr, "two real Pete objects");
 MoveToArena();
 if (gRunCoopSetupSmoke)
 {
  long frames=gFrames; short health=gMyHealth;
  CoopSetupScreen(true);
  Check(gFrames==frames && gMyHealth==health,"setup modal freezes simulation and enemy damage");
  Check(!CoopControllersNeedSetup(),"setup modal resumes only after both virtual players are ready");
  fprintf(stderr,"COOP SETUP SMOKE PASSED\n"); gIsInGame=false; return;
 }
 CheckCoopBindings();
 CheckSetupScreen();
 CheckMenu(); if (SDL_getenv("COOP_MENU_ONLY")) return;
 CheckDeadPartnerTether(0);
 CheckDeadPartnerTether(1);
 ResetInput();
 long x0 = gCoopPlayers[0].gMyX, x1 = gCoopPlayers[1].gMyX;
 Axis(0, SDL_GAMEPAD_AXIS_LEFTX, 32767);
 Tick(3);
 Check(gCoopPlayers[0].gMyX > x0 && gCoopPlayers[1].gMyX == x1, "P1 moves while P2 remains still");
 ResetInput(); Tick(10);
 x0 = gCoopPlayers[0].gMyX; x1 = gCoopPlayers[1].gMyX;
 Axis(1, SDL_GAMEPAD_AXIS_LEFTX, -32767);
 Tick(3);
 Check(gCoopPlayers[1].gMyX < x1 && gCoopPlayers[0].gMyX == x0, "P2 moves while P1 remains still");
 ResetInput(); Tick(10);
 Axis(0, SDL_GAMEPAD_AXIS_RIGHTX, 32767);
 Axis(1, SDL_GAMEPAD_AXIS_RIGHTY, 32767);
 Axis(0, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
 Axis(1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
 int ammo[2] = {gCoopPlayers[0].weapons[0].life, gCoopPlayers[1].weapons[0].life};
 Tick(1);
 Check(gCoopPlayers[0].gMyDirection == AIM_RIGHT && gCoopPlayers[1].gMyDirection == AIM_DOWN, "independent simultaneous aiming");
 Check(gCoopPlayers[0].weapons[0].life == ammo[0]-1 && gCoopPlayers[1].weapons[0].life == ammo[1]-1, "both fire with separate ammo");
 bool rightBullet = false, downBullet = false;
 for (ObjNode* n = FirstNodePtr; n; n = n->NextNode)
  if (n->CType & CTYPE_MYBULLET)
  { rightBullet |= n->DX > 0 && n->DY == 0; downBullet |= n->DY > 0 && n->DX == 0; }
 Check(rightBullet && downBullet, "real projectiles retain each shooter's direction");
 // Hit the same real enemy with both players' projectiles through the normal
 // enemy collision path. Freeze movement only; collision logic is unchanged.
 ObjNode* target = NULL;
 for (ObjNode* n = FirstNodePtr; n; n = n->NextNode)
  if (n->CType & CTYPE_ENEMYA) { target = n; break; }
 Check(target != NULL, "real enemy available for combat check");
 target->Health = 10; target->InjuryThreshold = 0;
 long targetHealth = target->Health;
 int shotsTested = 0;
 for (ObjNode* shot = FirstNodePtr; shot && shotsTested < 2; )
 {
  ObjNode* next = shot->NextNode;
  if (shot->CType & CTYPE_MYBULLET)
  {
   CalcObjectBox2(shot);
   target->X = target->OldX = shot->X;
   target->Y = target->OldY = shot->Y;
   target->DX = target->DY = 0;
   CalcObjectBox2(target);
   gThisNodePtr = target;
   CoopBeginObject(target);
   GetObjectInfo();
   DoEnemyCollisionDetect(CTYPE_MYBULLET);
   CoopEndObject();
   shotsTested++;
  }
  shot = next;
 }
 Check(shotsTested == 2 && target->Health <= targetHealth-2, "both players' projectiles damage the shared enemy");
 // Leave the controlled arena unobstructed for the remaining player tests.
 DeleteObject(target);
 gTweenFrameFactor.L = 0x10000;
 gOneMinusTweenFrameFactor.L = 0;
 SortObjectsByY(); ScrollPlayfield(); DrawObjects(); DisplayPlayfield(); CoopDrawOverlay();
 char screenshotPath[512];
 CoopTestPath(screenshotPath, sizeof(screenshotPath), "mightymike-coop-smoke.ppm");
 FILE* screenshot = fopen(screenshotPath, "wb");
 Check(screenshot != NULL, "open smoke screenshot");
 fprintf(screenshot, "P6\n%d %d\n255\n", VISIBLE_WIDTH, VISIBLE_HEIGHT);
 for (int y = 0; y < VISIBLE_HEIGHT; y++)
  for (int x = 0; x < VISIBLE_WIDTH; x++)
  {
   uint32_t c = gGamePalette.finalColors32[gScreenLookUpTable[y][x]];
   Byte rgb[3] = {c >> 24, c >> 16, c >> 8};
   fwrite(rgb, 1, 3, screenshot);
  }
 fclose(screenshot);
 EraseObjects();
 Check(gMyNodePtr == gCoopPlayers[0].gMyNodePtr && gMyDirection == AIM_RIGHT && gCoopActivePlayer == -1, "player context restored after object updates");
 ResetInput(); Tick(12);
 // Damage P2 using the same routine as enemy contact, scoped by dispatcher.
 short health0 = gCoopPlayers[0].gMyHealth;
 CoopBeginObject(gCoopPlayers[1].gMyNodePtr);
 gMyBlinkieTimer = 0; gShieldTimer = 0;
 short before = gMyHealth;
 IGotHurt();
 CoopEndObject();
 Check(gCoopPlayers[1].gMyHealth == before-1 && gCoopPlayers[0].gMyHealth == health0, "damage leaves partner health intact");
 CoopBeginObject(gCoopPlayers[1].gMyNodePtr);
 gMyHealth = 0; gMyBlinkieTimer = 0;
 IGotHurt();
 CoopEndObject();
 int lives = gNumLives;
 Tick(160);
 Check(gNumLives == lives-1 && gCoopPlayers[1].gMyHealth == gMyMaxHealth && !gCoopPlayers[1].doneDead, "death animation and partner revival consume one team spare");
 Check(gCoopPlayers[0].gMyHealth == health0 && !gGlobFlag_MeDoneDead, "survivor remains playable");
 // Tether under sustained opposing movement in the shared camera.
 Axis(0, SDL_GAMEPAD_AXIS_LEFTX, 32767);
 Axis(1, SDL_GAMEPAD_AXIS_LEFTX, -32767);
 Tick(80);
 Check(labs(gCoopPlayers[0].gMyX-gCoopPlayers[1].gMyX) <= PF_WINDOW_WIDTH-128, "shared-camera tether bounds separation");
 ResetInput();
 for (int p = 0; p < 2; p++)
 {
  ObjNode* n = gCoopPlayers[p].gMyNodePtr;
  Check(n->X.Int >= gScrollX+14 && n->X.Int <= gScrollX+PF_WINDOW_WIDTH-14, "player visible in shared camera");
 }
 {
  long x[2] = {gCoopPlayers[0].gMyX, gCoopPlayers[1].gMyX}, y[2] = {gCoopPlayers[0].gMyY, gCoopPlayers[1].gMyY};
  CheckWayBackIntoView(1);
  for (int p = 0; p < 2; p++) { gCoopPlayers[p].gMyX = x[p]; gCoopPlayers[p].gMyY = y[p]; }
  gMyX = x[0]; gMyY = y[0];
 }
 CheckPermanentDeath(0); CheckPermanentDeath(1);
 // Exercise the last-bunny pickup through the real collision/bonus path.
 gNumBunnies = 1;
 CoopBeginObject(gCoopPlayers[1].gMyNodePtr);
 ObjNode* bunny = MakeNewShape(GroupNum_Bunny, ObjType_Bunny, 0, gMyX, gMyY, 50, NULL, PLAYFIELD_RELATIVE);
 Check(bunny != NULL, "spawn final test objective");
 for (int i = 0; i < gNumItems; i++)
  if ((gMasterItemList[i].type & (ITEM_MEMORY|ITEM_NUM)) == 3)
  { bunny->ItemIndex = &gMasterItemList[i]; break; }
 Check(bunny->ItemIndex != NULL, "objective references a real map item");
 MeHitBonusObject(bunny);
 CoopEndObject();
 Tick(1);
 Check(gNumBunnies == 0 && gCoopPlayers[0].gMyNodePtr->SubType == MY_ANIMBASE_LIFTOFF
  && gCoopPlayers[1].gMyNodePtr->SubType == MY_ANIMBASE_LIFTOFF, "either player completes shared bunny objective");
 Tick(300);
 Check(gFinishedArea && gCoopPlayers[0].gMyNodePtr->YOffset.Int < -340 && gCoopPlayers[1].gMyNodePtr->YOffset.Int < -340, "both real liftoff animations complete level");
 gIsInGame=false; SetScreenOffsetFor640x480();
 gNumCoins=201; gGamePrefs.music=false;
 short max0=gMyMaxHealth,max1=gCoopPlayers[1].gMyMaxHealth; long bonusScore=gScore;
 ShowBonusScreen();
 Check(gScore>bonusScore && gNumCoins==0 && gMyMaxHealth==max0+1 && gCoopPlayers[1].gMyMaxHealth==max1+1,"real bonus screen awards team points and both max-health upgrades without save prompt");
 gIsInGame = false;
 gMyHealth = gCoopPlayers[0].gMyHealth = -1;
 gCoopPlayers[1].gMyHealth = -1;
 gAreaNum = 1;
 InitArea();
 Check(gCoopPlayers[0].gMyNodePtr->CoopOwner == 1 && gCoopPlayers[1].gMyNodePtr->CoopOwner == 2
  && gCoopPlayers[0].gMyHealth > 0 && gCoopPlayers[1].gMyHealth > 0
  && gNumBunnies > 0 && !gFinishedArea, "next level creates healthy players and fresh objectives");
 Check(!CoopControllersNeedSetup(), "the next level starts without the setup screen while both controllers are there");
 // The last bunny with a partner who is out for the level: the survivor still finishes it.
 for (int out = 0; out < 2; out++)
 {
  gIsInGame = true; gNumLives = 1; gFinishedArea = false;
  CoopBeginObject(gCoopPlayers[out].gMyNodePtr);
  gMyHealth = 0; gMyBlinkieTimer = gShieldTimer = 0;
  IGotHurt();
  CoopEndObject();
  Tick(160);
  Check(gCoopPlayers[out].doneDead && !gGlobFlag_MeDoneDead, "one player is out for the level");
  gNumBunnies = 0;
  Tick(320);
  Check(gFinishedArea, "a level ends with one player out");
  gIsInGame = false; gMyHealth = gCoopPlayers[0].gMyHealth;
  InitArea();
 }
 {
  Byte display = gGamePrefs.displayNum;
  gGamePrefs.displayNum = 200;
  Check(GetPreferredSDLDisplayID() != 0 && gGamePrefs.displayNum == 0, "a monitor that is gone becomes the first one");
  gGamePrefs.displayNum = display;
 }
 // Test game-over with no team spares, without entering high-score UI.
 gIsInGame = true;
 gNumLives = 1;
 for (int p = 0; p < 2; p++)
 {
  CoopBeginObject(gCoopPlayers[p].gMyNodePtr);
  gMyHealth = 0; gMyBlinkieTimer = gShieldTimer = 0;
  IGotHurt();
  CoopEndObject();
 }
 Tick(160);
 Check(gGlobFlag_MeDoneDead, "game ends only when both die without a spare");
 gIsInGame = false;
 SDL_CloseJoystick(sticks[0]);
 SDL_DetachVirtualJoystick(testIDs[0]);
 SDL_UpdateJoysticks(); UpdateInput();
 Check(!GetPlayerGamepad(0) && SDL_GetGamepadID(GetPlayerGamepad(1)) == testIDs[1], "disconnect P1 keeps P2 assigned to P2");
 SDL_VirtualJoystickDesc reconnect;
 SDL_zero(reconnect); SDL_INIT_INTERFACE(&reconnect);
 reconnect.type = SDL_JOYSTICK_TYPE_GAMEPAD;
 reconnect.naxes = SDL_GAMEPAD_AXIS_COUNT;
 reconnect.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
 reconnect.axis_mask = (1U << SDL_GAMEPAD_AXIS_COUNT) - 1;
 reconnect.button_mask = (1U << SDL_GAMEPAD_BUTTON_COUNT) - 1;
 reconnect.name = "Coop smoke P1 reconnected";
 testIDs[0] = SDL_AttachVirtualJoystick(&reconnect);
 sticks[0] = SDL_OpenJoystick(testIDs[0]);
 SDL_SetJoystickVirtualAxis(sticks[0], SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
 SDL_SetJoystickVirtualAxis(sticks[0], SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
 SDL_UpdateJoysticks(); UpdateInput();
 Check(GetPlayerGamepad(0) && SDL_GetGamepadID(GetPlayerGamepad(0)) == testIDs[0]
  && SDL_GetGamepadID(GetPlayerGamepad(1)) == testIDs[1], "reconnect fills vacant slot without reassigning partner");
 CheckCampaignMechanics();
 CheckUnmappedDevice();
 // Original single-player startup and movement use the untouched legacy route.
 gCoopEnabled = false;
 gSceneNum = gAreaNum = 0;
 InitGame(); InitArea();
 gIsInGame = true;
 ResetInput();
 int peteCount = 0;
 for (ObjNode* n = FirstNodePtr; n; n = n->NextNode) if (n->CType == CTYPE_MYGUY) peteCount++;
 Check(peteCount == 1 && !gCoopReady, "original single-player starts with one Pete");
 long oldX = gMyX;
 gMyBlinkieTimer = GAME_FPS*10;
 Axis(0, SDL_GAMEPAD_AXIS_LEFTX, 32767);
 Tick(3);
 Check(gMyX > oldX, "original single-player movement");
 gIsInGame = false;
 gPlayerMode=TWO_PLAYER; InitGame(); InitArea();
 peteCount=0;
 for (ObjNode* n=FirstNodePtr;n;n=n->NextNode) if (n->CType==CTYPE_MYGUY) peteCount++;
 Check(peteCount==1 && !gCoopReady,"original alternating-player mode initializes one active Pete");
 for (int p = 0; p < 2; p++) { SDL_CloseJoystick(sticks[p]); SDL_DetachVirtualJoystick(testIDs[p]); }
 if (failures) { fprintf(stderr, "COOP SMOKE FAILED: %d\n", failures); exit(1); }
 fprintf(stderr, "COOP SMOKE PASSED (SDL virtual controllers; human play unverified)\n");
}
