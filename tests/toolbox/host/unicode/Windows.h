#ifndef LOKA_HOST_UNICODE_WINDOWS_H
#define LOKA_HOST_UNICODE_WINDOWS_H
#include "../Quickdraw.h"
typedef GrafPtr WindowRef;
typedef GrafPtr WindowPtr;
enum
{
  plainDBox = 2
};
inline WindowPtr NewCWindow(void *, const Rect *, const unsigned char *, bool, short, WindowPtr, bool, long)
{
  return new GrafPort();
}
inline void DisposeWindow(WindowPtr window)
{
  delete window;
}
#endif
