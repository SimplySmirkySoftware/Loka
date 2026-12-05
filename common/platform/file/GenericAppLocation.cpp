#if !defined(_WIN32) && !defined(__APPLE__) && !defined(LOKA_RETRO68)

#include "platform/file/AppLocation.hpp"

namespace loka
{
  namespace platform
  {
    namespace file
    {
      bool ResolveApplicationItem(const loka::file::File &item, FileHandle &out)
      {
        out = FileHandle();
        if (!ApplicationRelativeIsOpenable(item))
        {
          return false;
        }
#ifdef __EMSCRIPTEN__
        out.displayPath = loka::core::String::Literal(WebPackageRoot) + "/" + item.relativePath();
        out.kind = item.kind();
        return true;
#else
        return false;
#endif
      }

      bool ResolveApplicationSidecar(const loka::file::File &item, FileHandle &out)
      {
#ifdef __EMSCRIPTEN__
        (void)item;
        out = FileHandle();
        return false;
#else
        return ResolveApplicationItem(item, out);
#endif
      }
    } // namespace file
  } // namespace platform
} // namespace loka

#endif
