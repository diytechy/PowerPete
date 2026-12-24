// The co-op's own drawing: its menu and the two players' places in the status bar. Everything is made from what the game
// has: the stone of the bar, the letters of its settings screen, the hearts and the weapon pictures. No new artwork.
#include <ctype.h>
#include <stdlib.h>
#include "myglobals.h"
#include "externs.h"
#include "coop.h"
#include "coopcontrols.h"
#include "coopmenu.h"
#include "objecttypes.h"
#include "font.h"
#include "infobar.h"
#include "main.h"
#include "misc.h"
#include "object.h"
#include "myguy.h"
#include "playfield.h"
#include "shape.h"
#include "weapon.h"
#include "window.h"

enum { BAR_HEIGHT=64, STONE_W=92, STONE_H=30, BOX_W=100 };
enum { INK_OWN, INK_WHITE, INK_GRAY, INK_YELLOW, INK_P1, INK_P2, INKS };
static const Byte tints[INKS][3]={{255,0,0},{255,255,255},{170,170,180},{255,220,40},{90,235,90},{110,170,255}};
static Byte stone[STONE_H][STONE_W], barEnds[2][BAR_HEIGHT][BOX_W];
static RGBColor seen[256];
static Byte inks[INKS][256], solid[INKS], dim[256], darker[256], brighter[256], black, rowBlue;
static Byte* backdrop;
static bool barShows; // the menu also opens over the radar and the bonus screen, which have no bar

Byte CoopNearestColor(int red, int green, int blue)
{
 long best=-1; Byte found=0;
 for (int i=0;i<255;i++)
 {
  RGBColor c=gGamePalette.baseColors[i];
  long r=(c.red>>8)-red, g=(c.green>>8)-green, b=(c.blue>>8)-blue, d=2*r*r+4*g*g+3*b*b;
  if (best<0 || d<best) { best=d; found=i; }
 }
 return found;
}
// Colors come from the level's palette, so they are looked up again when it changes.
static void MakeColors(void)
{
 static bool made;
 if (made && SDL_memcmp(seen,gGamePalette.baseColors,sizeof(seen))==0) return;
 SDL_memcpy(seen,gGamePalette.baseColors,sizeof(seen)); made=true;
 for (int i=0;i<256;i++)
 {
  int r=seen[i].red>>8, g=seen[i].green>>8, b=seen[i].blue>>8;
  int hi=SDL_max(r,SDL_max(g,b)), lo=SDL_min(r,SDL_min(g,b));
  dim[i]=CoopNearestColor(r*2/5,g*2/5,b*2/5);
  darker[i]=CoopNearestColor(r*2/5,g*2/5,b*2/5);
  brighter[i]=CoopNearestColor(SDL_min(255,r*3/2+50),SDL_min(255,g*3/2+50),SDL_min(255,b*3/2+50));
  inks[INK_OWN][i]=i;
  for (int k=INK_WHITE;k<INKS;k++) // the letters are red: their light and shade stay, the color changes
   inks[k][i]=CoopNearestColor(lo+(hi-lo)*tints[k][0]/255,lo+(hi-lo)*tints[k][1]/255,lo+(hi-lo)*tints[k][2]/255);
 }
 for (int k=0;k<INKS;k++) solid[k]=CoopNearestColor(tints[k][0],tints[k][1],tints[k][2]);
 black=CoopNearestColor(0,0,0); rowBlue=CoopNearestColor(0,0,170);
}
static bool OnScreen(int x, int y) { return x>=0 && x<VISIBLE_WIDTH && y>=0 && y<VISIBLE_HEIGHT; }
static void Fill(int x, int y, int w, int h, Byte color)
{
 for (int j=y;j<y+h;j++) for (int i=x;i<x+w;i++) if (OnScreen(i,j)) gScreenLookUpTable[j][i]=color;
}
static void Shade(int x, int y, int w, int h, const Byte* colors)
{
 for (int j=y;j<y+h;j++) for (int i=x;i<x+w;i++) if (OnScreen(i,j)) gScreenLookUpTable[j][i]=colors[gScreenLookUpTable[j][i]];
}
static void Stone(int x, int y, int w, int h)
{
 for (int j=0;j<h;j++) for (int i=0;i<w;i++) if (OnScreen(x+i,y+j))
 {
  int u=i%(2*STONE_W), v=j%(2*STONE_H); // every second piece is mirrored, so no seam shows
  gScreenLookUpTable[y+j][x+i]=stone[v<STONE_H ? v : 2*STONE_H-1-v][u<STONE_W ? u : 2*STONE_W-1-u];
 }
}
// A dark well in the stone, lit from the top left like the bar's own.
static void Well(int x, int y, int w, int h)
{
 Shade(x-3,y-3,w+3,h+3,darker);
 Shade(x+w,y+2,4,h+2,brighter); Shade(x+2,y+h,w-2,4,brighter);
 Fill(x,y,w,h,black);
}
static int Width(const char* text) { int w=0; for (;*text;text++) w+=BigFontWidth(*text); return w; }
static void Text(int x, int y, const char* text, int ink)
{
 for (;*text;x+=BigFontWidth(*text),text++)
 {
  if (*text=='-') { Fill(x+3,y+9,7,3,solid[ink]); continue; }
  int frame=ASCIIToBigFont(*text);
  if (!frame) continue; // the letters have no other signs
  const uint8_t *pixels,*mask;
  const FrameHeader* fh=GetFrameHeader(GroupNum_BigFont,ObjType_BigFont,frame-1,&pixels,&mask);
  int left=x+(*text>='A' && *text<='Z' ? BigFontWidth(*text)/2+fh->x : 0), top=y+9+fh->y;
  for (int j=0;j<fh->height;j++) for (int i=0;i<fh->width;i++)
   if (!mask[j*fh->width+i] && OnScreen(left+i,top+j)) gScreenLookUpTable[top+j][left+i]=inks[ink][pixels[j*fh->width+i]];
 }
}
static void Centered(int middle, int y, const char* text, int ink) { Text(middle-Width(text)/2,y,text,ink); }
static void Heading(int middle, int y, const char* text)
{
 int w=Width(text); Shade(middle-w/2-8,y-3,w+16,26,darker);
 Centered(middle,y,text,INK_OWN);
}
static void Fit(char* text, int width)
{
 for (char* c=text;*c;c++) *c=(char)tolower((unsigned char)*c); // the capitals are for headings
 size_t n=SDL_strlen(text);
 while (n && Width(text)>width) text[--n]=0;
 while (n && text[n-1]==' ') text[--n]=0;
}

