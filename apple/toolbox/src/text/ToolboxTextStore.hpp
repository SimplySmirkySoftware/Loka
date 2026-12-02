#ifndef LOKA_TOOLBOX_TEXT_STORE_HPP
#define LOKA_TOOLBOX_TEXT_STORE_HPP
#include "ToolboxChangeMark.hpp"
#include "app/scene/projection/PlatformController.hpp"
#include "unicode/MacTextEditorSubset.h"
class ToolboxTextParking;

namespace loka
{
  namespace toolbox
  {
    namespace testing
    {
      struct TextStoreAccess;
    }
  } // namespace toolbox
} // namespace loka

/** Owns the parked MLTE body until the controller drains its retired rows. */
class ToolboxTextStore : public loka::app::scene::TextStoreRow
{
public:
  static loka::app::scene::TextStoreBirth create(ToolboxTextParking &,
                                                 loka::app::scene::IPlatformController &,
                                                 loka::app::TextStoreSource &,
                                                 loka::app::scene::TextStoreRow *&,
                                                 loka::app::scene::TextStoreReading &);
  virtual ~ToolboxTextStore();
  bool read(loka::app::scene::TextStoreReading &);
  bool pending();
  bool apply(unsigned long);
  loka::app::scene::TextChunkResult chunk(unsigned long &, unsigned long, char *, unsigned long, unsigned long &);

private:
  ToolboxTextStore(loka::app::scene::TextStoreLedger &ledger,
                   loka::app::scene::IPlatformController &controller,
                   TXNObject object)
      : TextStoreRow(ledger, controller),
        object_(object),
        mark_(TXNGetChangeCount(object))
  {
  }
  void observe()
  {
    this->mark_.observe(TXNGetChangeCount(this->object_));
  }
  TXNObject object_;
  ToolboxChangeMark mark_;
  friend struct loka::toolbox::testing::TextStoreAccess;
};
#endif
