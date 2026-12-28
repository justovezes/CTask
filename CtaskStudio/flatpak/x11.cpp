// Minimal X11 command subset used by ctask.h.
#include <QImage>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cstdio>
#include <cstdlib>
#include <string>
extern "C" {
int XTestFakeKeyEvent(Display*,unsigned,int,unsigned long);
int XTestFakeButtonEvent(Display*,unsigned,int,unsigned long);
int XTestFakeMotionEvent(Display*,int,int,int,unsigned long);
int XTestFakeRelativeMotionEvent(Display*,int,int,unsigned long);
}
int main(int argc, char **argv) {
  if (argc < 2) return 1;
  Display *d=XOpenDisplay(nullptr);
  if (!d) return 1;
  auto root=DefaultRootWindow(d);
  std::string op=argv[1];
  if (argc==2 && std::string(argv[0]).find("scrot")!=std::string::npos) {
    XWindowAttributes a;
    if (!XGetWindowAttributes(d,root,&a)) return 1;
    auto im=XGetImage(d,root,0,0,a.width,a.height,AllPlanes,ZPixmap);
    if (!im) return 1;
    QImage out(a.width,a.height,QImage::Format_RGB32);
    for(int y=0;y<a.height;y++) for(int x=0;x<a.width;x++) {
      auto pixel=XGetPixel(im,x,y);
      auto channel=[&](unsigned long mask){return mask ? (pixel&mask)*255/mask : 0;};
      out.setPixel(x,y,qRgb(channel(im->red_mask),channel(im->green_mask),channel(im->blue_mask)));
    }
    XDestroyImage(im);
    if (!out.save(argv[1],"PNG")) return 1;
  } else if(op=="getmouselocation") {
    Window r,c;
    int x,y,u,v;
    unsigned mask;
    if(!XQueryPointer(d,root,&r,&c,&x,&y,&u,&v,&mask)) return 1;
    printf("X=%d\nY=%d\n",x,y);
  } else if(op=="mousemove" && argc==4)
    XTestFakeMotionEvent(d,-1,atoi(argv[2]),atoi(argv[3]),0);
  else if(op=="mousemove_relative" && argc==5)
    XTestFakeRelativeMotionEvent(d,atoi(argv[3]),atoi(argv[4]),0);
  else if(op=="type") {
    for(int c;(c=getchar())!=EOF;) {
      KeySym sym=c=='\n'?XK_Return:c=='\t'?XK_Tab:c;
      auto code=XKeysymToKeycode(d,sym);
      if(!code) return 1;
      bool shift=XKeycodeToKeysym(d,code,0)!=sym;
      if(shift && XKeycodeToKeysym(d,code,1)!=sym) return 1;
      auto mod=XKeysymToKeycode(d,XK_Shift_L);
      if(shift) XTestFakeKeyEvent(d,mod,True,0);
      XTestFakeKeyEvent(d,code,True,0);
      XTestFakeKeyEvent(d,code,False,0);
      if(shift) XTestFakeKeyEvent(d,mod,False,0);
    }
  } else if(argc==3) {
    int n=atoi(argv[2]);
    if (op=="key"||op=="keydown"||op=="keyup") {
      if(op!="keyup") XTestFakeKeyEvent(d,n,True,0);
      if(op!="keydown") XTestFakeKeyEvent(d,n,False,0);
    } else if(op=="click"||op=="mousedown"||op=="mouseup") {
      if(op!="mouseup") XTestFakeButtonEvent(d,n,True,0);
      if(op!="mousedown") XTestFakeButtonEvent(d,n,False,0);
    } else return 1;
  } else return 1;
  XCloseDisplay(d);
}