void CoopKeepStone(void)
{
 int left=(VISIBLE_WIDTH-640)/2, x=gGamePrefs.pfSize==PFSIZE_SMALL ? left+100 : left+155;
 int y=VISIBLE_HEIGHT-(gGamePrefs.pfSize==PFSIZE_SMALL ? STONE_H+8 : BAR_HEIGHT-12); // the part of even brightness
 for (int j=0;j<STONE_H;j++) for (int i=0;i<STONE_W;i++) stone[j][i]=gScreenLookUpTable[y+j][x+i];
 if (gGamePrefs.pfSize!=PFSIZE_WIDE) return;
 for (int j=0;j<BAR_HEIGHT;j++) for (int p=0;p<2;p++)
  SDL_memcpy(barEnds[p][j],gScreenLookUpTable[VISIBLE_HEIGHT-BAR_HEIGHT+j]+(p ? VISIBLE_WIDTH-BOX_W : 0),BOX_W);
 // The weapon in the middle was the only player's. Now each has one, at the bar's ends.
 for (int j=0;j<BAR_HEIGHT;j++) for (int i=0;i<118;i++)
 {
  Byte* row=gScreenLookUpTable[VISIBLE_HEIGHT-BAR_HEIGHT+j]; int u=i%180;
  row[left+248+i]=row[left+155+(u<90 ? 89-u : u-90)];
 }
}
void CoopMenuOpen(void)
{
 MakeColors();
 barShows=gCoopReady && gIsInGame && !gIsGamePaused;
 if (barShows) CoopDrawStatus(); // a level that has just begun has not shown it yet
 barShows&=gGamePrefs.pfSize!=PFSIZE_SMALL;
 if (!backdrop) backdrop=malloc((size_t)VISIBLE_WIDTH*VISIBLE_HEIGHT);
 GAME_ASSERT(backdrop);
 for (int y=0;y<VISIBLE_HEIGHT;y++) SDL_memcpy(backdrop+y*VISIBLE_WIDTH,gScreenLookUpTable[y],VISIBLE_WIDTH);
}
static void Backdrop(void)
{
 for (int y=0;y<VISIBLE_HEIGHT;y++) SDL_memcpy(gScreenLookUpTable[y],backdrop+y*VISIBLE_WIDTH,VISIBLE_WIDTH);
}
void CoopMenuClose(void)
{
 Backdrop(); free(backdrop); backdrop=NULL;
}
// The stone the menu is made of. With the bar at the bottom it stands on the bar as one piece.
static void Slab(int x, int y, int w, int h)
{
 bool onBar=barShows && y+h==VISIBLE_HEIGHT-BAR_HEIGHT;
 Backdrop();
 Shade(0,0,VISIBLE_WIDTH,onBar ? VISIBLE_HEIGHT-BAR_HEIGHT : VISIBLE_HEIGHT,dim);
 Stone(x,y,w,h+(onBar ? 3 : 0)); // over the bar's bright upper edge
 Shade(x,y,w,3,brighter); Shade(x,y+3,3,h-3,brighter);
 Shade(x+w-3,y+3,3,h-3,darker); if (!onBar) Shade(x,y+h-3,w,3,darker);
}
void CoopDrawMenu(bool paused, int row, bool quitAsked, const char* message)
{
 int bottom=VISIBLE_HEIGHT-(barShows ? BAR_HEIGHT : 40);
 const int w=560, h=324; int x=(VISIBLE_WIDTH-w)/2, y=bottom-h, middle=VISIBLE_WIDTH/2;
 Slab(x,y,w,h);
 Heading(middle,y+14,paused ? "PAUSED" : "TWO   PLAYERS");
 for (int p=0;p<2;p++)
 {
  int left=x+18+p*266, wide=258, ink=p ? INK_P2 : INK_P1;
  Well(left,y+48,wide,84);
  Centered(left+wide/2,y+54,p ? "player 2" : "player 1",ink);
  char name[64]; const char* device=CoopControllerName(p);
  SDL_strlcpy(name,device ? device : "no controller",sizeof(name)); Fit(name,wide-12);
  Centered(left+wide/2,y+79,name,INK_GRAY);
  if (CoopPlayerReady(p)) Centered(left+wide/2,y+106,"ready!",ink);
  else if (device)
  {
   char button[48], press[64]; CoopBindingName(p,COOP_PAUSE,button,sizeof(button));
   SDL_snprintf(press,sizeof(press),"press %s",button); Fit(press,wide-12);
   Centered(left+wide/2,y+106,CoopHasAllButtons(p) ? press : "buttons missing",(SDL_GetTicks()/400)%2 ? INK_YELLOW : INK_WHITE);
  }
 }
 const char* rows[COOP_ROWS]={"play","swap controllers","change buttons",quitAsked ? "quit? once more!" : "quit game"};
 Well(middle-160,y+148,320,124);
 for (int i=0;i<COOP_ROWS;i++)
 {
  if (i==row) Fill(middle-158,y+150+i*30,316,30,rowBlue);
  Centered(middle,y+155+i*30,rows[i],i==row ? INK_YELLOW : INK_WHITE);
 }
 char line[96]; SDL_strlcpy(line,message,sizeof(line)); Fit(line,w-30);
 int wide=Width(line); Shade(middle-wide/2-8,y+287,wide+16,25,darker);
 Centered(middle,y+290,line,INK_WHITE);
}
void CoopDrawButtons(int row, int player, int capturing, const char* message)
{
 const int w=600, h=476, pitch=24; int x=(VISIBLE_WIDTH-w)/2, y=(VISIBLE_HEIGHT-h)/2;
 const int columns[2]={x+212,x+400};
 Slab(x,y,w,h);
 Well(x+12,y+38,w-24,COOP_ACTIONS*pitch+6);
 Shade(x+12,y+8,w-24,26,darker);
 Text(x+20,y+10,"BUTTONS",INK_OWN); Text(columns[0],y+10,"player 1",INK_P1); Text(columns[1],y+10,"player 2",INK_P2);
 for (int a=0;a<COOP_ACTIONS;a++)
 {
  int top=y+41+a*pitch;
  if (a==row) Fill(x+14,top,w-28,pitch,rowBlue);
  Text(x+20,top+3,CoopActionName(a),a==row ? INK_YELLOW : INK_WHITE);
  for (int p=0;p<2;p++)
  {
   char name[48]; bool here=p==player && (a==row || a==capturing);
   if (here && a==capturing) SDL_strlcpy(name,(SDL_GetTicks()/300)%2 ? "press it!" : "",sizeof(name));
   else CoopBindingName(p,a,name,sizeof(name));
   Fit(name,columns[1]-columns[0]-6);
   Text(columns[p],top+3,name,here ? INK_YELLOW : INK_GRAY);
  }
 }
 const char* rows[3]={"set them all","normal buttons","done"};
 int top=y+38+COOP_ACTIONS*pitch+18;
 Well(x+12,top,w-24,30);
 for (int i=0;i<3;i++)
 {
  const int lefts[4]={x+14,x+188,x+398,x+w-14};
  bool here=row==COOP_ACTIONS+i;
  if (here) Fill(lefts[i],top+2,lefts[i+1]-lefts[i],26,rowBlue);
  Centered((lefts[i]+lefts[i+1])/2,top+6,rows[i],here ? (i<2 ? (player ? INK_P2 : INK_P1) : INK_YELLOW) : INK_WHITE);
 }
 int wide=Width(message); Shade(VISIBLE_WIDTH/2-wide/2-8,y+h-34,wide+16,25,darker);
 Centered(VISIBLE_WIDTH/2,y+h-31,message,INK_WHITE);
}

