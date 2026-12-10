#include "WebPreviewEntry.hpp"
#include "WebAppEntry.hpp"
#include "app/core/AppComposition.hpp"
#include "app/core/WindowDefinition.hpp"
#include <new>

namespace
{
  class PreviewAppConfig : public AppConfigurable
  {
  public:
    explicit PreviewAppConfig(PlatformContext *platform)
        : AppConfigurable(platform)
    {
    }

    virtual void compose(AppComposition &c)
    {
      c << WindowDef(loka::web::PreviewWindow(this->getPlatformContext()));
    }
  };
} // namespace

AppConfigurable *loka::web::CreateAppConfig(PlatformContext *platform)
{
  return new (std::nothrow) PreviewAppConfig(platform);
}
