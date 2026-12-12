#ifndef LOKA_TOOLBOX_EDIT_WITNESS_HPP
#define LOKA_TOOLBOX_EDIT_WITNESS_HPP
#include "unicode/MacTextEditorSubset.h"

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

/** The edit counter available from the already-loaded Textension fragment. */
class ToolboxEditWitness
{
public:
  ToolboxEditWitness();
  bool count(TXNObject object, ItemCount &out) const
  {
    if (this->actionCount_)
      return this->actionCount_(object, kTXNTextInputCountMask, &out) == noErr;
    // Below 1.3 no document view attaches. Only replacement edits the parked document.
    out = TXNGetChangeCount(object);
    return true;
  }

private:
  typedef OSStatus (*ActionCount)(TXNObject, UInt32, ItemCount *);
  enum
  {
    kTXNTextInputCountMask = 1
  };
  static ActionCount resolve();
  const ActionCount actionCount_;
  friend struct loka::toolbox::testing::TextStoreAccess;
};
#endif
