#include <Foundation/Foundation.h>

int runSmirkdownEdit();

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;

  NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
  int result = runSmirkdownEdit();
  // Leopard/PPC may crash while popping the outermost process-lifetime pool
  // during shutdown. The process is exiting here anyway, so let the OS reclaim
  // it instead of releasing the pool explicitly.
  (void)pool;
  return result;
}
