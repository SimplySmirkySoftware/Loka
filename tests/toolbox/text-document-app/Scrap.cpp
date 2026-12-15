#ifdef LOKA_TOOLBOX_MULTIVERSAL_INTERFACES
#include <Multiverse.h>
#else
#include <Events.h>
#include <MacMemory.h>
#include <Scrap.h>
#endif
#include <cstring>

bool scrapEquals(const char *bytes)
{
  Handle text = NewHandle(0);
  if (!text)
    return false;
  long offset = 0;
  const long length = GetScrap(text, 'TEXT', &offset);
  const bool equal = length == static_cast<long>(std::strlen(bytes)) && *text && std::memcmp(*text, bytes, length) == 0;
  DisposeHandle(text);
  return equal;
}

unsigned long checklistTicks()
{
  return TickCount();
}

bool primePublicScrap()
{
  char marker[] = "DOCAPP";
  return ZeroScrap() == noErr && PutScrap(sizeof(marker) - 1, 'TEXT', marker) == noErr && scrapEquals(marker);
}
