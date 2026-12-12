#ifdef LOKA_TOOLBOX_MULTIVERSAL_INTERFACES
#include <Multiverse.h>
#else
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
