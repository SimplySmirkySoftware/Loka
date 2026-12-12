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

#include "text/ToolboxTextStore.hpp"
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
        TWO_UNIT_WINDOW,
        WITNESS_ERROR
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
      extern unsigned deletedObjects, disposedWindows, allocatedWindows;
      extern WindowPtr parkingWindow;
      void sampleParkingEvents();
      void layoutInfo(const char *stage, TXNObject object);
      extern ToolboxUnicodeEditorLedger *exitEditors;
      void bucketDrain();
      void viewInfo(const char *format, ...);
      void record(const char *label, bool pass);
      struct TextStoreAccess
      {
        static ToolboxTextParking &parking(::ToolboxScenePlatformController &);
        static void mount(::ToolboxWindow &, ::ToolboxScenePlatformController *);
        static void render(::ToolboxScenePlatformController &, ::ToolboxDocumentViewContext &);
        static bool attach(class ::ToolboxScenePlatformController &,
                           loka::app::scene::TextStoreRow &,
                           loka::app::scene::NodeContext &,
                           const loka::app::TextViewPresentation &);
        static bool prepare(loka::app::scene::TextStoreRow &row, WindowPtr view, ToolboxTextParking &parking)
        {
          Rect rect = {4, 4, 32, 200};
          return static_cast<ToolboxTextStore &>(row).prepare(view, parking, rect, loka::app::TextViewPresentation());
        }
        static void park(loka::app::scene::TextStoreRow &row, WindowPtr view, WindowPtr parking)
        {
          static_cast<ToolboxTextStore &>(row).park(view, parking);
        }
        static TXNObject object(loka::app::scene::TextStoreRow &row)
        {
          return static_cast<ToolboxTextStore &>(row).object_;
        }
        static bool resolved(loka::app::scene::TextStoreRow &row)
        {
          return static_cast<ToolboxTextStore &>(row).witness_.actionCount_ != 0;
        }
        static bool witnessCount(loka::app::scene::TextStoreRow &row, ItemCount &count)
        {
          ToolboxTextStore &store = static_cast<ToolboxTextStore &>(row);
          return store.witness_.count(store.object_, count);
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
