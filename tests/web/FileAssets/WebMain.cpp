#include "WebAppEntry.hpp"
#include "WebPreviewEntry.hpp"
#include "app/core/AppComposition.hpp"
#include "app/core/WindowDefinition.hpp"
#include <new>

namespace
{
  class FileAssetsConfig : public AppConfigurable
  {
  public:
    explicit FileAssetsConfig(PlatformContext *platform)
        : AppConfigurable(platform)
    {
    }
    virtual void compose(AppComposition &composition)
    {
      composition << WindowDef(loka::web::PreviewWindow(this->getPlatformContext()));
    }
  };
} // namespace

AppConfigurable *loka::web::CreateAppConfig(PlatformContext *platform)
{
  return new (std::nothrow) FileAssetsConfig(platform);
}
