// What the player gets to see: the picture on the graphics card, and the one drawn from it, compared with the game's own frame buffer.
// The frame buffer alone says nothing about a texture that is too small for a wide screen.
#include "myglobals.h"
#include "externs.h"
#include "window.h"
#include "framebufferfilter.h"
#include <stdio.h>
#if GLRENDER
#include <SDL3/SDL_opengl.h>
static int Far(int a, int b) { return SDL_abs(a-b)>10; } // the picture has 16 bits a pixel
static bool Differs(const Byte* p, int x, int y)
{
 uint32_t c=gGamePalette.finalColors32[gIndexedFramebuffer[y*VISIBLE_WIDTH+x]]; // with the brightness setting in it
 return Far(p[0],c>>24&255) || Far(p[1],c>>16&255) || Far(p[2],c>>8&255);
}
bool CoopShownRight(void)
{
 static const char* names[]={"pixel for pixel","stretched","stretched, doubled first"};
 Byte dithering=gGamePrefs.filterDithering; int before=gEffectiveScalingType; bool ok=true;
 gGamePrefs.filterDithering=false; gScreenBlankedFlag=false;
 for (int type=kScaling_PixelPerfect;type<=kScaling_HQStretch;type++)
 {
  if (type==kScaling_HQStretch && !gCanDoHQStretch) continue;
  gEffectiveScalingType=type; while (glGetError()!=GL_NO_ERROR) {}
  PresentIndexedFramebuffer(); PresentIndexedFramebuffer();
  GLenum error=glGetError(); GLint w=0, h=0; int zoom=type==kScaling_HQStretch ? 2 : 1, wrong=0, wrongDrawn=0, looked=0;
  glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w); glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&h);
  if (w<VISIBLE_WIDTH*zoom || h<VISIBLE_HEIGHT*zoom) wrong=-1;
  else
  {
   Byte* t=SDL_malloc((size_t)w*h*4); glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,t);
   for (int y=0;y<VISIBLE_HEIGHT*zoom;y++) for (int x=0;x<VISIBLE_WIDTH*zoom;x++) wrong+=Differs(t+((size_t)y*w+x)*4,x/zoom,y/zoom);
   SDL_free(t);
  }
  // The drawn picture: the middle of each game pixel, where its neighbours have the same colour (stretching mixes them).
  GLint v[4]; glGetIntegerv(GL_VIEWPORT,v); Byte* d=SDL_malloc((size_t)v[2]*v[3]*4);
  glPixelStorei(GL_PACK_ALIGNMENT,1); glReadBuffer(GL_FRONT); glReadPixels(v[0],v[1],v[2],v[3],GL_RGBA,GL_UNSIGNED_BYTE,d);
  for (int y=1;y<VISIBLE_HEIGHT-1;y++) for (int x=1;x<VISIBLE_WIDTH-1;x++)
  {
   Byte c=gIndexedFramebuffer[y*VISIBLE_WIDTH+x]; bool plain=true;
   for (int j=-1;j<2 && plain;j++) for (int i=-1;i<2;i++) plain&=gIndexedFramebuffer[(y+j)*VISIBLE_WIDTH+x+i]==c;
   if (!plain) continue;
   int sx=(int)((x+0.5f)*v[2]/VISIBLE_WIDTH), sy=v[3]-1-(int)((y+0.5f)*v[3]/VISIBLE_HEIGHT); looked++; wrongDrawn+=Differs(d+((size_t)sy*v[2]+sx)*4,x,y);
  }
  SDL_free(d); glReadBuffer(GL_BACK);
  bool good=error==GL_NO_ERROR && wrong==0 && wrongDrawn==0 && looked>1000; ok&=good;
  if (!good) fprintf(stderr,"not shown right, %d wide, %s: texture %dx%d, GL error %04X, %d pixels wrong in it, %d of %d wrong as drawn at %dx%d\n",(int)VISIBLE_WIDTH,names[type],w,h,error,wrong,wrongDrawn,looked,v[2],v[3]);
 }
 gEffectiveScalingType=before; gGamePrefs.filterDithering=dithering; PresentIndexedFramebuffer();
 return ok;
}
#else
bool CoopShownRight(void) { return true; }
#endif
