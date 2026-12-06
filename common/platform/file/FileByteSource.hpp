#ifndef LOKA_PLATFORM_FILE_FILEBYTESOURCE_HPP
#define LOKA_PLATFORM_FILE_FILEBYTESOURCE_HPP

#include "core/resource/lrpk/LrpkReader.hpp"
#include "platform/file/FileHandle.hpp"

namespace loka
{
  namespace platform
  {
    namespace file
    {
      /** Called once per resolved pack open. Opens one positioned stream without
          reading rows. Borrows the handle for this call. The caller deletes the
          returned source. Null means allocation or native open was refused. */
      core::resource::lrpk::ByteSource *OpenByteSource(const FileHandle &file);
    } // namespace file
  } // namespace platform
} // namespace loka

#endif
