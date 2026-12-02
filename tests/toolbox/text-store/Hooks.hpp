#ifndef LOKA_TOOLBOX_TEXT_STORE_VEHICLE_HOOKS_HPP
#define LOKA_TOOLBOX_TEXT_STORE_VEHICLE_HOOKS_HPP
#include "text/ToolboxTextStore.hpp"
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
        DATA,
        ATTACH,
        CAPACITY,
        CHUNK,
        TWO_UNIT_WINDOW
      };
      extern Failure failure;
      extern unsigned deletedObjects, disposedWorlds;
      extern ToolboxUnicodeEditorLedger *exitEditors;
      void bucketDrain();
      void record(const char *label, bool pass);
      struct TextStoreAccess
      {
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
