// Compile the production row and parking with vehicle-local native call interception.
// The shipping Unicode core and every other application use the native imports directly.
#include "Hooks.hpp"
#include "text/ToolboxTextParking.hpp"
#include "ToolboxUnicodeEditorLedger.hpp"
#include "app/text/TextStoreSource.hpp"
#include <MacMemory.h>
#include <climits>
#include <cstdio>
using namespace loka::toolbox::testing;
namespace loka
{
  namespace toolbox
  {
    namespace testing
    {
      Failure failure = NONE;
      unsigned deletedObjects = 0, disposedWorlds = 0;
      ToolboxUnicodeEditorLedger *exitEditors = 0;
      void bucketDrain()
      {
        if (exitEditors)
        {
          record("at first handle bucket: row deleted, then world disposed",
                 deletedObjects == 1 && disposedWorlds == 1);
          exitEditors = 0;
        }
      }
    } // namespace testing
  } // namespace toolbox
} // namespace loka
namespace
{
  void deleteObject(TXNObject object)
  {
    if (exitEditors)
      record("legacy MLTE retirement drained before store deletion", !exitEditors->hasPending());
    TXNDeleteObject(object);
    ++deletedObjects;
  }
  void disposeWorld(GWorldPtr world)
  {
    if (exitEditors)
      record("row deleted before DisposeGWorld", deletedObjects == 1 && !disposedWorlds);
    DisposeGWorld(world);
    ++disposedWorlds;
  }
  // Supply a small signed allocation limit only for the capacity refusal pin.
  const unsigned long nativeByteLimit = LONG_MAX;
} // namespace
#define NewGWorld(a, b, c, d, e, f) (failure == PARKING ? static_cast<OSStatus>(paramErr) : NewGWorld(a, b, c, d, e, f))
#define DisposeGWorld disposeWorld
#include "text/ToolboxTextParking.cpp"
#define TXNNewObject(a, b, c, d, e, f, g, h, i, j)                                                                     \
  (failure == OBJECT ? static_cast<OSStatus>(memFullErr) : TXNNewObject(a, b, c, d, e, f, g, h, i, j))
#define TXNSetData(a, b, c, d, e, f)                                                                                   \
  (failure == DATA ? static_cast<OSStatus>(memFullErr) : TXNSetData(a, b, c, d, e, f))
#define TXNAttachObjectToWindow(a, b, c)                                                                               \
  (failure == ATTACH ? static_cast<OSStatus>(paramErr) : TXNAttachObjectToWindow(a, b, c))
#define TXNGetData(a, b, c, d)                                                                                         \
  ((failure == CHUNK || (failure == TWO_UNIT_WINDOW && (c) - (b) > 2)) ? static_cast<OSStatus>(memFullErr)             \
                                                                       : TXNGetData(a, b, c, d))
#define TXNDeleteObject deleteObject
#undef LONG_MAX
#define LONG_MAX (failure == CAPACITY ? 4UL : nativeByteLimit)
#include "text/ToolboxTextStore.cpp"