static void Sprite(int group, int type, int frame, int x, int y, int size, bool hasMask, const Byte* colors)
{
 const uint8_t *pixels,*mask=NULL; const FrameHeader* fh=GetFrameHeader(group,type,frame,&pixels,hasMask ? &mask : NULL);
 int w=size ? size : fh->width, h=size ? size : fh->height;
 for (int j=0;j<h;j++) for (int i=0;i<w;i++)
 {
  int at=(j*fh->height/h)*fh->width+i*fh->width/w;
  if ((!hasMask || !mask[at]) && OnScreen(x+i,y+j)) gScreenLookUpTable[y+j][x+i]=colors ? colors[pixels[at]] : pixels[at];
 }
}
void CoopDrawStatus(void)
{
 MakeColors();
 bool inBar=gGamePrefs.pfSize==PFSIZE_WIDE;
 for (int p=0;p<2;p++)
 {
  const PlayerState* s=&gCoopPlayers[p];
  bool dead=CoopPlayerDead(p); int ink=p ? INK_P2 : INK_P1;
  int x=inBar ? (p ? VISIBLE_WIDTH-BOX_W : 0) : p ? PF_WINDOW_LEFT+PF_WINDOW_WIDTH-BOX_W-6 : PF_WINDOW_LEFT+6;
  int y=inBar ? VISIBLE_HEIGHT-BAR_HEIGHT : PF_WINDOW_TOP+4;
  if (inBar) for (int j=0;j<BAR_HEIGHT;j++) SDL_memcpy(gScreenLookUpTable[y+j]+x,barEnds[p][j],BOX_W);
  else { Stone(x,y,BOX_W,BAR_HEIGHT); Shade(x,y,BOX_W,2,brighter); Shade(x,y+BAR_HEIGHT-2,BOX_W,2,darker); }
  int hearts=SDL_min(s->gMyMaxHealth,MAX_HEARTS), apart=SDL_min(18,(BOX_W-22)/SDL_max(1,hearts-1));
  for (int i=0;i<hearts;i++) Sprite(GroupNum_HealthHearts,ObjType_HealthHearts,!dead && i<s->gMyHealth ? 2 : 0,x+4+i*apart,y+5,0,true,NULL);
  Shade(x+1,y+22,37,38,darker); Fill(x+4,y+25,34,34,solid[ink]); Fill(x+6,y+27,30,30,black);
  if (s->gCurrentWeaponType!=NO_WEAPON) Sprite(GroupNum_WeaponIcon,ObjType_WeaponIcon,s->gCurrentWeaponType,x+6,y+27,30,false,dead ? dim : NULL);
  Text(x+44,y+21,p ? "p2" : "p1",ink);
  if (dead) { if (gNumLives<=1 || (SDL_GetTicks()/300)%2) Text(x+41,y+41,gNumLives>1 ? "wait" : "out",INK_WHITE); continue; }
  Well(x+44,y+42,48,16);
  if (s->gCurrentWeaponType==NO_WEAPON) continue;
  long left=s->weapons[s->gCurrentWeaponIndex].life;
  for (int i=2;i>=0;i--,left/=10) Sprite(GroupNum_ScoreNumbers,ObjType_ScoreNumbers,(int)(left%10),x+47+i*14,y+43,0,false,NULL);
 }
}
