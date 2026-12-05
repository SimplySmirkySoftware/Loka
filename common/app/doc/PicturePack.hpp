#ifndef LOKA_APP_DOC_PICTUREPACK_HPP
#define LOKA_APP_DOC_PICTUREPACK_HPP

#include "app/doc/PictureCatalog.hpp"
#include "core/String.hpp"
#include "core/resource/Blob.hpp"
#include "core/resource/lrpk/LrpkReader.hpp"
#include "core/util/ScopedPtr.hpp"

class PlatformContext;
namespace loka
{
  namespace core
  {
    namespace resource
    {
      class Image;
    }
  } // namespace core
  namespace app
  {
    namespace doc
    {
      /** Config-owned pack. Borrows the static catalog and owns its file name,
          index and source. The reader borrows the latter two until teardown. */
      class PicturePack
      {
      public:
        PicturePack(const PictureCatalog &catalog, const char *fileName);

        /** Bootstrap calls once, borrowing context to resolve the application file.
            Reads its fixed head, two chunk headers and measured index. A second
            attempt refuses and preserves the outcome of the first. */
        bool open(PlatformContext *context);
        bool isOpen() const
        {
          return this->reader_.isOpen();
        }

        /** A document image calls once per attach or source change. Searches this
            pack's catalog, checks the reader's asset rows, reads and verifies one
            bag, then decodes once. Borrows name and context for this call. Only
            successful decode replaces out. The image can outlive the pack. */
        bool load(const core::String &name, PlatformContext *context, core::resource::Image &out);

      private:
        PicturePack(const PicturePack &);
        PicturePack &operator=(const PicturePack &);
        enum OpenPhase
        {
          UNTRIED,
          ATTEMPTED
        };
        const PictureCatalog *const catalog_;
        const core::String fileName_;
        OpenPhase phase_;
        core::resource::Blob index_;
        core::ScopedPtr<core::resource::lrpk::ByteSource> source_;
        core::resource::lrpk::Reader reader_;
      };
    } // namespace doc
  } // namespace app
} // namespace loka
#endif
