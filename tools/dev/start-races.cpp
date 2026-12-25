// What runs at the same time while the shell starts, under ThreadSanitizer: prewarm.cpp's two threads, the shell's own FT_New_Face and
// eglCreateContext in six render threads, early and late ends. Prints nothing about Shelf's code if all is well.
//   B=shell/backend; g++ -std=c++23 -g -O1 -fPIC -fsanitize=thread -I$B tools/dev/start-races.cpp $B/{prewarm,sharedfonts,glcontexts}.cpp -o races \
//     -Wl,--export-dynamic-symbol=FT_New_Face -Wl,--export-dynamic-symbol=eglCreateContext $(pkg-config --cflags --libs Qt6Core egl freetype2 fontconfig)
//   for i in $(seq 40); do TSAN_OPTIONS="ignore_noninstrumented_modules=1 exitcode=66" ./races $i || echo "$i failed"; done
#include "prewarm.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <fontconfig/fontconfig.h>
#include <thread>
#include <vector>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
int main(int c,char**v){ int seed=c>1?atoi(v[1]):0; Prewarm::start(); usleep(seed%7*30000);
 if(seed%5==4) return Prewarm::finish(0);
 FcInit(); FcPattern*p=FcPatternCreate(); FcObjectSet*o=FcObjectSetBuild(FC_FILE,nullptr); FcFontSet*s=FcFontList(nullptr,p,o);
 std::vector<std::string> fonts; for(int i=0;i<s->nfont&&fonts.size()<12;i+=1+s->nfont/12){FcChar8*f; if(FcPatternGetString(s->fonts[i],FC_FILE,0,&f)==FcResultMatch) fonts.push_back((char*)f);}
 std::vector<std::thread> t;
 for(int k=0;k<6;++k) t.emplace_back([&]{ FT_Library l; FT_Init_FreeType(&l); for(int r=0;r<3;++r) for(auto&f:fonts){FT_Face x; if(!FT_New_Face(l,f.c_str(),0,&x)){FT_Set_Pixel_Sizes(x,0,20);FT_Load_Char(x,'a',FT_LOAD_RENDER);FT_Done_Face(x);}} FT_Done_FreeType(l);
   EGLDisplay d=eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,nullptr); EGLint a,b; if(!eglInitialize(d,&a,&b))return; eglBindAPI(EGL_OPENGL_API); EGLConfig g;EGLint n; EGLint at[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_NONE}; eglChooseConfig(d,at,&g,1,&n); EGLContext x=eglCreateContext(d,g,EGL_NO_CONTEXT,nullptr); if(x)eglDestroyContext(d,x); eglReleaseThread();});
 if(seed%2) Prewarm::release();
 for(auto&x:t)x.join(); FcFontSetDestroy(s); return Prewarm::finish(0);}
