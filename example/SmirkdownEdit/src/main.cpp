#include "app/bootstrap/RunApp.hpp"
#include "MyAppConfig.hpp"

#if defined(_WIN32) || defined(WIN32)
#include <windows.h>

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
  (void)hPrevInstance;
  (void)lpCmdLine;
  return loka::platform::RunApp<SmirkdownEditAppConfig>(hInstance, nCmdShow);
}
#else
int runSmirkdownEdit()
{
  return loka::platform::RunApp<SmirkdownEditAppConfig>();
}
#endif
