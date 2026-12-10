#ifndef LOKA_APP_PICTURE_SOURCE_HPP
#define LOKA_APP_PICTURE_SOURCE_HPP

class PlatformContext;
namespace loka
{
  namespace core
  {
    class String;
    namespace resource
    {
      class Image;
    }
  } // namespace core
  namespace app
  {
    namespace doc
    {
      class PicturePack;

      /** Borrows the config's registered pack and its loader for the window lifetime. */
      class PictureSource
      {
      public:
        typedef bool Load(PicturePack &, const core::String &, PlatformContext *, core::resource::Image &);
        PictureSource()
            : pack_(0),
              load_(0)
        {
        }
        PictureSource(PicturePack &pack, Load &load)
            : pack_(&pack),
              load_(load)
        {
        }
        PicturePack *pack() const
        {
          return this->pack_;
        }
        bool load(const core::String &name, PlatformContext *context, core::resource::Image &out) const
        {
          return this->load_(*this->pack_, name, context, out);
        }

      private:
        PicturePack *pack_;
        Load *load_;
      };
    } // namespace doc
  } // namespace app
} // namespace loka
#endif
