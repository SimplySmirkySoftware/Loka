#ifndef LOKA_HOST_UNICODE_QDOFFSCREEN_H
#define LOKA_HOST_UNICODE_QDOFFSCREEN_H
#include "../Quickdraw.h"
typedef GrafPtr GWorldPtr;
typedef void **GDHandle;
inline GDHandle GetMainDevice()
{
  return 0;
}
inline void GetGWorld(CGrafPtr *port, GDHandle *device)
{
  GetPort(port);
  *device = GetMainDevice();
}
inline void SetGWorld(CGrafPtr port, GDHandle)
{
  SetPort(port);
}
#endif
