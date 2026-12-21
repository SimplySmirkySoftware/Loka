#include "app/bootstrap/RunApp.hpp"
#include "MyAppConfig.hpp"

int runSmirkdownEdit()
{
  return loka::platform::RunApp<SmirkdownEditAppConfig>();
}
