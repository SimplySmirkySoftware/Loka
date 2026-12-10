#include "WebAppEntry.hpp"
#include "app/core/AppComposition.hpp"
#include "app/core/WindowDefinition.hpp"
#include "app/nodes/Text.hpp"
#include <new>

namespace
{
  class OutsideApp : public AppConfigurable
  {
  public:
    explicit OutsideApp(PlatformContext *platform)
        : AppConfigurable(platform)
    {
    }

    virtual void compose(AppComposition &c)
    {
      c << WindowDef(WindowProps().scene(loka::app::Text("Outside app")));
    }
  };
} // namespace

AppConfigurable *loka::web::CreateAppConfig(PlatformContext *platform)
{
  return new (std::nothrow) OutsideApp(platform);
}
