#include "app/bootstrap/RunApp.hpp"
#include "FieldGuideConfig.hpp"
#include <Foundation/Foundation.h>

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  int result = loka::platform::RunApp<fieldguide::FieldGuideConfig>();
  // Process-lifetime pool, left to the OS as in the Tutorial entry: draining here crashed on Leopard/PPC.
  (void)pool;
  return result;
}
