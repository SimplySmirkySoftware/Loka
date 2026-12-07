#ifndef LOKA_TOOLBOX_TEXT_STORE_VEHICLE_HOOKS_HPP
#define LOKA_TOOLBOX_TEXT_STORE_VEHICLE_HOOKS_HPP
namespace loka
{
  namespace toolbox
  {
    namespace testing
    {
      void trace(const char *step);
      template <class T> T traceReturned(const char *step, T value)
      {
        trace(step);
        return value;
      }
    } // namespace testing
  } // namespace toolbox
} // namespace loka

// Sequence the markers around exactly one evaluation, including calls in short-circuit expressions.
#define STORE_RESULT(name, call)                                                                                       \
  (loka::toolbox::testing::trace("before " #name), loka::toolbox::testing::traceReturned("after " #name, (call)))
#define STORE_VOID(name, call)                                                                                         \
  (loka::toolbox::testing::trace("before " #name), (call), loka::toolbox::testing::trace("after " #name))

// The row samples its change count inline, including once in its constructor.
#include "unicode/MacTextEditorSubset.h"
#define TXNGetChangeCount(obj) STORE_RESULT(TXNGetChangeCount, TXNGetChangeCount(obj))
#include "text/ToolboxTextStore.hpp"
#undef TXNGetChangeCount
class ToolboxScenePlatformController;
class ToolboxWindow;
class ToolboxDocumentViewContext;
class ToolboxUnicodeEditorLedger;
namespace loka
{
  namespace toolbox
  {
    namespace testing
    {
      enum Failure
      {
        NONE,
        PARKING,
        PARKING_PIXELS,
        OBJECT,
        FOLDER,
        SPEC,
        LOCKED,
        OCCUPIED,
        OPEN_FORK,
        WRITE_FULL,
        SHORT_ODD,
        SHORT_EVEN,
        CLOSE_FORK,
        CLOSE_FULL,
        FILE_OBJECT,
        SIZE_ODD,
        SIZE_EVEN,
        CONTENT,
        READ_BACK,
        BUSY_ONCE,
        BUSY_ALWAYS,
        SENTINEL,
        ATTACH,
        CAPACITY,
        CHUNK,
        TWO_UNIT_WINDOW
      };
      extern Failure failure;
      extern unsigned createdObjects;
      void beforeBirthImport(const FSSpec *spec,
                             WindowRef window,
                             const Rect &rect,
                             TXNFrameOptions options,
                             TXNFrameType type,
                             TXNFileType fileType,
                             TXNPermanentTextEncodingType encoding,
                             TXNObjectRefcon ref);
      void afterBirthImport(OSStatus status);
      void observeBirthWrite(const void *bytes, long count);
      void beginBirth();
      void checkBirthFiles(loka::app::scene::TextStoreBirth result);
      extern unsigned deletedObjects, disposedWorlds;
      extern ToolboxUnicodeEditorLedger *exitEditors;
      void bucketDrain();
      void viewInfo(const char *format, ...);
      void record(const char *label, bool pass);
      struct TextStoreAccess
      {
        static void mount(::ToolboxWindow &, ::ToolboxScenePlatformController *);
        static void render(::ToolboxScenePlatformController &, ::ToolboxDocumentViewContext &);
        static bool attach(class ::ToolboxScenePlatformController &,
                           loka::app::scene::TextStoreRow &,
                           loka::app::scene::NodeContext &,
                           const loka::app::TextViewPresentation &);
        static TXNObject object(loka::app::scene::TextStoreRow &row)
        {
          return static_cast<ToolboxTextStore &>(row).object_;
        }
        static void entry(loka::app::scene::TextStoreRow &row, unsigned long count)
        {
          static_cast<ToolboxTextStore &>(row).mark_.observe(count);
        }
      };
    } // namespace testing
  } // namespace toolbox
} // namespace loka
#endif
