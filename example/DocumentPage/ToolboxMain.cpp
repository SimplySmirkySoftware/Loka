#include "app/bootstrap/RunApp.hpp"
#include "FieldGuideConfig.hpp"

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  return loka::platform::RunApp<fieldguide::FieldGuideConfig>();
}
