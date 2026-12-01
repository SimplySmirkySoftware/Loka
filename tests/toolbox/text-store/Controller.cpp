// Observe the first native handle bucket at each exit, before member destructors run.
#include "Hooks.hpp"
#include "app/scene/projection/NativeHandlePool.hpp"
#define drainWith(disposer) drainWith((loka::toolbox::testing::bucketDrain(), disposer))
#include "ToolboxScenePlatformController.cpp"
