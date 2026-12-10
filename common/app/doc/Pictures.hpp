#ifndef LOKA_APP_DOC_PICTURES_HPP
#define LOKA_APP_DOC_PICTURES_HPP

#include "app/core/AppComposition.hpp"
#include "app/doc/PicturePack.hpp"

namespace loka
{
  namespace app
  {
    namespace doc
    {
      /** Registers the config's picture pack. The config outlives App and its windows. */
      class Pictures
      {
      public:
        explicit Pictures(PicturePack &pack)
            : pack_(pack)
        {
        }
        PicturePack &pack() const
        {
          return this->pack_;
        }

      private:
        friend class ::AppComposition;
        static void open(PicturePack &pack, PlatformContext *context)
        {
          pack.open(context);
        }
        static bool
        load(PicturePack &pack, const core::String &name, PlatformContext *context, core::resource::Image &out)
        {
          return pack.load(name, context, out);
        }
        PicturePack &pack_;
      };
    } // namespace doc
  } // namespace app
} // namespace loka

inline AppComposition &AppComposition::operator<<(const loka::app::doc::Pictures &pictures)
{
  assert(!this->pictureSource_.pack() && "one picture pack per composition");
  if (!this->pictureSource_.pack())
  {
    this->pictureSource_ = loka::app::doc::PictureSource(pictures.pack(), loka::app::doc::Pictures::load);
    this->openPicturePack_ = &loka::app::doc::Pictures::open;
  }
  return *this;
}
#endif
