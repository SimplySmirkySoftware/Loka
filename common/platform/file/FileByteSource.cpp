// Toolbox opens its native data fork in ToolboxFileIO.cpp.
#if !defined(LOKA_RETRO68)
#include "platform/file/FileByteSource.hpp"
#include "core/util/ScopedPtr.hpp"
#include <new>
#include "core/resource/lrpk/LrpkStdioByteSource.hpp"

namespace loka
{
  namespace platform
  {
    namespace file
    {
      core::resource::lrpk::ByteSource *OpenByteSource(const FileHandle &file)
      {
        typedef core::resource::lrpk::StdioByteSource Source;
        core::ScopedPtr<Source> source(new (std::nothrow) Source);
        if (!source.get() || !source->open(file.displayPath))
          return 0;
        return source.release();
      }
    } // namespace file
  } // namespace platform
} // namespace loka
#endif
