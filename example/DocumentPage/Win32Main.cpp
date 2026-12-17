#include "app/bootstrap/RunApp.hpp"
#include "FieldGuideConfig.hpp"

#include <windows.h>

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
  (void)hPrevInstance;
  (void)lpCmdLine;
  return loka::platform::RunApp<fieldguide::FieldGuideConfig>(hInstance, nCmdShow);
}
