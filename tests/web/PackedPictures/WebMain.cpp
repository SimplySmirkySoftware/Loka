#include "WebAppEntry.hpp"
#include "WebPreviewEntry.hpp"
#include "app/core/AppComposition.hpp"
#include "app/core/WindowDefinition.hpp"
#include "app/doc/Pictures.hpp"
#include "Pictures.hpp"
#include <new>

namespace
{
  using namespace loka::app;

  class PackedPicturesConfig : public AppConfigurable
  {
  public:
    explicit PackedPicturesConfig(PlatformContext *platform)
        : AppConfigurable(platform),
          pictures_(Pictures::Catalog, "PICTURES.LRP")
    {
    }
    virtual void compose(AppComposition &composition)
    {
      composition << doc::Pictures(this->pictures_);
      composition << WindowDef(loka::web::PreviewWindow(this->getPlatformContext()));
    }

  private:
    doc::PicturePack pictures_;
  };
} // namespace

AppConfigurable *loka::web::CreateAppConfig(PlatformContext *platform)
{
  return new (std::nothrow) PackedPicturesConfig(platform);
}
