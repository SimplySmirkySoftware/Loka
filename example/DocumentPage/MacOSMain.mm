#include "app/bootstrap/RunApp.hpp"
#include "FieldGuideConfig.hpp"
#include <Foundation/Foundation.h>

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  int result = loka::platform::RunApp<fieldguide::FieldGuideConfig>();
  [pool drain];
  return result;
}
