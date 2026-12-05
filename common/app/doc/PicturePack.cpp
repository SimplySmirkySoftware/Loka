#include "app/doc/PicturePack.hpp"

#include "app/PlatformContext.hpp"
#include "core/StringAccess.hpp"
#include "core/resource/Image.hpp"
#include "platform/String.hpp"
#include "platform/file/FileByteSource.hpp"
#include <algorithm>
#include <cstring>

namespace loka
{
  namespace app
  {
    namespace doc
    {
      using namespace core::resource;
      using namespace core::resource::lrpk;

      namespace
      {
        const PictureRow *FindPicture(const PictureCatalog &catalog, platform::Utf8View name)
        {
          std::size_t first = 0, end = catalog.count;
          while (first < end)
          {
            const std::size_t mid = first + (end - first) / 2;
            const PictureRow &row = catalog.rows[mid];
            const std::size_t prefix = std::min(name.length, row.nameLength);
            const int order = prefix ? std::memcmp(name.bytes, row.name, prefix) : 0;
            if (order < 0 || (order == 0 && name.length < row.nameLength))
              end = mid;
            else if (order > 0 || name.length > row.nameLength)
              first = mid + 1;
            else
              return &row;
          }
          return 0;
        }

        const PictureRow *FindPicture(const PictureCatalog &catalog, const core::String &name)
        {
          const core::Managed<platform::String> &handle = core::StringAccess::handle(name);
          platform::Utf8View view = {};
          if (!handle.isValid() || handle->queryUtf8(view))
            return FindPicture(catalog, view);

          std::string scratch;
          if (!handle->appendUtf8(scratch))
            return 0;
          view.bytes = scratch.data();
          view.length = scratch.size();
          return FindPicture(catalog, view);
        }

        class LoadedBag
        {
        public:
          LoadedBag(Reader &reader, std::size_t bag)
              : reader_(reader),
                bag_(bag)
          {
          }
          ~LoadedBag()
          {
            this->reader_.closeBag(this->bag_);
          }

        private:
          LoadedBag(const LoadedBag &);
          LoadedBag &operator=(const LoadedBag &);
          Reader &reader_;
          const std::size_t bag_;
        };
      } // namespace

      PicturePack::PicturePack(const PictureCatalog &catalog, const char *fileName)
          : catalog_(&catalog),
            fileName_(core::String::Utf8(fileName, fileName ? std::strlen(fileName) : 0)),
            phase_(UNTRIED)
      {
      }

      bool PicturePack::open(PlatformContext *context)
      {
        if (this->phase_ != UNTRIED)
          return false;
        this->phase_ = ATTEMPTED;
        platform::file::FileHandle handle;
        if (!context || !context->openFile(file::File::Application() << file::File(this->fileName_), handle))
          return false;
        core::ScopedPtr<ByteSource> source(platform::file::OpenByteSource(handle));
        std::size_t needed;
        if (!source.get()
            || this->reader_.beginOpen(*source, this->catalog_->stamp, Reader::VERIFY_INTEGRITY, needed)
                   != Reader::OPEN_OK)
          return false;
        Blob index = Blob::Create();
        if (!index.isValid() || !index.tryResize(needed)
            || this->reader_.finishOpen(index.mutableData(), needed) != Reader::OPEN_OK)
        {
          this->reader_.close();
          return false;
        }
        this->index_ = index;
        this->source_.reset(source.release());
        return true;
      }

      bool PicturePack::load(const core::String &name, PlatformContext *context, Image &out)
      {
        if (!this->isOpen() || !context)
          return false;
        const PictureRow *row = FindPicture(*this->catalog_, name);
        if (!row)
          return false;
        Blob blob = Blob::Create();
        std::size_t size;
        if (!blob.isValid() || !this->reader_.bagStoredSize(row->bag, size) || !blob.tryResize(size))
          return false;
        if (this->reader_.readBagInto(row->bag, blob.mutableData(), size) != Reader::BAG_OK)
          return false;
        std::size_t offset, length;
        {
          const LoadedBag bag(this->reader_, row->bag);
          Asset asset;
          if (this->reader_.get(row->id, Facts(), asset) != Reader::GET_OK || asset.kind != ASSET_KIND_IMAGE
              || asset.bag != row->bag || asset.offsetInBag > size || asset.length > size - asset.offsetInBag)
            return false;
          offset = asset.offsetInBag;
          length = asset.length;
        }
        blob.sealBytes();
        Image image;
        if (!context->createImageFromBlob(blob, offset, length, image))
          return false;
        out = image;
        return true;
      }
    } // namespace doc
  } // namespace app
} // namespace loka
