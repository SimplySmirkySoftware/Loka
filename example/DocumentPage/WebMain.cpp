#include "WebAppEntry.hpp"
#include "FieldGuideConfig.hpp"
/** Cost: Web bootstrap once; constructs one app-owned config. */
AppConfigurable *loka::web::CreateAppConfig(PlatformContext *platform)
{
  return new fieldguide::FieldGuideConfig(platform);
}
