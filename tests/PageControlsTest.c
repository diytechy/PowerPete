// The controls beside the painted pages (src/Heart/PageControls.c), page by page, with a controller, with the keyboard, for one
// player and for two, at four screen shapes and in the two sizes that are as wide as the page.
// This is a second copy of that file, so that the test can see its lists and its colors; the game's own runs in CheckPage.
#define MakePageControls TestMakePageControls
#define DrawPageControls TestDrawPageControls
#include "../src/Heart/PageControls.c"
#undef MakePageControls
#undef DrawPageControls
#include <stdio.h>
#include <stdlib.h>
#include "playfield.h"
#include "picture.h"
#include "main.h"

void CoopTestCheck(bool success, const char* label);
void CoopTestPicture(const char* name);

static int Brightness(Byte index)
{
 RGBColor c=gGamePalette.baseColors[index]; return ((c.red>>8)*3+(c.green>>8)*6+(c.blue>>8))/10;
}
static bool Has(const ControlRow* row, const char* name)
{
 for (int w=0;w<2;w++) for (int i=0;i<kMaxNames;i++) if (SDL_strcmp(row->names[w][i],name)==0) return true;
 return false;
}
static int Walls(void) // lines of the last page's walls that are black or white nearly all along
{
 int wrong=0; for (int side=0;side<2;side++) for (int y=3;y<kStripHeight-3;y++) { int sum=0; for (int x=3;x<8 && x<gStripWidth;x++) sum+=Brightness(gStrips[side][y][side ? gStripWidth-1-(x-3) : x-3]); wrong+=sum/5<8 || sum/5>235; }
 return wrong>kStripHeight/8;
}
static void CheckNames(void)
{
 ControlList l, r; char label[96];
 const bool sony=IsSony(SDL_GetGamepadType(gSDLGamepad)); const char* what=sony ? "playstation" : "xbox";
 gCoopEnabled=false; ListControls(0,&l); ListControls(1,&r);
 SDL_snprintf(label,sizeof(label),"%s: one player's buttons have the controller's own names",what);
 CoopTestCheck(l.numRows==3 && r.numRows==3 && Has(&l.rows[0],"l stick") && Has(&l.rows[0],"d-pad") && Has(&l.rows[1],"r stick") && Has(&l.rows[2],sony ? "share" : "back")
  && Has(&r.rows[0],sony ? "r2" : "rt") && Has(&r.rows[0],sony ? "\3" : "x") && Has(&r.rows[1],sony ? "l1" : "lb") && Has(&r.rows[1],sony ? "r1" : "rb") && Has(&r.rows[2],sony ? "options" : "start"),label);
 KeyBinding old=gGamePrefs.keys[kNeed_Attack]; gGamePrefs.keys[kNeed_Attack].gamepad[0].type=kButton; gGamePrefs.keys[kNeed_Attack].gamepad[0].id=SDL_GAMEPAD_BUTTON_SOUTH;
 ListControls(1,&r); CoopTestCheck(Has(&r.rows[0],sony ? "\1" : "a") && !Has(&r.rows[0],sony ? "r2" : "rt"),"a button changed in the settings shows as it is now");
 gGamePrefs.keys[kNeed_Attack]=old;
 SDL_Gamepad* pad=gSDLGamepad; gSDLGamepad=NULL; ListControls(0,&l); ListControls(1,&r); gSDLGamepad=pad;
 CoopTestCheck(l.numRows==2 && Has(&l.rows[0],"arrows") && Has(&l.rows[0],"w") && Has(&r.rows[0],"space") && Has(&r.rows[1],"l shift") && Has(&r.rows[2],"esc"),"without a controller the keys are shown");
 gCoopEnabled=true; char odd[32]; CoopButtonName(0,(CoopBinding){COOP_PAD_AXIS,-1,1,0},odd,sizeof(odd)); CoopButtonName(0,(CoopBinding){COOP_PAD_BUTTON,-1,0,0},odd,sizeof(odd));
 CoopTestCheck(SDL_strcmp(odd,"button -1")==0,"a binding nobody can have is named and harmless");
 CoopBinding shoot=gCoopProfiles[1].binding[COOP_SHOOT][0]; gCoopProfiles[1].binding[COOP_SHOOT][0]=(CoopBinding){COOP_RAW_BUTTON,11,0,0};
 ListControls(0,&l); ListControls(1,&r); gCoopProfiles[1].binding[COOP_SHOOT][0]=shoot;
 CoopTestCheck(l.numRows==6 && r.numRows==6 && SDL_strcmp(l.title,"player 1")==0 && SDL_strcmp(r.title,"player 2")==0 && Has(&l.rows[2],sony ? "r2" : "rt") && Has(&r.rows[2],"button 11") && !Has(&r.rows[2],sony ? "r2" : "rt"),"two players: each side has its own player's buttons");
}
void CheckPageControls(void)
{
 static const char* const pages[]={":Images:dinoscene.tga",":Images:candyscene.tga",":Images:fairyscene.tga",":Images:clownscene.tga",":Images:bargainscene.tga",":Images:overheadmap.tga",":Images:overheadmap2.tga"};
 static const struct { const char* screen; int size, strip; } shapes[]={{"1920x1080",PFSIZE_WIDE,108},{"1920x1200",PFSIZE_WIDE,96},{"3440x1440",PFSIZE_WIDE,252},{"5120x1440",PFSIZE_WIDE,256},{"1920x1080",PFSIZE_MEDIUM,0},{"1920x1080",PFSIZE_SMALL,0}};
 const bool coop=gCoopEnabled; SDL_Gamepad* pad=gSDLGamepad; const bool sony=IsSony(SDL_GetGamepadType(pad));
 CheckNames();
 for (size_t s=0;s<SDL_arraysize(shapes);s++)
 {
  SDL_setenv_unsafe("COOP_SCREEN",shapes[s].screen,1); gGamePrefs.pfSize=(Byte)shapes[s].size; OnChangePlayfieldSize();
  size_t bytes=(size_t)VISIBLE_WIDTH*VISIBLE_HEIGHT; Byte* plain=malloc(bytes); int moved=0, bare=0, dullest=100, narrowest=100; char label[128];
  for (int who=0;who<3;who++) for (size_t p=0;p<SDL_arraysize(pages);p++) // one player with a controller, one with the keyboard, two players
  {
   gCoopEnabled=who==2; gSDLGamepad=who==1 ? NULL : pad;
   FadeOutGameCLUT(); BlankEntireScreenArea(); LoadImage(pages[p],0); SDL_memcpy(plain,gIndexedFramebuffer,bytes);
   TestMakePageControls(); TestDrawPageControls();
   const int left=(VISIBLE_WIDTH-640)/2;
   for (int y=0;y<VISIBLE_HEIGHT;y++) moved+=SDL_memcmp(gScreenLookUpTable[y]+left,plain+(size_t)y*VISIBLE_WIDTH+left,640)!=0;
   if (gStripWidth!=shapes[s].strip) bare++;
   if (!gStripWidth) moved+=SDL_memcmp(gIndexedFramebuffer,plain,bytes)!=0;
   for (int side=0;side<2 && gStripWidth;side++)
   {
    // A well is black at both its ends, where no letter reaches, and holds a name in light letters.
    ControlList list; ListControls(side,&list); int wells=0, room=SDL_min(kMaxWell,gStripWidth-10)-4, first=(gStripWidth-room-4)/2, last=first+room+3, high=0, light=0, lit=0;
    for (int y=0;y<=kStripHeight;y++)
    {
     if (y<kStripHeight && gStrips[side][y][first]==gBlack && gStrips[side][y][last]==gBlack) { high++; for (int x=first;x<=last;x++) { lit+=gStrips[side][y][x]!=gBlack; light+=Brightness(gStrips[side][y][x])>=110; } continue; }
     if (high==kWellHeight) { wells++; dullest=SDL_min(dullest,100*light/SDL_max(1,lit)); }
     high=light=lit=0;
    }
    if (wells!=list.numRows) { fprintf(stderr,"%s page %d side %d: %d wells for %d rows\n",shapes[s].screen,(int)p,side,wells,list.numRows); bare++; }
    for (int i=0;i<list.numRows;i++) { char names[160]; ChooseNames(&list.rows[i],room,names,sizeof(names)); int w=TextWidth(names); if (w>room) narrowest=SDL_min(narrowest,100*room/w); }
   }
   char name[96]; SDL_snprintf(name,sizeof(name),"controls-%s-%s-%d-%s-%d",sony ? "ps" : "xbox",shapes[s].screen,shapes[s].size,who==0 ? "one" : who==1 ? "keys" : "two",(int)p); if (gStripWidth) CoopTestPicture(name);
  }
  free(plain); gCoopEnabled=coop; gSDLGamepad=pad;
  fprintf(stderr,"%s size %d: strips of %d, narrowest name %d %%, darkest %d %% light\n",shapes[s].screen,shapes[s].size,shapes[s].strip,narrowest,dullest);
  SDL_snprintf(label,sizeof(label),"%s, size %d: the page itself is untouched",shapes[s].screen,shapes[s].size); CoopTestCheck(moved==0,label);
  if (shapes[s].strip) { CoopTestCheck(bare==0,"both sides are there on every page, a well for every row"); CoopTestCheck(dullest>=28,"the names are light on dark in every page's colors"); CoopTestCheck(narrowest>=75,"no name is squeezed below three quarters"); CoopTestCheck(Walls()==0,"the stone has no dark or bright holes"); }
  else CoopTestCheck(bare==0,"nothing beside a page as wide as the screen");
 }
 SDL_setenv_unsafe("COOP_SCREEN","",1); gScreenBlankedFlag=false;
}
